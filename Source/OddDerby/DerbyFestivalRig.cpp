#include "DerbyFestivalRig.h"
#include "DerbyDuet.h"
#include "Core/TwinJet.h"
#include "ProceduralMeshComponent.h"
#include "DerbyHorseMove.h"
#include "DerbySaddleCloth.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/SkinnedMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/Actor.h"

namespace {
constexpr double Tau=2.*PI;
void ShapeExhaust(UProceduralMeshComponent* Plume) {
    // Inner blue shock diamonds and a longer orange shear layer meet
    // at the circular nozzle. Transparent tips soften the edge on turf.
    TArray<FVector> Vertices,Normals; TArray<int32> Faces[2];
    TArray<FVector2D> UV; TArray<FLinearColor> Colors;
    constexpr int Sides=16;
    constexpr float Positions[]={0,6,17,27,40,52,68,86,111,135};
    constexpr float Radii[]={4.2f,5.8f,7.8f,5.0f,8.2f,5.3f,7.2f,4.1f,3.1f,.12f};
    for(int Layer=0;Layer<2;++Layer){
        for(int Ring=0;Ring<UE_ARRAY_COUNT(Positions);++Ring){
            const float U=Positions[Ring]/Positions[UE_ARRAY_COUNT(Positions)-1];
            const float Radius=Radii[Ring]*(Layer?.59f:1.f);
            const float X=-Positions[Ring]*(Layer?.72f:1.f);
            for(int J=0;J<Sides;++J){
                const double A=Tau*J/Sides;
                Vertices.Emplace(X,Radius*FMath::Cos(A),Radius*FMath::Sin(A)*1.12+1.4*U*U);
                Normals.Emplace(0,FMath::Cos(A),FMath::Sin(A));
                UV.Emplace(U,float(J)/Sides);
                const FLinearColor Near=Layer?FLinearColor(2.4f,3.1f,3.8f):FLinearColor(.32f,.64f,1.8f);
                const FLinearColor Far=Layer?FLinearColor(.35f,.56f,1.9f):FLinearColor(2.8f,.53f,.08f);
                FLinearColor C=FMath::Lerp(Near,Far,FMath::Sqrt(U));
                C.A=(1.f-U)*(Layer?.85f:.46f);Colors.Add(C);
                if(Ring>0){
                    const int B=Vertices.Num()-1-J,K=(J+1)%Sides;
                    Faces[Layer].Append({B+J-Sides,B+K-Sides,B+J,B+J,B+K-Sides,B+K});
                }
            }
        }
    }
    for(int Layer=0;Layer<2;++Layer)Plume->CreateMeshSection_LinearColor(Layer,Vertices,Faces[Layer],Normals,UV,Colors,{},false);
}
void FitJetBracket(UProceduralMeshComponent* Bracket,double Side) {
    // Two straps are cut to the Horse.fbx croup sections at x=-60/-41 cm.
    // The last loop sits inside the pod's metal casing on each flank.
    constexpr double Y[]={0.,10.,20.,25.,28.,30.,34.,39.};
    constexpr double Z[2][8]={{161.1,161.1,151.0,145.3,141.9,139.7,138.,136.},
                              {164.1,164.1,158.5,154.1,149.2,144.7,142.,139.}};
    TArray<FVector> V,N;TArray<int32> T;TArray<FVector2D> UV;
    for(int Strap=0;Strap<2;++Strap){
        for(int I=0;I<8;++I){
            const FVector P((Strap?-41.:-60.)+53.51,Side*(Y[I]-40.),Z[Strap][I]+1.3-128.58);
            const int J=V.Num();
            V.Append({P+FVector(-2.1,0,0),P+FVector(2.1,0,0),P+FVector(-2.1,0,1.1),P+FVector(2.1,0,1.1)});
            N.Append({FVector::UpVector,FVector::UpVector,FVector::UpVector,FVector::UpVector});
            UV.Append({FVector2D(0,I/7.),FVector2D(1,I/7.),FVector2D(0,I/7.),FVector2D(1,I/7.)});
            if(!I)continue;
            for(const auto Edge:{FIntPoint(0,1),FIntPoint(1,3),FIntPoint(3,2),FIntPoint(2,0)}){
                int A=J+Edge.X,B=J+Edge.Y;if(Side>0.)Swap(A,B);
                T.Append({A-4,B-4,A,A,B-4,B});
            }
        }
    }
    Bracket->CreateMeshSection_LinearColor(0,V,T,N,UV,{},{},false);
}
double Envelope(double A){return A<0.?0.:FMath::Square(FMath::Sin(PI*FMath::Clamp(A,0.,1.)));}
FQuat JointDelta(USkinnedMeshComponent* Skin,FName Joint){
    const int Index=Skin->GetBoneIndex(Joint);
    if(Index==INDEX_NONE || !Skin->GetSkinnedAsset())return FQuat::Identity;
    const auto& Ref=Skin->GetSkinnedAsset()->GetRefSkeleton();
    const auto& Local=Ref.GetRefBonePose();
    FQuat Rest=Local[Index].GetRotation();
    for(int I=Ref.GetParentIndex(Index);I!=INDEX_NONE;I=Ref.GetParentIndex(I))Rest=Local[I].GetRotation()*Rest;
    return (Skin->GetSocketTransform(Joint,RTS_Component).GetRotation()*Rest.Inverse()).GetNormalized();
}
}
UStaticMeshComponent* UDerbyFestivalRig::Part(const TCHAR* Name)
{
    const FString Path=FCString::Strcmp(Name,TEXT("RecoveryCord"))==0?
        FString(TEXT("/Game/Environment/Geometry/CarrotCord.CarrotCord")):
        FCString::Strcmp(Name,TEXT("TrunkHorseMask"))==0?
        FString(TEXT("/Game/Characters/FestivalHorses/TrunkHorseMask.TrunkHorseMask")):
        FString::Printf(TEXT("/Game/Environment/EventField/%s.%s"),Name,Name);
    auto* Mesh=LoadObject<UStaticMesh>(nullptr,*Path);if(!Mesh)return nullptr;
    auto* C=NewObject<UStaticMeshComponent>(GetOwner());GetOwner()->AddInstanceComponent(C);
    C->SetupAttachment(this);C->SetStaticMesh(Mesh);C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    C->SetCanEverAffectNavigation(false);C->RegisterComponent();return C;
}
bool UDerbyFestivalRig::Build(int32 TypeIndex,float NoseOffset)
{
    Type=TypeIndex;NoseCm=NoseOffset;
    static const TArray<FString> Inventory[]={
        {},{TEXT("RoseMask"),TEXT("RoseWrap"),TEXT("RoseWrap"),TEXT("RoseWrap"),TEXT("RoseWrap")},
        {TEXT("RegentMane"),TEXT("HighBars")},{},{TEXT("MatadorCloth")},
        {},{},
        {},
        {TEXT("GoldRegent"),TEXT("HighBars"),TEXT("TurboFairing"),TEXT("TurboFairing")},{},
        {TEXT("TrunkHorseMask")},
        {TEXT("DrumBody"),TEXT("ParadeHead"),TEXT("ParadeLeg"),TEXT("ParadeLeg"),TEXT("ParadeLeg"),TEXT("ParadeLeg")},{},{},{}};
    if(Type<0||Type>=UE_ARRAY_COUNT(Inventory))return false;
    for(const auto& Name:Inventory[Type]){auto* C=Part(*Name);if(!C)return false;Gear.Add(C);}
    if(Type==8){
        auto* Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/Materials/M_JetExhaust.M_JetExhaust"));
        auto* BrushedMetal=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/Materials/M_Steel.M_Steel"));
        auto* HotCore=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/Materials/M_JetCore.M_JetCore"));
        if(!Material || !HotCore || !BrushedMetal)return false;
        for(int I=0;I<2;++I){
            auto* Bracket=NewObject<UProceduralMeshComponent>(GetOwner());
            GetOwner()->AddInstanceComponent(Bracket);Bracket->SetupAttachment(Gear[2+I]);
            Bracket->SetCanEverAffectNavigation(false);Bracket->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Bracket->RegisterComponent();FitJetBracket(Bracket,I?1.:-1.);Bracket->SetMaterial(0,BrushedMetal);
            auto* Jet=NewObject<UProceduralMeshComponent>(GetOwner());
            GetOwner()->AddInstanceComponent(Jet);Jet->SetupAttachment(Gear[2+I]);
            Jet->SetRelativeLocation(FVector(-54.8,0,7.7));
            Jet->SetCanEverAffectNavigation(false);Jet->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Jet->SetCastShadow(false);Jet->RegisterComponent();
            ShapeExhaust(Jet);Jet->SetMaterial(0,Material);Jet->SetMaterial(1,HotCore);Jet->SetVisibility(false);Exhaust.Add(Jet);
        }
    }
    if(Type==7){
        Duet=NewObject<UDerbyDuet>(GetOwner());GetOwner()->AddInstanceComponent(Duet);
        Duet->SetupAttachment(this);Duet->RegisterComponent();
        if(!Duet->Build())return false;
    }
    if(Type==11){
        // The small costume boots contain their own striped ankle cuffs. A
        // tapered dark liner continues each cuff up into the moving shell.
        auto* Cloth=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/Materials/M_Ink.M_Ink"));
        if(!Cloth)return false;
        for(int I=0;I<4;++I){auto* Liner=Part(TEXT("RecoveryCord"));if(!Liner)return false;
            Liner->SetMaterial(0,Cloth);Gear.Add(Liner);}
    }
    if(Type==10){
        const double Length=Gear[0]->GetStaticMesh()->GetBoundingBox().GetSize().X;
        if(Length<UE_SMALL_NUMBER)return false;
        MaskScale=106./Length;
        // Furthest real muzzle vertex of the bare mask; FBX to UE mirrors Y.
        MuzzleTip=FVector(56.8518,-3.3375,-15.1774)*(Length/64.8626);
    }
    const TCHAR* Effect=Type==1?TEXT("Petal"):(Type==4||Type==5||Type==9)?TEXT("MeadowTurf"):TEXT("GoldBeat");
    // Only the rose and the turf-scuff routines actually shed anything.
    // Floating gold chips next to a tyre or a rider used to read as broken gear.
    if(Type==1||Type==4||Type==5||Type==9)for(int I=0;I<5;++I){auto* C=Part(Effect);if(!C)return false;C->SetCastShadow(false);C->SetVisibility(false);Confetti.Add(C);}
    NumberCloth=NewObject<UDerbySaddleCloth>(GetOwner());GetOwner()->AddInstanceComponent(NumberCloth);
    USceneComponent* Mount=Duet?Duet->RearShell():Type==11?static_cast<USceneComponent*>(Gear[0].Get()):this;
    NumberCloth->SetupAttachment(Mount);
    NumberCloth->RegisterComponent();
    return NumberCloth->Fit(Type);
}
void UDerbyFestivalRig::SetBib(int32 OneBased){if(NumberCloth)NumberCloth->AssignNumber(OneBased);}
FVector UDerbyFestivalRig::BibWorld(const FVector* Viewer) const{return NumberCloth?NumberCloth->CentreWorld(Viewer):GetComponentLocation();}
void UDerbyFestivalRig::DrapeSaddle(double Idle,double Run,double Blend){NumberCloth->Drape(Idle,Run,Blend);}
void UDerbyFestivalRig::SetInside(bool Inside){
    bInside=Inside;if(NumberCloth)NumberCloth->SetVisibility(!Inside);
    if(Duet)Duet->SetInside(Inside);
}
void UDerbyFestivalRig::SetRivalContext(double Side,bool FinalLap){
    RivalSide=Side;
    if(Duet)Duet->SetRivalContext(Side,FinalLap);
}
void UDerbyFestivalRig::PoseBody(double Phase,double Alpha,int32 Kind,double Clock,bool Running){
    if(Duet){
        // The foremost edge of the folded muzzle is the photo-finish marker.
        SetRelativeLocationAndRotation(FVector(-163.6,0,0),FRotator::ZeroRotator);
        Duet->Pose(Phase,Alpha,Kind,Clock,Running);
        return;
    }
    SetRelativeTransform(FDerbyHorseMove::Body(Type,Phase,Alpha,Kind,Clock,Running,NoseCm));
}
FVector UDerbyFestivalRig::CostumeNose() const{
    if(Duet)return Duet->Nose();
    return Gear.IsValidIndex(1)?Gear[1]->GetComponentTransform().TransformPosition(FVector(110,0,32)):GetComponentLocation();
}
FVector UDerbyFestivalRig::CostumeFoot(int32 I) const{
    if(Duet)return Duet->Foot(I);
    return Gear.IsValidIndex(I+2)?Gear[I+2]->GetComponentLocation():GetComponentLocation();
}
FVector UDerbyFestivalRig::DuetEye() const{return Duet?Duet->Eye():GetComponentLocation();}
FVector UDerbyFestivalRig::MaskNose() const{
    return Type==10 && Gear.Num()?Gear[0]->GetComponentTransform().TransformPosition(MuzzleTip):GetComponentLocation();
}
void UDerbyFestivalRig::PrepareLooseTack(USkeletalMeshComponent* Rider){
    if(Type!=1 && Type!=6 && Type!=9 && Type!=10)return;
    ReinsSlot=Rider->GetMaterialIndex(TEXT("SaddleLeather"));IronsSlot=Rider->GetMaterialIndex(TEXT("BitMetal"));
    if(ReinsSlot==INDEX_NONE || IronsSlot==INDEX_NONE)return;
    LooseTack=NewObject<UPoseableMeshComponent>(GetOwner());
    GetOwner()->AddInstanceComponent(LooseTack);LooseTack->SetupAttachment(Rider->GetAttachParent());
    LooseTack->SetCollisionEnabled(ECollisionEnabled::NoCollision);LooseTack->SetCanEverAffectNavigation(false);
    LooseTack->SetVisibility(false);LooseTack->RegisterComponent();
    FDerbyHorseMove::PrepareOverlay(Rider,LooseTack);
    for(int L=0;L<Rider->GetSkinnedAsset()->GetLODNum();++L)
        for(int M=0;M<Rider->GetNumMaterials();++M)
            LooseTack->ShowMaterialSection(M,INDEX_NONE,M==ReinsSlot || M==IronsSlot,L);
}
void UDerbyFestivalRig::LeaveTackOnMount(double Release,USkeletalMeshComponent* Rider,UPoseableMeshComponent* RiderPose,
                                        USkinnedMeshComponent* Horse,FVector SeatedOrigin){
    if(!LooseTack)return;
    const bool Released=Release>.001 || Type==6;
    if(Released!=LooseTack->IsVisible()){
        for(int L=0;L<Rider->GetSkinnedAsset()->GetLODNum();++L){
            Rider->ShowMaterialSection(ReinsSlot,INDEX_NONE,!Released,L);
            Rider->ShowMaterialSection(IronsSlot,INDEX_NONE,!Released,L);
            RiderPose->ShowMaterialSection(ReinsSlot,INDEX_NONE,!Released,L);
            RiderPose->ShowMaterialSection(IronsSlot,INDEX_NONE,!Released,L);
        }
        LooseTack->SetVisibility(Released);
    }
    if(!Released)return;
    FTransform Seated=Rider->GetRelativeTransform();Seated.SetTranslation(SeatedOrigin);
    LooseTack->SetRelativeTransform(Seated);
    LooseTack->BoneSpaceTransforms=Rider->GetBoneSpaceTransforms();
    LooseTack->MarkRefreshTransformDirty();LooseTack->RefreshBoneTransforms(nullptr);
    for(const FName Grip:{FName(TEXT("ReinGrip_L")),FName(TEXT("ReinGrip_R"))}){
        FTransform Resting=Rider->GetSocketTransform(Grip,RTS_Component);
        Resting.AddToTranslation(FVector(-5.,0.,-17.)*Release);
        LooseTack->SetBoneTransformByName(Grip,Resting,EBoneSpaces::ComponentSpace);
    }
    if(Type==10){FitMaskReins(Rider,LooseTack,true);return;}
    if(!Horse->DoesSocketExist(TEXT("PhotoNose")) || !Horse->DoesSocketExist(TEXT("Horse_Head")))return;
    const int Bit=Rider->GetBoneIndex(TEXT("BitAnchor"));if(Bit==INDEX_NONE)return;
    // Mesh centres measured on both original metal bit rings and the native
    // photo joint. The tower rig moves both with the same head translation.
    const double Size=(Type==9||Type==14)?.84:1.;
    const FQuat Head=JointDelta(Horse,TEXT("Horse_Head"));
    const FVector Rings=Horse->GetSocketTransform(TEXT("PhotoNose"),RTS_Component).GetLocation()
        +Head.RotateVector(FVector(-13.411,0.,7.1865)*Size);
    const FTransform Space=LooseTack->GetComponentTransform();
    const FVector Goal=Space.InverseTransformPosition(Horse->GetComponentTransform().TransformPosition(Rings));
    const auto& Ref=Rider->GetSkinnedAsset()->GetRefSkeleton();
    const auto& Bind=Ref.GetRefBonePose();FTransform Rest=Bind[Bit];
    for(int P=Ref.GetParentIndex(Bit);P!=INDEX_NONE;P=Ref.GetParentIndex(P))Rest*=Bind[P];
    const FTransform Live=LooseTack->GetSocketTransform(TEXT("BitAnchor"),RTS_Component);
    const FVector End=Live.TransformPosition(Rest.InverseTransformPosition(FVector(146.591,0.,177.959)));
    FTransform Corrected=Live;Corrected.AddToTranslation((Goal-End)*(Type==6?1.:Release));
    LooseTack->SetBoneTransformByName(TEXT("BitAnchor"),Corrected,EBoneSpaces::ComponentSpace);
    LooseTack->MarkRefreshTransformDirty();LooseTack->RefreshBoneTransforms(nullptr);
}
bool UDerbyFestivalRig::FitMaskReins(USkeletalMeshComponent* Rider,UPoseableMeshComponent* Posed,bool AlreadyPosed) const
{
    if(Type!=10||Gear.IsEmpty()||!Rider->GetSkinnedAsset())return AlreadyPosed;
    if(Posed->GetSkinnedAsset()!=Rider->GetSkinnedAsset())FDerbyHorseMove::PrepareOverlay(Rider,Posed);
    const FName Bit(TEXT("BitAnchor"));const int Index=Rider->GetBoneIndex(Bit);
    if(Index==INDEX_NONE)return AlreadyPosed;
    if(!AlreadyPosed)Posed->BoneSpaceTransforms=Rider->GetBoneSpaceTransforms();
    const auto& Ref=Rider->GetSkinnedAsset()->GetRefSkeleton();
    const auto& Bind=Ref.GetRefBonePose();FTransform Rest=Bind[Index];
    for(int P=Ref.GetParentIndex(Index);P!=INDEX_NONE;P=Ref.GetParentIndex(P))Rest*=Bind[P];
    // Measured centres between the two real bit rings on the mask and the two
    // terminal rings of the authored leather reins in the rider bind mesh (cm).
    const FTransform Mask=Gear[0]->GetComponentTransform().GetRelativeTransform(Posed->GetComponentTransform());
    FTransform Delta=Mask;
    Delta.SetTranslation(Mask.TransformPosition(FVector(42.72,0,-9.032))-
                         Mask.TransformVector(FVector(146.591,0,177.959)));
    Posed->SetBoneTransformByName(Bit,Rest*Delta,EBoneSpaces::ComponentSpace);
    Posed->MarkRefreshTransformDirty();Posed->RefreshBoneTransforms(nullptr);
    return true;
}
void UDerbyFestivalRig::Dress(const FVector& Seat,const FVector& Nose,double Phase,double Alpha,int32 Kind,bool Running,USkinnedMeshComponent* Horse,USkinnedMeshComponent* Rider)
{
    const double e=Envelope(Alpha),a=FMath::Max(Alpha,0.),wave=FMath::Sin(a*Tau),cycle=Running?Phase*Tau:0.;
    auto locate=[&](int I,FVector At,FQuat Orient=FQuat::Identity,FVector Scale=FVector::OneVector){
        if(Gear.IsValidIndex(I))Gear[I]->SetRelativeTransform(FTransform(Orient,At,Scale));};
    auto socket=[&](FName N,FVector Default){return Horse->DoesSocketExist(N)?Horse->GetSocketTransform(N,RTS_Component).GetLocation():Default;};
    if(Type!=4 && Type!=5 && Type!=7 && Type!=8 && Type!=10 && Type!=11)NumberCloth->MountOnSkin(Horse);
    const FQuat Head=(Type==1||Type==2||Type==8)?JointDelta(Horse,TEXT("Horse_Head")):FQuat::Identity;
    if(Type==1){
        locate(0,Nose,Head);
        static const FName Ankles[]={TEXT("Horse_Hand_L"),TEXT("Horse_Hand_R"),TEXT("Horse_Foot_L"),TEXT("Horse_Foot_R")};
        static const FName Knees[]={TEXT("Horse_Forearm_L"),TEXT("Horse_Forearm_R"),TEXT("Horse_Shin_L"),TEXT("Horse_Shin_R")};
        for(int I=0;I<4;++I){
            const FVector Low=socket(Ankles[I],FVector::ZeroVector),Leg=socket(Knees[I],Low+FVector(0,0,25))-Low;
            const double Length=Leg.Size(),ZScale=Length*.76/25.;
            const FVector Up=Leg.GetSafeNormal();const FQuat Align=FQuat::FindBetweenNormals(FVector::UpVector,Up);
            locate(1+I,Low+Up*(Length*.12-8.*ZScale),Align,FVector(.90,.90,ZScale));
        }
    }else if(Type==2||Type==8){
        const FVector Poll=(socket(TEXT("Horse_ear_R"),Nose)+socket(TEXT("Horse_ear_L"),Nose))*.5;
        locate(0,Poll+Head.RotateVector(FVector(-2.,0,-3.)),Head);
        locate(1,Seat+FVector(31,0,10));
        if(Type==8){
            // Horse_Spine drives the pelvis, while the tail itself swings
            // independently. A rigid bilateral bracket stays fixed to the rump.
            const FQuat Pelvis=JointDelta(Horse,TEXT("Horse_Spine"));
            const FVector Back=socket(TEXT("Horse_Spine"),FVector(-41.51,0,131.58));
            NumberCloth->SetRelativeTransform(FTransform(Pelvis,Back+Pelvis.RotateVector(FVector(-12.,0.,-3.))));
            const double Power=Running && (Kind==0 || Kind==3)?derby::event::jet::Throttle(a):0.;
            for(int I=0;I<2;++I){
                const double Side=I?1.:-1.;
                const FVector Pod=Back+Pelvis.RotateVector(FVector(-12.,Side*40.,-3.));
                locate(2+I,Pod,Pelvis);
                auto* Jet=Exhaust[I].Get();
                Jet->SetVisibility(Power>.001);
                if(Power>.001){
                    const double Pulse=1.+.033*FMath::Sin(33.*a+I*.41)+.019*FMath::Sin(79.*a);
                    Jet->SetRelativeScale3D(FVector(Power*Pulse,FMath::Sqrt(Power),FMath::Sqrt(Power)));
                }
            }
        }
    }else if(Type==4){
        const FVector Grip=GetComponentTransform().InverseTransformPosition(Rider->GetSocketLocation(TEXT("hand_L")));
        const double Flourish=Kind==2||Kind==3?FMath::SmoothStep(.12,.58,a)*(1.-FMath::SmoothStep(.67,.99,a)):0.;
        locate(0,Grip,FRotator(-19.+31.*e+47.*Flourish,90.*Flourish,-28.*e*wave-36.*Flourish).Quaternion(),FVector(.74+.55*e));
    }else if(Type==10){
        const FVector End=socket(TEXT("Joint029"),Nose);
        const FVector TipTangent=(End-socket(TEXT("Joint031"),End-FVector(0,0,1))).GetSafeNormal();
        // The final joint slips into the open throat. Its upright bend carries the
        // hood while the muzzle still faces the race, even at maximum extension.
        const FQuat Face=FRotator(8.+4.*TipTangent.X+e*4.*wave,
            FMath::Clamp(28.*TipTangent.Y,-14.,14.),FMath::Clamp(-8.*TipTangent.Y,-5.,5.)).Quaternion();
        // The cut behind the jaw is diagonal. At this measured section both
        // cheeks enclose the trunk, including the reverse-side sprint shot.
        const FVector Throat(16.,0.,1.);
        locate(0,End-Face.RotateVector(Throat*MaskScale),Face,FVector(MaskScale));
    }else if(Type==11){
        const bool Trick=Running && Kind!=1 && Kind<5 && Alpha>=0.;
        // The barrel turns around its lengthwise axle while the performers and
        // the head keep their footing and stay upright. Rotate about the shell centre.
        const double Revolution=Trick?360.*FMath::SmoothStep(.19,.80,a):0.;
        const FQuat BarrelRoll=FRotator(0,0,Revolution+4.*FMath::Sin(cycle)).Quaternion();
        const FVector Axle(-2.,0.,103.);
        locate(0,Axle-BarrelRoll.RotateVector(Axle)+FVector(0,0,2.*FMath::Sin(cycle*2.)),BarrelRoll);
        const double Look=Kind>=5?FMath::SmoothStep(.03,.24,a)*(1.-FMath::SmoothStep(.59,.91,a)):0.;
        const double Nod=Kind==6?FMath::SmoothStep(.18,.36,a)*(1.-FMath::SmoothStep(.39,.54,a)):0.;
        const FQuat HeadTilt=FRotator(6.*FMath::Sin(cycle)-18.*Nod,8.*wave*e+29.*RivalSide*Look,4.*RivalSide*Look).Quaternion();
        const FVector Hinge(17.,0.,7.);
        const double Peek=(Kind==3 || Kind==4 || Kind>=5) && Running?FMath::SmoothStep(.16,.45,a)*(1.-FMath::SmoothStep(.68,.90,a)):0.;
        locate(1,FVector(25.+12.*Peek,0.,115.+4.*FMath::Cos(cycle)+24.*Peek)+Hinge-HeadTilt.RotateVector(Hinge),HeadTilt);
        for(int I=0;I<4;++I){
            const double Step=cycle+(I==1||I==2?PI:0.)+(I>1?.52:0.)+(Type==11?.3:0.);
            const double U=FMath::Frac(Step/Tau),Stance=.19;
            const double Recover=FMath::Clamp((U-Stance)/(1.-Stance),0.,1.);
            const double Swing=FMath::Square(FMath::Sin(PI*Recover));
            // Planted shoes move back one centimetre for each centimetre of
            // course movement. The return arc has matching speed at both ends.
            const double Stride=340.;
            const double X=Stride*(.5*Stance-U+Recover*Recover*(3.-2.*Recover));
            const double Side=I%2?1.:-1.;
            locate(I+2,FVector((I<2?56.:-63.)+(Running?X:0.),Side*17.,Running?19.*Swing:0.),
                FRotator(Running?14.*Swing*FMath::Sin(Tau*Recover):0.,Side*10.,0).Quaternion());
            const FVector Hip(I<2?46.:-54.,Side*16.,90.);
            const FVector Cuff=Gear[I+2]->GetRelativeTransform().TransformPosition(FVector(0.,0.,28.));
            const FVector Seam=Cuff-Hip;
            locate(6+I,Hip,Seam.Rotation().Quaternion(),FVector(Seam.Size()/48.,21.,23.));
        }
    }
    for(int I=0;I<Confetti.Num();++I){
        UStaticMeshComponent* C=Confetti[I].Get();
        const bool Turf=Type==4||Type==5||Type==9;
        const bool Visible=e>.09 && !(bInside&&Type==1) && (Running||!Turf);C->SetVisibility(Visible);
        if(!Visible)continue;
        const double t=FMath::Frac(a*(Kind==2?2.6:1.75)+I*.2),side=I%2?1.:-1.;
        const FVector Origin=Type==1?Nose:Turf?FVector(-65,0,4):Seat;
        const double scale=e*(.23+.8*FMath::Sin(t*PI))*(Type==1?1.48:Turf?2.:.55);
        FVector P=Origin+FVector(-20.-110.*t,side*(16.+35.*t),Turf?32.*FMath::Sin(PI*t):23.+44.*FMath::Sin(PI*t));
        if(Type==1 && Kind==3){
            const double Ring=Tau*I/Confetti.Num()+2.*a;
            P=Origin+FVector(14.-95.*FMath::SmoothStep(.57,.97,a),48.*e*FMath::Cos(Ring),29.+42.*e*FMath::Sin(Ring));
        }
        C->SetRelativeTransform(FTransform(FRotator(70.*t,190.*t+I*41,74.*FMath::Sin(t*Tau)),P,FVector(scale)));
    }
}
