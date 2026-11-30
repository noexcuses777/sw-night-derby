#include "DerbyHorseMove.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkinnedAsset.h"
#include "GameFramework/Actor.h"
#include "ReferenceSkeleton.h"

namespace {
constexpr double Tau=2.*PI;
double S(double Low,double High,double X){return FMath::SmoothStep(Low,High,X);}
double Envelope(double A){return S(.01,.24,A)*(1.-S(.72,.99,A));}

struct FStagePose
{
    FVector Translation=FVector::ZeroVector, Pivot=FVector(0.,0.,90.);
    double Pitch=0.,Yaw=0.,Roll=0.;
};

// Artist coordinates are expressed in the live mesh's frame (+X course forward,
// +Z up). Import bone rolls differ between the horse, elephant and bull. Convert
// the requested rotation to the sampled parent's frame before rotating the joint.
class FJointPose
{
public:
    FJointPose(USkeletalMeshComponent* InBase, UPoseableMeshComponent* InOut)
        : Base(InBase),Out(InOut),Ref(InBase->GetSkinnedAsset()->GetRefSkeleton()) {}
    void Turn(FName Bone,double Pitch,double Yaw=0.,double Roll=0.)
    {
        const int32 I=Ref.FindBoneIndex(Bone);
        if(!Out->BoneSpaceTransforms.IsValidIndex(I))return;
        const FQuat Parent=ParentTransform(I).GetRotation();
        const FQuat Change=FRotator(Pitch,Yaw,Roll).Quaternion();
        auto& Local=Out->BoneSpaceTransforms[I];
        Local.SetRotation((Parent.Inverse()*Change*Parent*Local.GetRotation()).GetNormalized());
        Touched=true;
    }
    void Slide(FName Bone,FVector Delta)
    {
        const int32 I=Ref.FindBoneIndex(Bone);
        if(!Out->BoneSpaceTransforms.IsValidIndex(I))return;
        auto& Local=Out->BoneSpaceTransforms[I];
        Local.AddToTranslation(ParentTransform(I).InverseTransformVector(Delta));Touched=true;
    }
    void FoldLeg(FName Upper,FName Lower,FName Ankle,bool Front,double Blend)
    {
        if(Blend<=0.)return;
        const int H=Ref.FindBoneIndex(Upper),K=Ref.FindBoneIndex(Lower),F=Ref.FindBoneIndex(Ankle);
        if(F==INDEX_NONE||H==INDEX_NONE||K==INDEX_NONE)return;
        auto At=[&](int I){
            FTransform T=Out->BoneSpaceTransforms[I];
            for(int P=Ref.GetParentIndex(I);P!=INDEX_NONE;P=Ref.GetParentIndex(P))T*=Out->BoneSpaceTransforms[P];
            return T;
        };
        auto Point=[&](int Joint,int Child,const FVector& Goal){
            const FVector Pivot=At(Joint).GetLocation();
            const auto Change=FQuat::FindBetweenNormals((At(Child).GetLocation()-Pivot).GetSafeNormal(),(Goal-Pivot).GetSafeNormal());
            const int P=Ref.GetParentIndex(Joint);
            const FQuat Axes=P==INDEX_NONE?FQuat::Identity:At(P).GetRotation();
            auto& Local=Out->BoneSpaceTransforms[Joint];
            Local.SetRotation((Axes.Inverse()*Change*Axes*Local.GetRotation()).GetNormalized());
        };
        const FVector Hip=At(H).GetLocation(),Knee=At(K).GetLocation(),Hock=At(F).GetLocation();
        const FVector Goal=FMath::Lerp(Hock,FVector(Front?38.:-52.,Hock.Y,Front?69.:67.),Blend);
        const FVector N=(Goal-Hip).GetSafeNormal();
        const double A=(Knee-Hip).Length(),B=(Hock-Knee).Length();
        const double D=FMath::Clamp((Goal-Hip).Length(),FMath::Abs(A-B)+.01,A+B-.01);
        if(D<.02)return;
        const FVector Pole=FMath::Lerp(Knee-Hip,FVector(Front?82.:-82.,0.,-16.),Blend);
        const FVector Bend=(Pole-N*FVector::DotProduct(Pole,N)).GetSafeNormal();
        const double Along=(A*A-B*B+D*D)/(2.*D);
        Point(H,K,Hip+N*Along+Bend*FMath::Sqrt(FMath::Max(0.,A*A-Along*Along)));
        Point(K,F,Hip+N*D);
        Touched=true;
    }
    bool Touched=false;
private:
    FTransform ParentTransform(int32 I) const
    {
        const int32 Parent=Ref.GetParentIndex(I);
        const auto& Global=Base->GetComponentSpaceTransforms();
        return Global.IsValidIndex(Parent)?Global[Parent]:FTransform::Identity;
    }
    USkeletalMeshComponent* Base;
    UPoseableMeshComponent* Out;
    const FReferenceSkeleton& Ref;
};

// Orient every weighted trunk segment separately. The goal is an arcing,
// weight-bearing lower third and an upright upper third, including the idle loop.
void LiftTrunk(USkeletalMeshComponent* Base,UPoseableMeshComponent* Out,
               double Phase,double A,bool Running,bool Finale)
{
    static const FName Joints[]={TEXT("Joint041"),TEXT("Joint040"),TEXT("Joint039"),TEXT("Joint038"),
        TEXT("Joint037"),TEXT("Joint035"),TEXT("Joint034"),TEXT("Joint031"),TEXT("Joint029")};
    static const double Pitch[]={-8.,1.,16.,31.,53.,69.,79.,84.};
    const auto& Ref=Base->GetSkinnedAsset()->GetRefSkeleton();
    auto& Local=Out->BoneSpaceTransforms;
    int Chain[UE_ARRAY_COUNT(Joints)];
    for(int N=0;N<UE_ARRAY_COUNT(Joints);++N){
        Chain[N]=Ref.FindBoneIndex(Joints[N]);
        if(!Local.IsValidIndex(Chain[N]) || (N && Ref.GetParentIndex(Chain[N])!=Chain[N-1]))return;
    }
    FTransform Parent=FTransform::Identity;
    for(int I=Ref.GetParentIndex(Chain[0]);I!=INDEX_NONE;I=Ref.GetParentIndex(I))Parent*=Local[I];
    const double E=Envelope(A),Beat=Tau*Phase,Act=Tau*FMath::Max(A,0.);
    for(int N=0;N<UE_ARRAY_COUNT(Pitch);++N){
        const int B=Chain[N];const double T=N/7.;
        FTransform Current=Local[B]*Parent;
        const FVector Existing=Current.TransformVector(Local[Chain[N+1]].GetLocation()).GetSafeNormal();
        const double Bob=Running?(2.+1.7*T)*FMath::Sin(Beat-.9*T):0.;
        const double Bend=E*(Finale?10.:7.)*FMath::Sin(Act-1.5*T);
        const double Sway=(Running?2.*FMath::Sin(Beat-1.1*T):0.)+E*(Finale?19.:15.)*FMath::Sin(Act-1.15*T);
        const FVector Wanted=FRotator(Pitch[N]+Bob+Bend,Sway,0.).Vector();
        const FQuat Rot=(FQuat::FindBetweenNormals(Existing,Wanted)*Current.GetRotation()).GetNormalized();
        Local[B].SetRotation((Parent.GetRotation().Inverse()*Rot).GetNormalized());
        Current.SetRotation(Rot);Parent=Current;
    }
}

// The imported 0 A.D. horse has separate deformation hierarchies for its skin,
// mane and tail. Preserve the individually animated bind offsets of the hair
// cards when the routine bends the body chain underneath them.
void FollowHair(USkeletalMeshComponent* Base,UPoseableMeshComponent* Out)
{
    const auto& Ref=Base->GetSkinnedAsset()->GetRefSkeleton();
    const auto& Original=Base->GetComponentSpaceTransforms();
    auto& Local=Out->BoneSpaceTransforms;
    if(Original.Num()<Local.Num() || Local.IsEmpty())return;
    TArray<FTransform,TInlineAllocator<192>> Posed;
    Posed.SetNumUninitialized(Local.Num());
    for(int I=0;I<Local.Num();++I){
        const int P=Ref.GetParentIndex(I);
        Posed[I]=P==INDEX_NONE?Local[I]:Local[I]*Posed[P];
    }
    struct FPair {FName Hair,Body;};
    static const FPair Links[]={
        {TEXT("Mane_Horse_Spine_1"),TEXT("Horse_Spine_1")},{TEXT("Mane_Horse_Spine_2"),TEXT("Horse_Spine_2")},
        {TEXT("Mane_Horse_Neck"),TEXT("Horse_Neck")},{TEXT("Mane_Horse_Neck_1"),TEXT("Horse_Neck_1")},
        {TEXT("Mane_Horse_Neck_2"),TEXT("Horse_Neck_2")},{TEXT("Mane_Horse_Head"),TEXT("Horse_Head")},
        {TEXT("Mane_Horse_ear_L"),TEXT("Horse_ear_L")},{TEXT("Mane_Horse_ear_R"),TEXT("Horse_ear_R")},
        {TEXT("Mane_Horse_shoulder_L"),TEXT("Horse_shoulder_L")},{TEXT("Mane_Horse_upperarm_L"),TEXT("Horse_upperarm_L")},
        {TEXT("Tail_Horse_Spine"),TEXT("Horse_Spine")},{TEXT("Tail_Horse_Tail_base"),TEXT("Horse_Tail_base")},
        {TEXT("Tail_Horse_Tail"),TEXT("Horse_Tail")},{TEXT("Tail_Horse_Tail_2"),TEXT("Horse_Tail_2")},
        {TEXT("Tail_Horse_Tail_3"),TEXT("Horse_Tail_3")},{TEXT("Tail_Horse_Tail_4"),TEXT("Horse_Tail_4")},
        {TEXT("Tail_Horse_Tail_5"),TEXT("Horse_Tail_5")},{TEXT("Tail_Horse_Tail_6"),TEXT("Horse_Tail_6")},
        {TEXT("Tail_Horse_Tail_7"),TEXT("Horse_Tail_7")},{TEXT("Tail_Horse_Tail_8"),TEXT("Horse_Tail_8")},
        {TEXT("Tail_Horse_Tail_9"),TEXT("Horse_Tail_9")},{TEXT("Tail_Horse_Tail_10"),TEXT("Horse_Tail_10")}};
    TArray<int,TInlineAllocator<24>> Matched;
    for(const auto& Pair:Links){
        const int H=Ref.FindBoneIndex(Pair.Hair),B=Ref.FindBoneIndex(Pair.Body);
        if(!Posed.IsValidIndex(H)||!Posed.IsValidIndex(B))continue;
        Posed[H]=Original[H].GetRelativeTransform(Original[B])*Posed[B];
        Matched.Add(H);
    }
    for(int H:Matched){
        const int P=Ref.GetParentIndex(H);
        Local[H]=P==INDEX_NONE?Posed[H]:Posed[H].GetRelativeTransform(Posed[P]);
        Local[H].NormalizeRotation();
    }
}
}

