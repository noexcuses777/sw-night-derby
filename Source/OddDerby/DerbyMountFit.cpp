#include "DerbyMountFit.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkinnedAsset.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"

namespace {
constexpr int N=20,NX=15,NY=26,NZ=19,Slab=NX*NY*NZ,Frame=Slab+4;
constexpr int Shapes[]={0,0,0,-1,3,4,1,-1,0,2,5,-1,2,0,-1};
constexpr double CentreX[]={-12,-12,-8,-17,-8,-27};
const TArray<uint8>& Field(){
    static const TArray<uint8> Buffer=[]{
        TArray<uint8> B; FFileHelper::LoadFileToArray(B,*(FPaths::ProjectContentDir()/TEXT("Data/mount_clearance.bin")));
        const uint32 Dims[]={6,N,NX,NY,NZ};
        if(B.Num()!=24+6*2*N*Frame || FMemory::Memcmp(B.GetData(),"MNT1",4)
           || FMemory::Memcmp(B.GetData()+4,Dims,sizeof(Dims)))B.Reset();
        return B;
    }();
    return Buffer;
}
struct FBody {
    const uint8* Grids[4]{}; double Weights[4]{},Dorsal=0.,X=0.;int Count=0;
    void Clip(const uint8* Start,double Phase,double Mix){
        if(Mix<=0.)return;
        const double Key=FMath::Frac(Phase)*N;const int A=FMath::FloorToInt(Key);
        for(int J=0;J<2;++J){
            const double W=(J?FMath::Frac(Key):1.-FMath::Frac(Key))*Mix;
            if(W<=1.e-6)continue;
            const uint8* P=Start+((A+J)%N)*Frame;float Z;
            FMemory::Memcpy(&Z,P,sizeof(Z));Dorsal+=W*Z;
            Grids[Count]=P+4;Weights[Count++]=W;
        }
    }
    FBody(int Shape,double Idle,double Run,double Mix){
        const uint8* Start=Field().GetData()+24+Shape*2*N*Frame;
        X=CentreX[Shape];Clip(Start,Idle,1.-Mix);Clip(Start+N*Frame,Run,Mix);
    }
    double Distance(const FVector& P)const{
        const FVector Grid((P.X-X+70.)*.1,(P.Y+75.)/6.,(P.Z-Dorsal+78.)/6.);
        const double GX=FMath::Clamp(Grid.X,0.,double(NX-1)),GY=FMath::Clamp(Grid.Y,0.,double(NY-1)),GZ=FMath::Clamp(Grid.Z,0.,double(NZ-1));
        const int I=FMath::Min(int(GX),NX-2),J=FMath::Min(int(GY),NY-2),K=FMath::Min(int(GZ),NZ-2);
        const double TX=GX-I,TY=GY-J,TZ=GZ-K;const int Id=I+NX*(J+NY*K);
        double Value=0.;
        for(int G=0;G<Count;++G){
            const uint8* V=Grids[G]+Id;
            auto Layer=[&](const uint8* A){
                return FMath::Lerp(FMath::Lerp(double(A[0]),double(A[1]),TX),
                    FMath::Lerp(double(A[NX]),double(A[NX+1]),TX),TY);
            };
            Value+=Weights[G]*FMath::Lerp(Layer(V),Layer(V+NX*NY),TZ);
        }
        const double Outside=FMath::Max(FMath::Max(0.,Grid.Z-GZ)*6.,FMath::Abs(Grid.Y-GY)*6.);
        return (Value-128.)*.5+Outside;
    }
};
struct FWeight{uint8 Bone;float W;};
struct FProbe{float X,Y,Z;uint16 Start;uint8 Count,Part;};
#include "MountLegSamples.inl"
struct FSkin{
    int Bones[UE_ARRAY_COUNT(ProbeBones)];FTransform InverseRef[UE_ARRAY_COUNT(ProbeBones)];
    explicit FSkin(const FReferenceSkeleton& Ref){
        const auto& Bind=Ref.GetRefBonePose();
        for(int I=0;I<UE_ARRAY_COUNT(ProbeBones);++I){
            Bones[I]=Ref.FindBoneIndex(ProbeBones[I]);
            if(Bones[I]==INDEX_NONE)continue;
            FTransform T=Bind[Bones[I]];
            for(int J=Ref.GetParentIndex(Bones[I]);J!=INDEX_NONE;J=Ref.GetParentIndex(J))T*=Bind[J];
            InverseRef[I]=T.Inverse();
        }
    }
};
struct FPoint{FVector P;double Mobile;uint8 Part;};
struct FLeg {
    FVector Hip,Knee,Ankle;double Sign=1.;
    TArray<FPoint,TInlineAllocator<88>> Points;
    FQuat Open(const FVector& Rest,const FVector& End,double Amount)const{
        const FVector New=FMath::Lerp(Rest.GetSafeNormal(),End.GetSafeNormal(),Amount).GetSafeNormal();
        return FQuat::FindBetweenNormals(Rest.GetSafeNormal(),New);
    }
    template<typename F> double MinimumMove(F&& Clearance,double Baseline,double Margin)const{
        if(Baseline>=Margin)return 0.;
        double Best=0.,BestGap=Baseline;
        // Some bent-knee poses improve before reaching the largest angle.
        for(int Trial=1;Trial<=4;++Trial){
            const double T=Trial*.25,Gap=Clearance(T);
            if(Gap>=Margin){
                double Lo=T-.25,Hi=T;
                for(int I=0;I<5;++I){const double Mid=.5*(Lo+Hi);if(Clearance(Mid)>=Margin)Hi=Mid;else Lo=Mid;}
                return Hi;
            }
            if(Gap>BestGap){BestGap=Gap;Best=T;}
        }
        return Best;
    }
    double Fit(const FBody& Skin,FQuat& Upper,FQuat& Lower,double Weight)const{
        auto UpperRotation=[&](double T){return Open(Knee-Hip,FVector(.16,Sign,.48),T);};
        auto ThighClear=[&](double T){
            const FQuat Rot=UpperRotation(T);double Gap=1000.;
            for(const auto& S:Points)if(S.Part==0){
                const FVector P=S.P+S.Mobile*(Hip+Rot.RotateVector(S.P-Hip)-S.P);
                Gap=FMath::Min(Gap,Skin.Distance(P));
            }
            return Gap;
        };
        // Blended garment vertices near the hip share skin weights with
        // the pelvis. Allow for their final post-pose fold correction.
        const double T=MinimumMove(ThighClear,ThighClear(0.),3.8)*Weight;
        Upper=UpperRotation(T);const FVector K=Hip+Upper.RotateVector(Knee-Hip);
        const FVector Shin=Ankle-Knee;
        auto ShinRotation=[&](double A){return Open(Shin,FVector(-.24,Sign,-.39),A);};
        auto BootClear=[&](double A){
            const FQuat R=ShinRotation(A);const FVector Foot=K+R.RotateVector(Shin);
            double Gap=1000.;
            for(const auto& S:Points)if(S.Part!=0){
                const FVector P=S.Part==1?K+R.RotateVector(S.P-Knee):Foot+S.P-Ankle;
                Gap=FMath::Min(Gap,Skin.Distance(P));
            }
            return Gap;
        };
        const double B=MinimumMove(BootClear,BootClear(0.),1.4)*Weight;Lower=ShinRotation(B);
        return FMath::Max(T,B);
    }
};
}
bool DerbyMountFit::Available(){return !Field().IsEmpty();}
bool DerbyMountFit::Fit(int32 Number,double Idle,double Run,double Mix,double Weight,USkeletalMeshComponent* Horse,
                        USkeletalMeshComponent* Rider,UPoseableMeshComponent* Pose,bool AlreadyPosed){
    if(Weight<.0001 || !Horse || !Rider || !Pose || !Rider->GetSkinnedAsset() || Number<0 || Number>=UE_ARRAY_COUNT(Shapes) || Shapes[Number]<0 || Field().IsEmpty())return AlreadyPosed;
    const auto& Ref=Rider->GetSkinnedAsset()->GetRefSkeleton();
    // All participating seats use the same refined riding rig and bind coordinate system.
    static const FSkin Rig(Ref);
    USkinnedMeshComponent* Shown=AlreadyPosed?static_cast<USkinnedMeshComponent*>(Pose):Rider;
    const auto& Global=Shown->GetComponentSpaceTransforms();
    FTransform InMount=Rider->GetComponentTransform().GetRelativeTransform(Horse->GetComponentTransform());
    FBody Surface(Shapes[Number],Idle,Run,Mix);
    const int Pelvis=Ref.FindBoneIndex(TEXT("hip"));
    if(!Global.IsValidIndex(Pelvis))return AlreadyPosed;
    const double Scale=InMount.GetScale3D().Z;
    const double HipZ=InMount.TransformPosition(Global[Pelvis].GetLocation()).Z;
    const double Lift=FMath::Clamp(Surface.Dorsal+11.8*Scale-HipZ,0.,16.*Scale)*Weight;
    if(Lift>.01){
        Rider->AddWorldOffset(Horse->GetComponentTransform().TransformVector(FVector(0,0,Lift)));
        InMount=Rider->GetComponentTransform().GetRelativeTransform(Horse->GetComponentTransform());
    }
    FTransform SkinToPose[UE_ARRAY_COUNT(ProbeBones)];
    for(int I=0;I<UE_ARRAY_COUNT(ProbeBones);++I){
        const int B=Rig.Bones[I];if(!Global.IsValidIndex(B))return AlreadyPosed;
        SkinToPose[I]=Rig.InverseRef[I]*Global[B]*InMount;
    }
    bool Changed=false;
    for(int Side=0;Side<2;++Side){
        const bool L=Side==0;
        const int H=Ref.FindBoneIndex(L?TEXT("thigh_L"):TEXT("thigh_R")),K=Ref.FindBoneIndex(L?TEXT("leg_L"):TEXT("leg_R")),F=Ref.FindBoneIndex(L?TEXT("foot_L"):TEXT("foot_R"));
        if(!Global.IsValidIndex(H)||!Global.IsValidIndex(K)||!Global.IsValidIndex(F))continue;
        FLeg Leg;Leg.Hip=InMount.TransformPosition(Global[H].GetLocation());Leg.Knee=InMount.TransformPosition(Global[K].GetLocation());Leg.Ankle=InMount.TransformPosition(Global[F].GetLocation());
        Leg.Sign=Leg.Knee.Y>Leg.Hip.Y?1.:-1.;
        for(int I=SideOffsets[Side];I<SideOffsets[Side+1];++I){
            const auto& A=SkinProbes[I];const FVector Rest(A.X,A.Y,A.Z);FVector Pos=FVector::ZeroVector;double Mobile=0.;
            for(int J=A.Start;J<A.Start+A.Count;++J){const auto& W=SkinWeights[J];Pos+=SkinToPose[W.Bone].TransformPosition(Rest)*W.W;if(Branch[W.Bone])Mobile+=W.W;}
            Leg.Points.Add({Pos,Mobile,A.Part});
        }
        FQuat Upper,Lower;const double Move=Leg.Fit(Surface,Upper,Lower,Weight);
        if(Move<.0001)continue;
        if(!Changed && !AlreadyPosed)Pose->BoneSpaceTransforms=Rider->GetBoneSpaceTransforms();
        Changed=true;
        // Define the two world-space joint rotations independently. The ankle
        // retains its original boot angle, carrying its attached stirrup with it.
        const FQuat MountR=InMount.GetRotation();
        const FQuat HRot=(MountR.Inverse()*Upper*MountR*Global[H].GetRotation()).GetNormalized();
        const FQuat KRot=(MountR.Inverse()*Lower*MountR*Global[K].GetRotation()).GetNormalized();
        auto& Locals=Pose->BoneSpaceTransforms;
        Locals[H].SetRotation((Global[Ref.GetParentIndex(H)].GetRotation().Inverse()*HRot).GetNormalized());
        Locals[K].SetRotation((HRot.Inverse()*KRot).GetNormalized());
        Locals[F].SetRotation((KRot.Inverse()*Global[F].GetRotation()).GetNormalized());
    }
    if(Changed){Pose->MarkRefreshTransformDirty();Pose->RefreshBoneTransforms(nullptr);}
    return AlreadyPosed||Changed;
}

