#include "DerbyEncore.h"
#include "DerbySaddleCloth.h"
#include "DerbyStuntTack.h"
#include "DerbyTwinAct.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace {
double Step(double A,double B,double T){return FMath::SmoothStep(A,B,T);}
double Pulse(double A,double B,double C,double D,double T){return Step(A,B,T)*(1.-Step(C,D,T));}
#include "RelaySeatSamples.inl"
FVector SaddleSample(int Clip,double Phase){
    const double Pos=FMath::Frac(Phase)*48.;
    const int J=FMath::FloorToInt(Pos),K=(J+1)%48;
    auto Read=[Clip](int I){const auto& P=PonySeats[Clip][I];return FVector(P[0],P[1],P[2]);};
    return FMath::Lerp(Read(J),Read(K),FMath::Frac(Pos));
}
}

UStaticMeshComponent* UDerbyEncore::AddPart(const TCHAR* Name,USceneComponent* Parent)
{
    const FString Path=FString::Printf(TEXT("/Game/Environment/Encore/%s.%s"),Name,Name);
    auto* Mesh=LoadObject<UStaticMesh>(nullptr,*Path);
    if(!Mesh)return nullptr;
    auto* Part=NewObject<UStaticMeshComponent>(GetOwner());
    GetOwner()->AddInstanceComponent(Part);
    Part->SetupAttachment(Parent);
    Part->SetStaticMesh(Mesh);
    Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetCanEverAffectNavigation(false);
    Part->RegisterComponent();
    Parts.Add(Part);
    return Part;
}

bool UDerbyEncore::Build(int32 TypeIndex,USkeletalMeshComponent* Mount)
{
    Type=TypeIndex;
    if(Type==12){
        const TCHAR* Items[]={TEXT("CoinBase"),TEXT("CoilColumn"),TEXT("CoilColumn"),TEXT("RockRail"),
            TEXT("WindKey"),TEXT("CoinChute"),TEXT("ArcadeCoin")};
        for(int I=0;I<UE_ARRAY_COUNT(Items);++I)
            if(!AddPart(Items[I],I<3?static_cast<USceneComponent*>(this):Mount))return false;
        Parts[3]->SetRelativeLocation(FVector(0,0,-10));
        Parts[5]->SetRelativeLocation(FVector(25,-24,101));
        return true;
    }
    if(Type==13){
        if(!AddPart(TEXT("CycleHull"),this))return false;
        for(int I=0;I<3;++I)if(!AddPart(TEXT("RoadWheel"),this))return false;
        for(int I=0;I<3;++I)if(!AddPart(TEXT("AxleFork"),this))return false;
        return true;
    }
    if(Type!=14)return false;
    Partner=NewObject<USkeletalMeshComponent>(GetOwner());
    GetOwner()->AddInstanceComponent(Partner);
    Partner->SetupAttachment(this);
    Partner->SetSkeletalMesh(Mount->GetSkeletalMeshAsset());
    Partner->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Partner->SetCanEverAffectNavigation(false);
    Partner->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    Partner->SetAnimationMode(EAnimationMode::AnimationSingleNode);
    Partner->PrimaryComponentTick.bStartWithTickEnabled=false;
    Partner->SetRelativeLocation(FVector(-70,40,0));
    Partner->RegisterComponent();
    UTexture* White=LoadObject<UTexture>(nullptr,TEXT("/Game/Characters/RigLab/Textures/horse_white.horse_white"));
    auto* Coat=Partner->CreateDynamicMaterialInstance(0);
    if(!White || !Coat)return false;
    Coat->SetTextureParameterValue(TEXT("CoatMap"),White);
    if(auto* Silks=Partner->CreateDynamicMaterialInstance(2))
        Silks->SetVectorParameterValue(TEXT("EntrantTint"),FLinearColor(.82,.32,.06));
    // The two ponies share one entry. Print the race bib on both real saddles
    // so the nearer pony does not occlude the team's only number plate.
    PartnerCloth=NewObject<UDerbySaddleCloth>(GetOwner());
    GetOwner()->AddInstanceComponent(PartnerCloth);
    PartnerCloth->SetupAttachment(this);
    PartnerCloth->RegisterComponent();
    if(!PartnerCloth->Fit(Type))return false;
    PartnerCloth->MountOnSkin(Partner);
    StuntTack.Add(DerbyStuntTack::Build(Mount,Mount,true));StuntTack.Add(DerbyStuntTack::Build(Partner,Mount,true));
    Mount->SetRelativeLocation(FVector(0,-40,0));
    if(!AddPart(TEXT("RelayPennon"),Mount)||!AddPart(TEXT("RelayPennon"),Partner))return false;
    return true;
}