FTransform FDerbyHorseMove::Body(int32 Type,double Phase,double A,int32 Kind,double Clock,bool Running,double NoseCm)
{
    FStagePose P;
    const double E=Envelope(A),Beat=FMath::Sin(Tau*Phase), Swing=FMath::Sin(Tau*FMath::Max(0.,A));
    if((Type==7 || Type==11) && Running){
        P.Roll=(Type==7?3.6:6.2)*Beat;
        P.Pitch=(Type==7?1.2:2.9)*FMath::Cos(Tau*Phase);
    }
    if(A>=0. && A<=1. && Kind==1){
        if(Type==7 || Type==11){
            // Catch → loss of balance → shell on its side → feet regain contact.
            // Barrel has a heavier second recoil and rolls beyond its balance point.
            const double Tipped=S(.14,.47,A)*(1.-S(.59,.94,A));
            P.Pivot.Z=Type==7?76.:70.;
            P.Roll+=(Type==7?87.:101.)*Tipped+7.*Swing*E;
            P.Pitch+=(Type==7?-8.:9.)*Swing*E;
            P.Translation.Z-=(Type==7?29.:22.)*Tipped;
            P.Translation.Y+=(Type==7?21.:25.)*Swing*E;
        }else{
            P.Pitch-=15.*E+7.*Swing*E;
            P.Roll+=14.*Swing*E;P.Translation.Z-=7.*E;
        }
    }else if(Kind==4 && Type!=7 && Type!=11){
        // The runners keep their feet under them at the shutter. The rider
        // supplies the salute/reach; a second rear or leap here would lurch the
        // whole body backwards against its calibrated nose station.
        P.Roll+=1.5*E*Beat;
    }else if(E>0.){
        switch(Type){
        case 0: // Hind feet carry the weight during the travelling sideways step.
            P.Pivot=FVector(-73.,0.,4.);P.Pitch=(Running?53.:13.)*E;
            P.Yaw=(Running?70.:12.)*E;P.Roll+=6.*Beat*E;
            if(Running && Kind==2)P.Yaw+=360.*S(.30,.78,A);
            break;
        case 1: P.Yaw=7.*E*Swing;P.Roll=3.*E*Beat;break;
        case 2: P.Yaw=14.*E*FMath::Sin(1.65*Tau*A);P.Roll=11.*E*FMath::Cos(1.65*Tau*A);break;
        case 3: P.Pivot=FVector(-95.,0.,35.);P.Pitch=3.0*E*FMath::Cos(2.*Tau*A);break;
        case 4: P.Pivot=FVector(42.,0.,58.);P.Pitch=-9.*E;P.Roll=4.*E*Beat;break;
        case 5: P.Roll=9.*E*Beat;P.Yaw=5.*E*Swing;break;
        case 6: P.Pivot=FVector(-27.,0.,73.);P.Roll=-5.*Swing*E;P.Pitch=3.*Swing*E;break;
        case 7: P.Roll+=11.*E*Swing;P.Yaw+=6.*E*Swing;break;
        case 8:{
            const double Second=S(.43,.55,A);
            P.Pitch=(-5.-5.*Second)*E+4.*FMath::Exp(-FMath::Square((A-.50)/.07));
            P.Roll=3.*E*Beat;break;
        }
        case 9:{
            // The pony copies a rear, then contrasts it with a quick crouch/leap.
            P.Pivot=FVector(-54.,0.,4.);
            P.Pitch=E*(22.*(1.-S(.40,.56,A))-6.*S(.45,.56,A));
            P.Translation.Z=Running?33.*S(.44,.62,A)*(1.-S(.66,.84,A)):0.;
            P.Yaw=11.*E*Swing;break;
        }
        case 10: P.Pitch=2.2*E;P.Roll=4.*E*Swing;break;
        case 11: P.Roll+=19.*E*Swing;P.Pitch+=5.*E*Beat;break;
        }
    }
    if(!Running){
        P.Roll*=.36;P.Yaw*=.7;
        if(Type!=0 && Type!=9)P.Pitch*=.4;
        P.Translation*=.2;
        if((Type==7||Type==11) && A>=0.)P.Roll+=1.2*FMath::Sin(Clock*2.);
    }
    const FRotator R(P.Pitch,P.Yaw,P.Roll);
    return FTransform(R,FVector(-NoseCm,0.,0.)+P.Translation+P.Pivot-R.RotateVector(P.Pivot),FVector::OneVector);
}