void DerbyMountFit::Inspect(int32 Number,double Idle,double Run,double Mix,double Clock,double Gag,int Kind,
                           USkeletalMeshComponent* Horse,USkinnedMeshComponent* Visible){
#if UE_BUILD_DEVELOPMENT
    static const bool Active=FParse::Param(FCommandLine::Get(),TEXT("FestivalActs"));
    if(!Active || Number<0 || Number>=UE_ARRAY_COUNT(Shapes) || Shapes[Number]<0 || !Visible || !Visible->GetSkinnedAsset())return;
    // The giraffe climbs onto a separate neck contact track. Inspect its
    // mounted (saddle) pose here; the neck has its own surface contacts.
    if(Number==6 && Gag>=0. && Kind!=5 && Kind!=6)return;
    static double Last[15]{};static bool Seen[15]{};
    if(Seen[Number] && Clock>=Last[Number] && Clock-Last[Number]<.18)return;
    Seen[Number]=true;Last[Number]=Clock;
    const auto& Ref=Visible->GetSkinnedAsset()->GetRefSkeleton();
    static const FSkin Rig(Ref);
    const auto& Global=Visible->GetComponentSpaceTransforms();
    const FTransform InMount=Visible->GetComponentTransform().GetRelativeTransform(Horse->GetComponentTransform());
    FTransform Skin[UE_ARRAY_COUNT(ProbeBones)];
    for(int I=0;I<UE_ARRAY_COUNT(ProbeBones);++I){if(!Global.IsValidIndex(Rig.Bones[I]))return;Skin[I]=Rig.InverseRef[I]*Global[Rig.Bones[I]]*InMount;}
    FBody Volume(Shapes[Number],Idle,Run,Mix);
    double Gap[]={150.,150.,150.};
    for(const auto& P:SkinProbes){
        FVector Pos=FVector::ZeroVector;
        for(int I=P.Start;I<P.Start+P.Count;++I){const auto& W=SkinWeights[I];Pos+=W.W*Skin[W.Bone].TransformPosition(FVector(P.X,P.Y,P.Z));}
        Gap[P.Part]=FMath::Min(Gap[P.Part],Volume.Distance(Pos));
    }
    UE_LOG(LogTemp,Display,TEXT("Mount skin type=%d t=%.3f act=%d phase=%.3f thigh=%.2f shin=%.2f boot=%.2f cm"),Number+1,Clock,Kind,Gag,Gap[0],Gap[1],Gap[2]);
#endif
}