void UDerbyEncore::SetTeamBib(int32 OneBased)
{
    if(PartnerCloth)PartnerCloth->AssignNumber(OneBased);
}

void UDerbyEncore::Rock(USkeletalMeshComponent* Mount,double Phase,double Distance,double Time,double A,bool Racing)
{
    const double Boost=Pulse(.39,.56,.77,.97,A);
    const double Beat=Racing?2.*PI*Distance/12.:.9*Time;
    const double Pitch=(Racing?5.3:1.6)*FMath::Sin(Beat)+4.3*Boost*FMath::Sin(2.*Beat);
    const FRotator Rotation(Pitch,0.,0.);
    Mount->SetRelativeLocationAndRotation(FVector(0,0,55.+(2.+3.8*Boost)*FMath::Cos(Beat)),Rotation);
    for(int I=0;I<2;++I){
        const double X=I?55.:-55.;
        const FVector Top=Mount->GetRelativeTransform().TransformPosition(FVector(X,0,-6.));
        const FVector Foot(X,0,19.);
        const FVector Axis=Top-Foot;
        Parts[I+1]->SetRelativeTransform(FTransform(FQuat::FindBetweenNormals(FVector::UpVector,Axis.GetSafeNormal()),Foot,
            FVector(1,1,Axis.Size()/27.)));
    }
    Parts[4]->SetRelativeLocationAndRotation(FVector(-51.,0,115.),FRotator(0.,Distance*14.+720.*Step(.36,.89,A),0.));
    Parts[6]->SetVisibility(A>=.14 && A<.47);
}

void UDerbyEncore::Shift(double Distance,double A)
{
    const double Gear=Pulse(.16,.44,.71,.94,A);
    Parts[0]->SetRelativeLocationAndRotation(FVector(-6.,0,3.-5.*Gear),FRotator(-2.2*Gear,0,0));
    const FTransform Frame=GetComponentTransform();
    const double Radius=Parts[1]->GetStaticMesh()->GetBounds().BoxExtent.Z;
    for(int I=0;I<3;++I){
        // Single wheel forward, two widely spaced wheels under the split tail.
        const double X=I==0?99.:-87.,Side=I==1?-1.:I==2?1.:0.;
        const FVector Socket(X-15.,Side*52.,75.);
        const FVector Stowed(X,Side*51.,71.);
        FVector Rolling=Frame.TransformPosition(FVector(X+8.,Side*61.,0.));
        Rolling.Z=GetOwner()->GetActorLocation().Z+Radius-.8;
        const FVector Wheel=FMath::Lerp(Stowed,Frame.InverseTransformPosition(Rolling),Gear);
        const FVector Fork=Wheel-Socket;
        const FQuat Upright=Frame.GetRotation().Inverse()*FRotator(0.,Frame.GetRotation().Rotator().Yaw,0.).Quaternion();
        const FQuat Hinge=FQuat::Slerp(FRotator(0.,0.,Side*31.).Quaternion(),Upright,Gear);
        const FQuat Spin(FVector::RightVector,FMath::Fmod(Distance*100./Radius,2.*PI));
        Parts[I+1]->SetRelativeLocationAndRotation(Wheel,Hinge*Spin);
        Parts[I+4]->SetRelativeTransform(FTransform(FQuat::FindBetweenNormals(-FVector::UpVector,Fork.GetSafeNormal()),
            Socket,FVector(1.,1.,Fork.Size()/46.)));
    }
}