void FDerbyHorseMove::PrepareOverlay(USkeletalMeshComponent* Base,UPoseableMeshComponent* Out)
{
    if(!Base || !Out || !Base->GetSkinnedAsset())return;
    Out->SetSkinnedAssetAndUpdate(Base->GetSkinnedAsset());
    for(int32 Slot=0;Slot<Base->GetNumMaterials();++Slot)Out->SetMaterial(Slot,Base->GetMaterial(Slot));
}

bool FDerbyHorseMove::Layer(int32 Type,double Phase,double A,int32 Kind,bool Running,
                           USkeletalMeshComponent* Base,UPoseableMeshComponent* Out,bool AlreadyLayered,double RivalSide)
{
    if(!Base || !Out || !Base->GetSkinnedAsset() || Type==7 || Type==11 ||
       ((A<=.01 || A>=.99) && Type!=10))return AlreadyLayered;
    if(Out->GetSkinnedAsset()!=Base->GetSkinnedAsset())PrepareOverlay(Base,Out);
    if(!AlreadyLayered)Out->BoneSpaceTransforms=Base->GetBoneSpaceTransforms();
    FJointPose J(Base,Out);
    const double E=Envelope(A)*(Running?1.:.56);
    const double Wave=FMath::Sin(Tau*A);
    const double Feet=FMath::Sin(Tau*Phase);
    const double Quick=FMath::Sin(Tau*Phase+Tau*A);
    const bool Big=Kind==2;
    if(Type==10){
        LiftTrunk(Base,Out,Phase,Kind>=5?-1.:A,Running,Big);
        J.Touched=true;
        J.Turn(TEXT("Joint049"),0.,9.*E,16.*E*Wave);J.Turn(TEXT("Joint052"),0.,-9.*E,-16.*E*Wave);
    }else if(Kind>=5){
        // Eyes and poll register the runner in the adjacent lane before the
        // rider releases one hand. Return to the unaffected gallop on the run-in.
        const double Notice=S(.02,.22,A)*(1.-S(.61,.9,A));
        const double Nod=Kind==6?S(.22,.36,A)*(1.-S(.4,.56,A)):0.;
        if(Type==4){J.Turn(TEXT("Joint010"),-4.*Nod,8.*RivalSide*Notice);J.Turn(TEXT("Joint008"),-7.*Nod,11.*RivalSide*Notice);}
        else if(Type==5){J.Turn(TEXT("Joint021"),-3.*Nod,7.*RivalSide*Notice);J.Turn(TEXT("Joint018"),-6.*Nod,11.*RivalSide*Notice);}
        else{
            J.Turn(TEXT("Horse_Neck"),-2.*Nod,5.*RivalSide*Notice);
            J.Turn(TEXT("Horse_Neck_2"),-4.*Nod,8.*RivalSide*Notice);
            J.Turn(TEXT("Horse_Head"),-4.*Nod,8.*RivalSide*Notice);
            J.Turn(RivalSide>0.?TEXT("Horse_ear_L"):TEXT("Horse_ear_R"),-14.*Notice,15.*RivalSide*Notice);
        }
    }else if(Kind==4 && Type!=13){
        if(Type==4){J.Turn(TEXT("Joint010"),-4.*E);J.Turn(TEXT("Joint008"),-2.*E);}
        else if(Type==5)J.Turn(TEXT("Joint021"),-4.*E);
        else {
            J.Turn(TEXT("Horse_Neck"),-3.*E);J.Turn(TEXT("Horse_Head"),3.*E);
            J.Turn(TEXT("Horse_ear_L"),-14.*E);J.Turn(TEXT("Horse_ear_R"),-14.*E);
        }
    }else if(Kind==1){
        if(Type==4){J.Turn(TEXT("Joint010"),-16.*E);J.Turn(TEXT("Joint008"),7.*E,9.*E);}
        else if(Type==5){J.Turn(TEXT("Joint021"),-14.*E);J.Turn(TEXT("Joint018"),9.*E,10.*E);}
        else {J.Turn(TEXT("Horse_Neck"),-13.*E);J.Turn(TEXT("Horse_Head"),10.*E,11.*Wave*E);}
    }else switch(Type){
    case 0: {
        // Fold the knees independently and alternate the little paddling forelegs.
        J.Turn(TEXT("Horse_Arm_L"),(-31.+17.*Quick)*E,-9.*E);
        J.Turn(TEXT("Horse_Arm_R"),(-31.-17.*Quick)*E,9.*E);
        J.Turn(TEXT("Horse_Forearm_L"),(65.+18.*Quick)*E);
        J.Turn(TEXT("Horse_Forearm_R"),(65.-18.*Quick)*E);
        J.Turn(TEXT("Horse_Femur_L"),-17.*E*Feet,0.,8.*E*Feet);
        J.Turn(TEXT("Horse_Femur_R"), 17.*E*Feet,0.,-8.*E*Feet);
        J.Turn(TEXT("Horse_Neck"),-12.*E,-8.*E);
        J.Turn(TEXT("Horse_Neck_2"),-9.*E,-11.*E);break;
    }
    case 1:
        J.Turn(TEXT("Horse_Tail_base"),14.*E,23.*Wave*E);
        J.Turn(TEXT("Horse_Tail_3"),11.*E,31.*E*FMath::Sin(Tau*A-.55));
        J.Turn(TEXT("Horse_Tail_6"),8.*E,26.*E*FMath::Sin(Tau*A-1.));
        J.Turn(TEXT("Horse_Neck_1"),5.*E,10.*Wave*E);
        J.Turn(TEXT("Horse_Head"),-3.*E,9.*Wave*E);
        J.Turn(TEXT("Horse_ear_L"),0.,-14.*E); J.Turn(TEXT("Horse_ear_R"),0.,10.*E);break;
    case 2:
        J.Turn(TEXT("Horse_Neck"),-9.*E,10.*E*FMath::Sin(1.65*Tau*A));
        J.Turn(TEXT("Horse_Neck_2"),-4.*E,8.*E*FMath::Sin(1.65*Tau*A-.32));
        J.Turn(TEXT("Horse_Tail_base"),0.,-18.*E*FMath::Sin(1.65*Tau*A-.58));break;
    case 3:{
        const double Extension=E*(.53+.47*FMath::Sin(Tau*(A*2.-.12)))*(Big?1.17:1.);
        // Lengthen the weighted spinal intervals; their forelimbs, saddle mounts,
        // head and mane follow. Hindquarters keep their own natural proportions.
        J.Slide(TEXT("Horse_Spine_1"),FVector(18.*Extension,0.,0.));
        J.Slide(TEXT("Horse_Spine_2"),FVector(20.*Extension,0.,0.));
        J.Slide(TEXT("Horse_Neck"),FVector(9.*Extension,0.,0.));
        J.Turn(TEXT("Horse_Neck_1"),-5.*Extension);break;
    }
    case 4:
        J.Turn(TEXT("Joint010"),-20.*E,5.*Wave*E);
        J.Turn(TEXT("Joint008"),-13.*E,9.*Wave*E);
        J.Turn(TEXT("Joint005"),0.,-20.*E);J.Turn(TEXT("Joint007"),0.,20.*E);
        J.Turn(TEXT("Joint023"),13.*E,24.*Feet*E);break;
    case 5:
        J.Turn(TEXT("Joint026"),19.*Feet*E,0.,7.*E);
        J.Turn(TEXT("Joint033"),-19.*Feet*E,0.,-7.*E);
        J.Turn(TEXT("Joint021"),9.*E*FMath::Cos(Tau*Phase),7.*E*Wave);
        J.Turn(TEXT("Joint018"),-5.*E*Feet);
        J.Turn(TEXT("Joint069"),0.,20.*E*Feet);break;
    case 6:{
        // A travelling wave along three neck sections; the chin finishes last.
        const double Size=(Big?1.15:1.)*E;
        J.Turn(TEXT("Horse_Neck"),10.*Size*Wave,17.*Size*Wave);
        J.Turn(TEXT("Horse_Neck_1"),8.*Size*FMath::Sin(Tau*A-.45),18.*Size*FMath::Sin(Tau*A-.45));
        J.Turn(TEXT("Horse_Neck_2"),8.*Size*FMath::Sin(Tau*A-.88),15.*Size*FMath::Sin(Tau*A-.88));
        J.Turn(TEXT("Horse_Head"),-8.*Size,8.*Size*FMath::Sin(Tau*A-1.18));break;
    }
    case 8:
        J.Turn(TEXT("Horse_Neck"),(-8.-5.*S(.42,.57,A))*E);
        J.Turn(TEXT("Horse_Neck_1"),-7.*E);
        J.Turn(TEXT("Horse_Head"),5.*E);
        J.Turn(TEXT("Horse_ear_L"),-16.*E);J.Turn(TEXT("Horse_ear_R"),-16.*E);
        J.Turn(TEXT("Horse_Tail_base"),16.*E,5.*E*Feet);break;
    case 9:{
        const double Mimic=(1.-S(.40,.57,A))*E;
        J.Turn(TEXT("Horse_Arm_L"),-22.*Mimic+9.*Quick*E);
        J.Turn(TEXT("Horse_Arm_R"),-22.*Mimic-9.*Quick*E);
        J.Turn(TEXT("Horse_Forearm_L"),36.*Mimic);J.Turn(TEXT("Horse_Forearm_R"),36.*Mimic);
        J.Turn(TEXT("Horse_Neck"),8.*E,16.*Wave*E);
        J.Turn(TEXT("Horse_Tail_base"),15.*E,8.*Wave*E);break;
    }
    case 12:
        J.Turn(TEXT("Horse_Head"),(-7.+4.*Quick)*E);
        J.Turn(TEXT("Horse_ear_L"),-10.*E);J.Turn(TEXT("Horse_ear_R"),-10.*E);break;
    case 13:{
        const double Fold=S(.16,.44,A)*(1.-S(.71,.94,A));
        J.FoldLeg(TEXT("Horse_Arm_L"),TEXT("Horse_Forearm_L"),TEXT("Horse_Hand_L"),true,Fold);
        J.FoldLeg(TEXT("Horse_Arm_R"),TEXT("Horse_Forearm_R"),TEXT("Horse_Hand_R"),true,Fold);
        J.FoldLeg(TEXT("Horse_Femur_L"),TEXT("Horse_Shin_L"),TEXT("Horse_Foot_L"),false,Fold);
        J.FoldLeg(TEXT("Horse_Femur_R"),TEXT("Horse_Shin_R"),TEXT("Horse_Foot_R"),false,Fold);
        J.Turn(TEXT("Horse_Neck"),-9.*Fold);J.Turn(TEXT("Horse_Tail_base"),17.*Fold);break;
    }
    case 14:
        J.Turn(TEXT("Horse_Neck_1"),3.*E,9.*E*Wave);
        J.Turn(TEXT("Horse_Head"),-3.*E,5.*E*Wave);
        J.Turn(TEXT("Horse_ear_R"),0.,-12.*E);break;
    }
    if(J.Touched){
        if(Type!=4 && Type!=5 && Type!=10)FollowHair(Base,Out);
        Out->MarkRefreshTransformDirty();Out->RefreshBoneTransforms(nullptr);
    }
    return AlreadyLayered||J.Touched;
}

void FDerbyHorseMove::Plant(int32 Type,double Phase,double A,int32 Kind,bool Running,
                            USkinnedMeshComponent* Horse,USceneComponent* BodyComponent)
{
    if(!Horse || !BodyComponent || Kind==1 || Kind==4 || (Type!=0 && Type!=9) || A<=.01 || A>=.99)return;
    if(Type==9 && A>.43 && Running)return; // The pony really leaves the turf.
    static const FName Left=TEXT("Horse_Hoof_back_L"),Right=TEXT("Horse_Hoof_back_R");
    if(!Horse->DoesSocketExist(Left)||!Horse->DoesSocketExist(Right))return;
    const double Ground=BodyComponent->GetOwner()->GetActorLocation().Z;
    const double Low=FMath::Min(Horse->GetSocketLocation(Left).Z,Horse->GetSocketLocation(Right).Z);
    // Keep short periods of suspension from the original gallop. At full rear the
    // alternating hind limbs support the body and the forehooves stay airborne.
    const double Contact=Running?.65+.35*FMath::Square(FMath::Cos(Tau*Phase)):1.;
    const double Dz=FMath::Clamp(Ground+4.-Low,-35.,35.)*Envelope(A)*Contact;
    BodyComponent->AddWorldOffset(FVector(0.,0.,Dz));
}
bool FDerbyHorseMove::MayLand(int32 Type,int32 Foot,double A,int32 Kind,double Height)
{
    if(Type==12)return false;
    if(Type==13 && Kind!=1 && A>.34 && A<.84)return false;
    if(Kind==4)return true;
    if(A<0. || A>1.)return true;
    if((Kind==1 || Kind==7) && (Type==7 || Type==11))return Height<=11.;
    if(Kind!=1 && Type==0 && Envelope(A)>.32)return Foot>=2 && Height<=28.;
    if(Kind!=1 && Type==9 && A>.45 && A<.81)return Height<=13.;
    return true;
}