void UDerbyEncore::PairForTransfer(double Phase,double A,int32 Kind,bool Racing)
{
    const bool Full=Kind==0 || Kind==3;
    const bool Halftime=Kind==2 || Kind==4;
    const double Beat=Racing?2.*PI*Phase:0.;
    const double DrawAlongside=(Racing && (Full||Halftime))?Pulse(0.,.23,.78,1.,A):0.;
    Partner->SetRelativeLocation(FVector(-70.+65.*DrawAlongside,40.-15.*DrawAlongside,0.));
    // Short finish cues allow one leg over the first saddle, then a return.
    // Each long crossing includes a mounted catch before the reverse steps.
    const double Out=FMath::Clamp((A-.09)/.36,0.,1.),Back=FMath::Clamp((A-.59)/.36,0.,1.);
    TransferPhase=(Full?1.:Halftime?.48:0.)*(Out-Back);
    for(int I=0;I<2;++I){
        const double Flap=Racing?FMath::Sin(Beat+I*2.):0.;
        Parts[I]->SetRelativeLocationAndRotation(FVector(-51.,I?19.:-19.,100.),FRotator(-3.+3.*Flap,4.*Flap,0.));
    }
}

void UDerbyEncore::Pose(USkeletalMeshComponent* Mount,double Phase,double Distance,double Time,double Alpha,int32 Kind,bool Racing)
{
    const double A=Kind==1?-1.:Alpha;
    if(Type==12)Rock(Mount,Phase,Distance,Time,A,Racing);
    if(Type==13)Shift(Distance,A);
    if(Type==14){
        PairForTransfer(Phase,A,Kind,Racing);
    }
}

void UDerbyEncore::PlaceSeats(USkeletalMeshComponent* Mount,double Idle,double Gallop,bool Racing,double PushOff)
{
    for(int I=0;I<2;++I){
        FVector Point;
        if(I==0)Point=FMath::Lerp(SaddleSample(0,Idle),SaddleSample(1,Gallop),Racing?PushOff:0.);
        else {
            const bool InStride=Racing && PushOff>.24;
            Point=SaddleSample(InStride?1:0,(InStride?Gallop:Idle)+.28);
        }
        const FQuat Tilt=FRotationMatrix::MakeFromXY(FVector(1.,0.,Point.Z),FVector::RightVector).ToQuat();
        StuntTack[I]->SetRelativeTransform(FTransform(Tilt,FVector(Point.X,0.,Point.Y)));
    }
}

bool UDerbyEncore::FitRider(USkeletalMeshComponent* Rider,UPoseableMeshComponent* Overlay,bool AlreadyPosed,double A,int32 Kind)
{
    if(Type!=14 && (A<=0. || A>=1. || Kind==1))return AlreadyPosed;
    if(Type==12 && Parts[6]->IsVisible()){
        USkinnedMeshComponent* Skin=AlreadyPosed?static_cast<USkinnedMeshComponent*>(Overlay):Rider;
        const FTransform Space=Parts[6]->GetAttachParent()->GetComponentTransform();
        const FVector Goal=Parts[5]->GetRelativeLocation()+FVector(0,0,12.);
        const FVector Left=Space.InverseTransformPosition(Skin->GetSocketLocation(TEXT("hand_L")));
        const FVector Right=Space.InverseTransformPosition(Skin->GetSocketLocation(TEXT("hand_R")));
        const FVector Hand=FVector::DistSquared(Left,Goal)<FVector::DistSquared(Right,Goal)?Left:Right;
        const double Drop=Step(.22,.47,A);
        Parts[6]->SetRelativeLocationAndRotation(FMath::Lerp(Hand,Goal,Drop)+FVector(0,0,22.*FMath::Sin(PI*Drop)),
            FRotator(180.*Drop,0,0));
    }
    if(Type!=14)return AlreadyPosed;
    if(!bSeparateTack){
        DerbyStuntTack::HideRiderTack(Rider);DerbyStuntTack::HideRiderTack(Overlay);
        bSeparateTack=true;
    }
    // The handover owns the whole rider pose. A generic gag/encore overlay
    // can otherwise change the spine a second time underneath the grips.
    const bool Handover=A>0. && A<1. && (Kind==0 || Kind==3);
    if(!AlreadyPosed || Handover)Overlay->BoneSpaceTransforms=Rider->GetBoneSpaceTransforms();
    const bool Returning=(Kind==0 || Kind==3) && A>=.59;
    const FTransform From=StuntTack[Returning?1:0]->GetComponentTransform(),To=StuntTack[Returning?0:1]->GetComponentTransform();
    const double T=Returning?1.-TransferPhase:TransferPhase;
    const double Direction=Returning?-1.:1.;
    const int Early=Returning?1:0,Late=1-Early;
    const double Weight=.49*Step(.055,.48,T)+.51*Step(.50,.945,T);
    FTransform Seat;Seat.Blend(From,To,Weight);
    const double Stand=Pulse(.015,.23,.80,.985,T);
    const FVector Hip=Seat.TransformPosition(FVector(-3.-3.*Stand,0.,9.2+12.*Stand));
    const double Steps[]={FMath::Clamp((T-.045)/.46,0.,1.),FMath::Clamp((T-.502)/.465,0.,1.)};
    FVector Feet[2],Hands[2];double Lift[2];
    for(int I=0;I<2;++I){
        const double S=Steps[I==Early?0:1],Side=I?1.:-1.;
        const FVector Iron=DerbyStuntTack::Ankle(true,Side);
        Lift[I]=Pulse(0.,.27,.73,1.,S);
        const double Across=Step(.18,.82,S);
        Feet[I]=FMath::Lerp(From.TransformPosition(Iron),To.TransformPosition(Iron),Across)
            +Seat.TransformVectorNoScale(FVector(-17.*Lift[I],0.,46.*Lift[I]));
    }
    const FVector Outer=From.TransformPosition(DerbyStuntTack::Palm(true,-Direction));
    const FVector Near=From.TransformPosition(DerbyStuntTack::Palm(true,Direction));
    const FVector Catch=To.TransformPosition(DerbyStuntTack::Palm(true,-Direction));
    const FVector Far=To.TransformPosition(DerbyStuntTack::Palm(true,Direction));
    // Place the leading glove on the receiving loop before the other hand
    // lets go. At no time are both hands or both boots travelling together.
    Hands[Early]=FMath::Lerp(FMath::Lerp(Outer,Near,Step(.015,.21,T)),Catch,Step(.55,.75,T));
    Hands[Late]=FMath::Lerp(FMath::Lerp(Near,Catch,Step(.255,.49,T)),Far,Step(.77,.97,T));
    auto Arc=[](double X,double Begin,double End){return FMath::Sin(PI*Step(Begin,End,X));};
    Hands[Early]+=Seat.GetUnitAxis(EAxis::Z)*4.0*(Arc(T,.015,.21)+Arc(T,.55,.75));
    Hands[Late]+=Seat.GetUnitAxis(EAxis::Z)*4.0*(Arc(T,.255,.49)+Arc(T,.77,.97));
    DerbyTwinAct::Transfer(Rider,Overlay,Hip,Feet,Hands,Lift,Direction*Stand,Kind==5 || Kind==6);
#if UE_BUILD_DEVELOPMENT
    static const bool Measure=FParse::Param(FCommandLine::Get(),TEXT("FestivalActs"));
    if(Measure && T>.001 && Kind==0){
        const double Left=FVector::Dist(Feet[0],Overlay->GetSocketLocation(TEXT("foot_L")));
        const double Right=FVector::Dist(Feet[1],Overlay->GetSocketLocation(TEXT("foot_R")));
        const double PalmL=FVector::Dist(Hands[0],Overlay->GetSocketLocation(TEXT("hand_L")));
        const double PalmR=FVector::Dist(Hands[1],Overlay->GetSocketLocation(TEXT("hand_R")));
        UE_LOG(LogTemp,Display,TEXT("Relay support phase=%.4f t=%.4f hip=%.3f boots=%.3f/%.3f wrists=%.3f/%.3f lift=%.3f/%.3f cm"),
            A,T,FVector::Dist(Hip,Overlay->GetSocketLocation(TEXT("hip"))),Left,Right,PalmL,PalmR,Lift[0],Lift[1]);
    }
#endif
    return true;
}
