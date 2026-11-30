#include "DerbyRunner.h"
#include "DerbyAudio.h"
#include "DerbyFestivalRig.h"
#include "DerbyEncore.h"
#include "Core/EventFieldSize.h"
#include "DerbyHorseMove.h"
#include "DerbyTwinAct.h"
#include "DerbyNeckClimb.h"
#include "DerbyMountFit.h"
#include "Misc/CommandLine.h"
#include "DerbyTwinTack.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

static FVector V3(const TSharedPtr<FJsonObject>& Row,const TCHAR* Key) {
    const TArray<TSharedPtr<FJsonValue>>* A;
    if (!Row->TryGetArrayField(Key,A) || A->Num()!=3) return FVector::ZeroVector;
    return FVector((*A)[0]->AsNumber(),(*A)[1]->AsNumber(),(*A)[2]->AsNumber());
}
bool FDerbyRig::Load(TArray<FDerbyRig>& Out,FString& Status)
{
    FString Text;
    TSharedPtr<FJsonObject> Doc;
    if (!FFileHelper::LoadFileToString(Text,*(FPaths::ProjectContentDir()/TEXT("Data/rigs.json"))) ||
        !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Doc) || !Doc.IsValid()) {
        Status=TEXT("캐릭터 바인딩 파일을 읽을 수 없습니다.");return false;
    }
    const TArray<TSharedPtr<FJsonValue>>* Rows;
    if(!Doc->TryGetArrayField(TEXT("entrants"),Rows)||Rows->Num()!=derby::event::MaxEntrants) return false;
    Out.Reset(); Doc->TryGetStringField(TEXT("label"),Status);
    for(const auto& Value:*Rows) {
        const auto O=Value->AsObject();
        if(!O.IsValid()) return false;
        FDerbyRig R;
        O->TryGetStringField(TEXT("species"),R.Species);
        double RiderScale=1.;
        if(O->TryGetNumberField(TEXT("riderScale"),RiderScale)){
            R.RiderScale=RiderScale;R.SpeciesSeat=V3(O,TEXT("speciesSeatCm"));R.SpeciesNose=V3(O,TEXT("speciesNoseCm"));
        }
        O->TryGetStringField(TEXT("horse"),R.Horse);O->TryGetStringField(TEXT("rider"),R.Rider);
        O->TryGetStringField(TEXT("gallop"),R.Gallop);O->TryGetStringField(TEXT("ride"),R.Ride);
        O->TryGetStringField(TEXT("idle"),R.Idle);O->TryGetStringField(TEXT("rest"),R.Rest);
        O->TryGetStringField(TEXT("headBone"),R.Head);O->TryGetStringField(TEXT("eyeSocket"),R.Eye);
        O->TryGetStringField(TEXT("seatSocket"),R.Seat);O->TryGetStringField(TEXT("noseSocket"),R.Nose);
        O->TryGetStringField(TEXT("gagHorse"),R.GagHorse);O->TryGetStringField(TEXT("gagRider"),R.GagRider);
        O->TryGetNumberField(TEXT("cuePhase"),R.CuePhase);
        R.CuePhase=FMath::Clamp(R.CuePhase,0.,1.);
        O->TryGetNumberField(TEXT("strideMeters"),R.Stride); O->TryGetNumberField(TEXT("noseOffsetCm"),R.NoseCm);
        O->TryGetBoolField(TEXT("riderAtOrigin"),R.RiderAtOrigin);
        R.RiderOffset=V3(O,TEXT("riderOffsetCm")); R.MeshOffset=V3(O,TEXT("meshOffsetCm"));
        O->TryGetStringField(TEXT("coatMap"),R.CoatMap);O->TryGetStringField(TEXT("entrantColor"),R.EntrantColor);
        auto ReadSlots=[&](const TCHAR* K,TArray<int>& Slots){
            const TArray<TSharedPtr<FJsonValue>>* Values;
            if(O->TryGetArrayField(K,Values))for(const auto& Slot:*Values)Slots.Add((int)Slot->AsNumber());
        };
        ReadSlots(TEXT("coatSlots"),R.CoatSlots);ReadSlots(TEXT("silkSlots"),R.SilkSlots);ReadSlots(TEXT("clothSlots"),R.ClothSlots);
        const auto Rot=V3(O,TEXT("meshPitchYawRoll")); R.MeshRotation=FRotator(Rot.X,Rot.Y,Rot.Z);
        const TArray<TSharedPtr<FJsonValue>>* H;
        if(O->TryGetArrayField(TEXT("hoofBones"),H)) for(const auto& V:*H)R.Hooves.Add(FName(*V->AsString()));
        if(O->TryGetArrayField(TEXT("contacts"),H)) for(const auto& V:*H)R.Contacts.Add(V->AsNumber());
        const TSharedPtr<FJsonObject>* Fit=nullptr;
        if(O->TryGetObjectField(TEXT("saddleFit"),Fit) && Fit && Fit->IsValid()){
            (*Fit)->TryGetNumberField(TEXT("bibWidthCm"),R.BibWidth);
            if((*Fit)->TryGetArrayField(TEXT("idle"),H))for(const auto& V:*H)R.IdleSaddle.Add(V->AsNumber());
            if((*Fit)->TryGetArrayField(TEXT("run"),H))for(const auto& V:*H)R.RunSaddle.Add(V->AsNumber());
        }
        Out.Add(R);
    }
    return true;
}
ADerbyRunner::ADerbyRunner()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("NoseStation")));
    FestivalRig=CreateDefaultSubobject<UDerbyFestivalRig>(TEXT("FestivalPerformance"));
    FestivalRig->SetupAttachment(RootComponent);
    HorseMesh=CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Horse"));
    RiderMesh=CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Jockey"));
    HorseMesh->SetupAttachment(FestivalRig);RiderMesh->SetupAttachment(HorseMesh);
    TwinMesh=CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("RearJockey"));TwinMesh->SetupAttachment(HorseMesh);
    TwinMesh->SetVisibility(false);
    TwinGestureMesh=CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("RearJockeyGesture"));
    TwinGestureMesh->SetupAttachment(TwinMesh);TwinGestureMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    TwinGestureMesh->SetVisibility(false);
    GestureMesh=CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("JockeyGesture"));
    GestureMesh->SetupAttachment(RiderMesh);
    GestureMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    GestureMesh->SetVisibility(false);
    HorseGestureMesh=CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("HorseGesture"));
    HorseGestureMesh->SetupAttachment(HorseMesh);
    HorseGestureMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    HorseGestureMesh->SetVisibility(false);
    Kickup=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("HoofKickup"));Kickup->SetupAttachment(RootComponent);
    Kickup->SetCollisionEnabled(ECollisionEnabled::NoCollision);Kickup->SetCastShadow(false);
    for(USkeletalMeshComponent* M:{HorseMesh.Get(),RiderMesh.Get(),TwinMesh.Get()}) {
        M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        M->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
        M->SetAnimationMode(EAnimationMode::AnimationSingleNode);
        M->PrimaryComponentTick.bStartWithTickEnabled=false;
    }
}
template<class T> static T* Asset(const FString& Path) {return Path.IsEmpty()?nullptr:LoadObject<T>(nullptr,*Path);}
static void SampleClip(USkeletalMeshComponent* Mesh,UAnimSequence* Clip,double Fraction);

// Mirror the half-angle corrective bones from the authored gait after an IK
// or comedy pose changes the adjacent joint. Both bones have the same parent.
static void UpdateSkinFolds(UPoseableMeshComponent* Skin)
{
    const FReferenceSkeleton& Bones=Skin->GetSkinnedAsset()->GetRefSkeleton();
    auto& Pose=Skin->BoneSpaceTransforms;
    if(Pose.Num()!=Bones.GetNum())return;
    const auto& Rest=Bones.GetRefBonePose();
    bool Changed=false;
    static const TPair<FName,FName> Joints[]={
        {TEXT("Flex_forearm_L"),TEXT("forearm_L")},{TEXT("Flex_forearm_R"),TEXT("forearm_R")},
        {TEXT("Flex_leg_L"),TEXT("leg_L")},{TEXT("Flex_leg_R"),TEXT("leg_R")},
        {TEXT("Flex_arm_L"),TEXT("arm_L")},{TEXT("Flex_arm_R"),TEXT("arm_R")},
        {TEXT("Flex_Horse_Hand_L"),TEXT("Horse_Hand_L")},{TEXT("Flex_Horse_Hand_R"),TEXT("Horse_Hand_R")},
        {TEXT("Flex_Horse_Foot_L"),TEXT("Horse_Foot_L")},{TEXT("Flex_Horse_Foot_R"),TEXT("Horse_Foot_R")},
        {TEXT("Flex_Horse_Forearm_L"),TEXT("Horse_Forearm_L")},{TEXT("Flex_Horse_Forearm_R"),TEXT("Horse_Forearm_R")},
        {TEXT("Flex_Horse_Shin_L"),TEXT("Horse_Shin_L")},{TEXT("Flex_Horse_Shin_R"),TEXT("Horse_Shin_R")}};
    for(const auto& Joint:Joints){
        const int32 Helper=Bones.FindBoneIndex(Joint.Key);
        if(Helper==INDEX_NONE)continue;
        const int32 Source=Bones.FindBoneIndex(Joint.Value);
        if(Source==INDEX_NONE)continue;
        const FQuat Delta=Pose[Source].GetRotation()*Rest[Source].GetRotation().Inverse();
        Pose[Helper].SetRotation((FQuat::Slerp(FQuat::Identity,Delta,.5)*Rest[Helper].GetRotation()).GetNormalized());
        Changed=true;
    }
    if(Changed){Skin->MarkRefreshTransformDirty();Skin->RefreshBoneTransforms(nullptr);}
}

// The animation artists perform each event over a repeating gallop. Strip that
// reference gait so the event can be overlaid on any live stride or replay.
static void PrepareGesture(USkeletalMeshComponent* Base,UPoseableMeshComponent* Output,
                           UAnimSequence* Stride,UAnimSequence* Action,TArray<TArray<FTransform>>& Frames)
{
    Frames.Reset();
    if(!Action) return;
    Output->SetSkinnedAssetAndUpdate(Base->GetSkinnedAsset());
    for(int32 Slot=0;Slot<Base->GetNumMaterials();++Slot) Output->SetMaterial(Slot,Base->GetMaterial(Slot));
    const double Cycles=Action->GetPlayLength()/Stride->GetPlayLength();
    const int32 Steps=FMath::Max(1,FMath::RoundToInt(Action->GetPlayLength()*24.f));
    Frames.Reserve(Steps+1);
    for(int32 Key=0;Key<=Steps;++Key){
        const double Alpha=static_cast<double>(Key)/Steps;
        SampleClip(Base,Stride,FMath::Frac(Alpha*Cycles));
        const auto Reference=Base->GetBoneSpaceTransforms();
        SampleClip(Base,Action,Alpha);
        auto Correction=Base->GetBoneSpaceTransforms();
        for(int32 Bone=0;Bone<Correction.Num();++Bone){
            FTransform& Delta=Correction[Bone];
            Delta.SetRotation((Delta.GetRotation()*Reference[Bone].GetRotation().Inverse()).GetNormalized());
            Delta.SetTranslation(Delta.GetTranslation()-Reference[Bone].GetTranslation());
            Delta.SetScale3D(FVector::OneVector);
        }
        Frames.Add(MoveTemp(Correction));
    }
}

static bool ApplyGesture(USkeletalMeshComponent* Base,UPoseableMeshComponent* Output,
                         const TArray<TArray<FTransform>>& Frames,double Alpha)
{
    if(Alpha<0. || Frames.Num()<2) return false;
    const double Sample=FMath::Clamp(Alpha,0.,1.)*(Frames.Num()-1);
    const int32 Key=FMath::FloorToInt(Sample);
    const auto& Left=Frames[Key];
    const auto& Right=Frames[FMath::Min(Key+1,Frames.Num()-1)];
    Output->BoneSpaceTransforms=Base->GetBoneSpaceTransforms();
    if(Output->BoneSpaceTransforms.Num()!=Left.Num() || Right.Num()!=Left.Num()) return false;
    const double Weight=FMath::SmoothStep(0.,.1,Alpha)*FMath::SmoothStep(0.,.1,1.-Alpha);
    for(int32 Bone=0;Bone<Left.Num();++Bone){
        auto& Local=Output->BoneSpaceTransforms[Bone];
        const auto Q=FQuat::Slerp(Left[Bone].GetRotation(),Right[Bone].GetRotation(),Sample-Key);
        Local.SetRotation((FQuat::Slerp(FQuat::Identity,Q,Weight)*Local.GetRotation()).GetNormalized());
        Local.AddToTranslation(FMath::Lerp(Left[Bone].GetTranslation(),Right[Bone].GetTranslation(),Sample-Key)*Weight);
    }
    Output->MarkRefreshTransformDirty();
    Output->RefreshBoneTransforms(nullptr);
    return true;
}
bool ADerbyRunner::Bind(const FDerbyRig& In,int Id)
{
    if(!DerbyMountFit::Available())return false;
    Rig=In;Number=Id;
    auto* H=Asset<USkeletalMesh>(Rig.Horse);auto* R=Asset<USkeletalMesh>(Rig.Rider);
    GallopClip=Asset<UAnimSequence>(Rig.Gallop);RideClip=Asset<UAnimSequence>(Rig.Ride);
    if(!H || !R || !GallopClip || !RideClip || GallopClip->GetSkeleton()!=H->GetSkeleton() || RideClip->GetSkeleton()!=R->GetSkeleton()) return false;
    HorseMesh->SetSkeletalMesh(H);RiderMesh->SetSkeletalMesh(R);
    UTexture* Skin=Asset<UTexture>(Rig.CoatMap);
    const FLinearColor Dye=FLinearColor::FromSRGBColor(FColor::FromHex(Rig.EntrantColor))*4.f;
    for(int Slot:Rig.CoatSlots)if(auto* M=HorseMesh->CreateDynamicMaterialInstance(Slot))M->SetTextureParameterValue(TEXT("CoatMap"),Skin);
    for(int Slot:Rig.ClothSlots)if(auto* M=HorseMesh->CreateDynamicMaterialInstance(Slot))M->SetVectorParameterValue(TEXT("EntrantTint"),Dye);
    for(int Slot:Rig.SilkSlots)if(auto* M=RiderMesh->CreateDynamicMaterialInstance(Slot))M->SetVectorParameterValue(TEXT("EntrantTint"),Dye);
    if(Id==3){
        TwinMesh->SetSkeletalMesh(R);TwinMesh->SetRelativeScale3D(FVector(.92));
        TwinMesh->SetVisibility(true);
        for(int Slot:Rig.SilkSlots)if(auto* M=TwinMesh->CreateDynamicMaterialInstance(Slot))
            M->SetVectorParameterValue(TEXT("EntrantTint"),FLinearColor::FromSRGBColor(FColor(244,179,47))*3.2f);
        FDerbyHorseMove::PrepareOverlay(TwinMesh,TwinGestureMesh);
    }
    HorseMesh->SetRelativeRotation(Rig.MeshRotation);
    HorseMesh->SetRelativeLocation(Rig.MeshOffset);
    if(!FestivalRig->Build(Id,Rig.NoseCm))return false;
    if(Id>=12){
        Encore=NewObject<UDerbyEncore>(this);
        AddInstanceComponent(Encore);
        Encore->SetupAttachment(FestivalRig);
        Encore->RegisterComponent();
        if(!Encore->Build(Id,HorseMesh))return false;
    }
    if(!Rig.RiderAtOrigin && !HorseMesh->DoesSocketExist(FName(*Rig.Seat))) return false;
    RiderMesh->AttachToComponent(HorseMesh,FAttachmentTransformRules::SnapToTargetNotIncludingScale,Rig.RiderAtOrigin?NAME_None:FName(*Rig.Seat));
    RiderMesh->SetRelativeLocation(Rig.RiderOffset);
    RiderMesh->SetRelativeScale3D(FVector(Rig.RiderScale));
    IdleClip=Asset<UAnimSequence>(Rig.Idle);RestClip=Asset<UAnimSequence>(Rig.Rest);
    GagHorseClip=Asset<UAnimSequence>(Rig.GagHorse);GagRiderClip=Asset<UAnimSequence>(Rig.GagRider);
    if(GagHorseClip && GagHorseClip->GetSkeleton()!=H->GetSkeleton()) GagHorseClip=nullptr;
    if(GagRiderClip && GagRiderClip->GetSkeleton()!=R->GetSkeleton()) GagRiderClip=nullptr;
    if(GallopClip->GetPlayLength()<=0 || RideClip->GetPlayLength()<=0) return false;
    PrepareGesture(RiderMesh,GestureMesh,RideClip,GagRiderClip,GestureCorrections);
    if(GestureMesh->GetSkinnedAsset()!=RiderMesh->GetSkinnedAsset())FDerbyHorseMove::PrepareOverlay(RiderMesh,GestureMesh);
    if(Id==3){
        TwinTack=NewObject<UDerbyTwinTack>(this);AddInstanceComponent(TwinTack);
        TwinTack->SetupAttachment(HorseMesh);TwinTack->RegisterComponent();
        if(!TwinTack->Fit(RiderMesh,GestureMesh,TwinMesh,TwinGestureMesh))return false;
    }
    FestivalRig->PrepareLooseTack(RiderMesh);
    PrepareGesture(HorseMesh,HorseGestureMesh,GallopClip,GagHorseClip,HorseCorrections);
    FDerbyHorseMove::PrepareOverlay(HorseMesh,HorseGestureMesh);
    // The festival routines use equipment built for the active species.
    LastHoof.Init(100.0,Rig.Hooves.Num());
    Kickup->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Environment/EventField/MeadowTurf.MeadowTurf")));
    for(int I=0;I<12;++I)Kickup->AddInstance(FTransform(FQuat::Identity,FVector::ZeroVector,FVector::ZeroVector));
    return true;
}
void ADerbyRunner::SetBib(int32 OneBased){
    FestivalRig->SetBib(OneBased);
    if(Encore)Encore->SetTeamBib(OneBased);
}
FVector ADerbyRunner::BibWorld(const FVector* Viewer) const{return FestivalRig->BibWorld(Viewer);}
static void SampleClip(USkeletalMeshComponent* Mesh,UAnimSequence* Clip,double Fraction)
{
    if(!Clip)return;
    UAnimSingleNodeInstance* Player=Mesh->GetSingleNodeInstance();
    if(!Player || Player->GetCurrentAsset()!=Clip) {
        Mesh->SetAnimation(Clip);
        Mesh->Stop();
    }
    Mesh->SetPosition(FMath::Clamp(Fraction,0.,.999999)*Clip->GetPlayLength(),false);
    Mesh->TickAnimation(0.f,false);
    Mesh->RefreshBoneTransforms();
}
// Preserve the four planting legs on the gate mark. During the actual push-off,
// mix idle and the distance-driven gallop in local joint space for one stride.
static bool SampleLocomotion(USkeletalMeshComponent* Base,UPoseableMeshComponent* Visible,
                             UAnimSequence* Idle,UAnimSequence* Run,double IdlePhase,double RunPhase,
                             bool Racing,double PushOff){
    if(!Racing || !Idle || PushOff>=1.){
        SampleClip(Base,!Racing && Idle?Idle:Run,!Racing?IdlePhase:RunPhase);
        return false;
    }
    SampleClip(Base,Idle,IdlePhase);
    Visible->BoneSpaceTransforms=Base->GetBoneSpaceTransforms();
    SampleClip(Base,Run,RunPhase);
    auto& Mixed=Visible->BoneSpaceTransforms;
    const auto& Gallop=Base->GetBoneSpaceTransforms();
    if(Mixed.Num()!=Gallop.Num())return false;
    for(int I=0;I<Mixed.Num();++I)Mixed[I].BlendWith(Gallop[I],PushOff);
    Visible->MarkRefreshTransformDirty();Visible->RefreshBoneTransforms(nullptr);
    return true;
}
void ADerbyRunner::SetRivalContext(double Side,bool FinalLap){
    RivalSide=Side;bFinalLapExchange=FinalLap;
    FestivalRig->SetRivalContext(Side,FinalLap);
}
void ADerbyRunner::PoseAt(const derby::Pose& P,double Meters,double Time,double Gag,bool Running,bool Seek,UDerbyAudio* Audio)
{
    const double Deg=180./PI;
    SetActorLocationAndRotation(FVector(P.x*100.,P.y*100.,0),FRotator(0,P.yaw*Deg,-P.bank*Deg));
    const double Phase=FMath::Frac(Meters/FMath::Max(Rig.Stride,1.)+Number*.137);
    const bool Exchange=Running && (EventKind==5 || EventKind==6);
    const double RolePhase=Gag;
    if(Exchange)Gag=-1.;
    FestivalRig->PoseBody(Phase,Exchange && Number==7?RolePhase:Gag,EventKind,Time,Running);
    if(Encore)Encore->Pose(HorseMesh,Phase,Meters,Time,Gag,EventKind,Running);
    const double IdleTime=FMath::Frac((!Running && FMath::Abs(P.distance)<.001?0.:Time)*.26+Number*.19);
    const double PushOff=FMath::SmoothStep(0.,.82,Time);
    const bool Costume=Number==7||Number==11;
    const bool Special=Running && !Exchange && ((EventKind==0 && (Number==6 || Number==8)) || EventKind>=3 || (EventKind==2 && (Number==1||Number==3||Number==4||Number==6||Number==9||Number==10)));
    const bool StandOnSeat=Special && EventKind!=4 && (Number==1||Number==10);
    const double Rise=FMath::SmoothStep(.07,.42,Gag)*(1.-FMath::SmoothStep(.68,.96,Gag));
    const bool Animal=Number==4||Number==5||Number==10;
    const bool CustomHorse=Number==3||Number==6||Number==9||Number==12||Number==14;
    const bool StartPose=SampleLocomotion(HorseMesh,HorseGestureMesh,IdleClip,GallopClip,
        Number==12?.18:IdleTime,Phase,Running && Number!=12,PushOff);
    if(Encore && Encore->SecondPony()){
        const bool InStride=Running && PushOff>.24;
        SampleClip(Encore->SecondPony(),InStride?GallopClip.Get():IdleClip.Get(),
            FMath::Frac((InStride?Phase:IdleTime)+.28));
    }
    bool HorseGesturing=StartPose || (!Special && ApplyGesture(HorseMesh,HorseGestureMesh,HorseCorrections,Gag));
    HorseGesturing=FDerbyHorseMove::Layer(Number,Phase,Exchange?RolePhase:Gag,EventKind,Running,HorseMesh,HorseGestureMesh,HorseGesturing,RivalSide);
    USkinnedMeshComponent* Surface=HorseGesturing?static_cast<USkinnedMeshComponent*>(HorseGestureMesh.Get()):HorseMesh.Get();
    HorseMesh->SetVisibility(!Costume && !HorseGesturing);
    HorseGestureMesh->SetVisibility(!Costume && HorseGesturing);
    if(!Costume)FDerbyHorseMove::Plant(Number,Phase,Gag,EventKind,Running,Surface,FestivalRig);
    FVector Seat=Costume?FVector(0,0,155.):FVector(-13,0,143.);
    FVector Nose=Costume?FVector(135,0,146.):Surface->GetSocketTransform(TEXT("PhotoNose"),RTS_Component).GetLocation();
    if(Animal){
        Seat=Surface->DoesSocketExist(TEXT("EventSeat"))?Surface->GetSocketTransform(TEXT("EventSeat"),RTS_Component).GetLocation():Rig.SpeciesSeat;
        auto SaddleHeight=[](const auto& Track,double Fraction){
            if(Track.IsEmpty())return 0.;
            const double Key=Fraction*Track.Num();
            const int Index=FMath::FloorToInt(Key)%Track.Num();
            return double(FMath::Lerp(Track[Index],Track[(Index+1)%Track.Num()],FMath::Frac(Key)));
        };
        // Blended EventSeat bones need the matching blended skin offset. The
        // elephant's idle and gallop marker origins differ by nearly a metre.
        Seat.Z+=FMath::Lerp(SaddleHeight(Rig.IdleSaddle,IdleTime),SaddleHeight(Rig.RunSaddle,Phase),Running?PushOff:0.);
    }else if(CustomHorse){Seat=Rig.SpeciesSeat;}
    FDerbyNeckClimb NeckRun{};
    USkinnedMeshComponent* RearShown=nullptr;
    const double SaddleBlend=Running?PushOff:0.;
    if(TwinTack){
        auto Shift=[&](FName Joint)->FVector{
            if(!HorseGesturing || StartPose)return FVector::ZeroVector;
            return Surface->GetSocketTransform(Joint,RTS_Component).GetLocation()-
                HorseMesh->GetSocketTransform(Joint,RTS_Component).GetLocation();
        };
        TwinTack->Drape(IdleTime,Phase,SaddleBlend,Shift(TEXT("prop_saddle")),Shift(TEXT("Horse_Spine")));
    }
    auto SeatTwin=[&](USkeletalMeshComponent* Rider,USkinnedMeshComponent* Shown,bool Rear){
        // FBX centreline ray from the seat into the underside of the breeches
        // lies 12.8 cm below the idle hip and 8–10 cm below the galloping hip.
        const FVector Hip=Shown->GetSocketTransform(TEXT("hip"),RTS_Component).GetLocation();
        const double Clearance=FMath::Lerp(12.8,10.4,SaddleBlend)+
            SaddleBlend*FMath::Clamp((Hip.Z-159.)*.22,-1.5,1.5);
        Rider->SetRelativeLocation(TwinTack->Seat(Rear)+FVector(0,0,Clearance*Rig.RiderScale)-Hip*Rig.RiderScale);
    };
    FVector SeatedOrigin=FVector::ZeroVector;
    if(!Costume){
        FVector Performed=FVector::ZeroVector;
        if(!Animal && HorseGesturing){
            Performed=Surface->GetSocketTransform(TEXT("prop_saddle"),RTS_Component).GetLocation()-
                HorseMesh->GetSocketTransform(TEXT("prop_saddle"),RTS_Component).GetLocation();
            Seat+=Performed;
        }
        RiderMesh->SetRelativeLocation((Animal||CustomHorse)?Seat-FVector(-12.,0.,149.)*Rig.RiderScale:Performed);
        SeatedOrigin=RiderMesh->GetRelativeLocation();
        if(Number==6 && Special && Gag>=0.)NeckRun=SampleNeckClimb(Surface,Gag,EventKind);
        if(StandOnSeat)RiderMesh->AddRelativeLocation(FVector(0.,0.,53.*Rig.RiderScale*Rise));
        if(Number==3){
            const bool Starting=SampleLocomotion(TwinMesh,TwinGestureMesh,RestClip,RideClip,FMath::Frac(IdleTime+.27),
                FMath::Frac(Phase+.045),Running,PushOff);
            const bool Performing=Starting || (Exchange?DerbyTwinAct::Exchange(TwinMesh,TwinGestureMesh,EventKind,RolePhase,RivalSide,bFinalLapExchange,true):
                Special?DerbyTwinAct::Spotlight(TwinMesh,TwinGestureMesh,Number,EventKind,Gag,true):
                Running && EventKind!=1 && DerbyTwinAct::Pose(TwinMesh,TwinGestureMesh,Gag,true));
            TwinMesh->SetVisibility(!Performing);TwinGestureMesh->SetVisibility(Performing);
            RearShown=Performing?static_cast<USkinnedMeshComponent*>(TwinGestureMesh.Get()):TwinMesh.Get();
            SeatTwin(TwinMesh,RearShown,true);
        }
    }
    const double RiderBeat=Number==12?FMath::Frac(Meters/12.):Phase;
    const bool StartingRider=SampleLocomotion(RiderMesh,GestureMesh,RestClip,RideClip,IdleTime,RiderBeat,Running,PushOff);
    const bool TwinAct=Number==3 && Running && EventKind!=1;
    bGestureVisible=StartingRider || (Exchange && !Costume?DerbyTwinAct::Exchange(RiderMesh,GestureMesh,EventKind,RolePhase,RivalSide,bFinalLapExchange):
        Special?DerbyTwinAct::Spotlight(RiderMesh,GestureMesh,Number,EventKind,Gag):
        TwinAct?DerbyTwinAct::Pose(RiderMesh,GestureMesh,Gag,false):ApplyGesture(RiderMesh,GestureMesh,GestureCorrections,Gag));
    if(Encore){
        if(Encore->SecondPony())Encore->PlaceSeats(HorseMesh,IdleTime,Phase,Running,PushOff);
        bGestureVisible=Encore->FitRider(RiderMesh,GestureMesh,bGestureVisible,Gag,EventKind);
    }
    if(TwinTack && RearShown){
        USkinnedMeshComponent* Front=bGestureVisible?static_cast<USkinnedMeshComponent*>(GestureMesh.Get()):RiderMesh.Get();
        SeatTwin(RiderMesh,Front,false);
        Seat=TwinTack->Seat(false);SeatedOrigin=RiderMesh->GetRelativeLocation();
        const bool Dancing=EventKind==0 && Running && Gag>.005 && Gag<.995 && bGestureVisible;
        if(Dancing){
            for(int Index=0;Index<2;++Index){
                const bool Rear=Index!=0;
                const FVector Feet[2]={TwinTack->DanceFoot(Rear,0),TwinTack->DanceFoot(Rear,1)};
                DerbyTwinAct::Dance(Rear?TwinMesh.Get():RiderMesh.Get(),Rear?TwinGestureMesh.Get():GestureMesh.Get(),
                    TwinTack->SeatFrame(Rear),Feet,Gag,Rear);
            }
        }
        const double Release=Exchange?FMath::SmoothStep(.11,.29,RolePhase)*(1.-FMath::SmoothStep(.75,.93,RolePhase)):
            (Special || Dancing) && Gag>=0.?FMath::SmoothStep(.015,.13,Gag)*(1.-FMath::SmoothStep(.86,.99,Gag)):0.;
        TwinTack->Reins(Surface,Front,RearShown,Release,Release,Exchange?RivalSide:0.);
    }
    if(NeckRun.Weight>.001 && bGestureVisible){
        // Seat the actual trouser contact patch on the moving coat. Keeping
        // the hips astride the crest prevents a free-flight gap at the top.
        const FVector Hip=GestureMesh->GetSocketTransform(TEXT("hip"),RTS_Component).GetLocation();
        const FVector OnNeck=NeckRun.Seat+(FVector(0,0,9.5)-Hip)*Rig.RiderScale;
        RiderMesh->SetRelativeLocation(FMath::Lerp(SeatedOrigin,OnNeck,NeckRun.Weight));
        const auto& Mount=Surface->GetComponentTransform();
        DerbyTwinAct::SaddleStand(RiderMesh,GestureMesh,Mount.TransformPosition(NeckRun.LeftBoot),
            Mount.TransformPosition(NeckRun.RightBoot),NeckRun.Weight);
        DerbyTwinAct::GripNeck(RiderMesh,GestureMesh,NeckRun,Mount);
#if UE_BUILD_DEVELOPMENT
        static const bool Measure=FParse::Param(FCommandLine::Get(),TEXT("FestivalActs"));
        if(Measure && NeckRun.Weight>.995){
            const auto HandA=GestureMesh->GetSocketLocation(TEXT("hand_L"));
            const auto HandB=GestureMesh->GetSocketLocation(TEXT("hand_R"));
            const FVector GoalA=Mount.TransformPosition(NeckRun.LeftPalm),GoalB=Mount.TransformPosition(NeckRun.RightPalm);
            const double HandGap=FMath::Min(FMath::Max(FVector::Dist(HandA,GoalA),FVector::Dist(HandB,GoalB)),
                                           FMath::Max(FVector::Dist(HandA,GoalB),FVector::Dist(HandB,GoalA)));
            const FVector HipWorld=GestureMesh->GetSocketLocation(TEXT("hip"));
            const FVector RestGoal=Mount.TransformPosition(NeckRun.Seat+FVector(0,0,9.5*Rig.RiderScale));
            const double HeadClearance=FVector::DotProduct(GestureMesh->GetSocketLocation(TEXT("head"))-
                Mount.TransformPosition(NeckRun.FaceCrest),Mount.TransformVectorNoScale(NeckRun.Outward));
            UE_LOG(LogTemp,Display,TEXT("Tower contact t=%.4f phase=%.4f hip=%.3f wrist=%.3f head=%.3f cm event=%d"),Time,Gag,FVector::Dist(HipWorld,RestGoal),HandGap,HeadClearance,EventKind);
        }
#endif
    }
    if(StandOnSeat && Rise>.001 && bGestureVisible){
        const FTransform Mount=HorseMesh->GetComponentTransform();
        const FVector First=Mount.TransformPosition(Seat+FVector(7.,11.,7.*Rig.RiderScale));
        const FVector Second=Mount.TransformPosition(Seat+FVector(7.,-11.,7.*Rig.RiderScale));
        DerbyTwinAct::SaddleStand(RiderMesh,GestureMesh,First,Second,Rise);
    }
    const FVector BeforeLegFit=RiderMesh->GetRelativeLocation();
    const double SeatFit=1.-FMath::SmoothStep(.02,.72,NeckRun.Weight);
    bGestureVisible=DerbyMountFit::Fit(Number,IdleTime,Phase,Running?PushOff:0.,SeatFit,
        HorseMesh,RiderMesh,GestureMesh,bGestureVisible);
    SeatedOrigin+=RiderMesh->GetRelativeLocation()-BeforeLegFit;
    FestivalRig->Dress(Seat,Nose,Phase,Exchange && Number==11?RolePhase:Gag,EventKind,Running,Surface,
        bGestureVisible?static_cast<USkinnedMeshComponent*>(GestureMesh.Get()):RiderMesh.Get());
    if(Animal)FestivalRig->DrapeSaddle(IdleTime,Phase,Running?PushOff:0.);
    bGestureVisible=FestivalRig->FitMaskReins(RiderMesh,GestureMesh,bGestureVisible);
    const double Release=bGestureVisible && Special?
        ((StandOnSeat||Number==9)?Rise:NeckRun.Weight):0.;
    FestivalRig->LeaveTackOnMount(Release,RiderMesh,GestureMesh,Surface,SeatedOrigin);
    if(HorseGesturing && !Costume)UpdateSkinFolds(HorseGestureMesh);
    if(bGestureVisible && !Costume)UpdateSkinFolds(GestureMesh);
    if(!Costume)DerbyMountFit::Inspect(Number,IdleTime,Phase,Running?PushOff:0.,Time,Gag,EventKind,HorseMesh,
        bGestureVisible?static_cast<USkinnedMeshComponent*>(GestureMesh.Get()):RiderMesh.Get());
    if(TwinGestureMesh->IsVisible() && Number==3)UpdateSkinFolds(TwinGestureMesh);
    const bool CanShow=!Costume && (!bInside || (!Rig.Head.IsEmpty() && RiderMesh->GetBoneIndex(FName(*Rig.Head))!=INDEX_NONE));
    GestureMesh->SetVisibility(bGestureVisible && CanShow);
    RiderMesh->SetVisibility(!bGestureVisible && CanShow);
    // Calibrated nose socket is projected onto the travel direction, so lateral
    // head turns never move the horse into a neighbouring lane.
    // Between the gate and the finishing approach the body follows the course
    // and the neck can reach naturally. Pinning every muzzle throughout the lap
    // used to throw the entire animal backwards whenever the head bobbed forward.
    const double Pin=Running?FMath::Max(1.-FMath::SmoothStep(1.,35.,P.distance),
        FMath::SmoothStep(P.finishDistance-65.,P.finishDistance-20.,P.distance)):1.;
    if(Pin>0. && (Costume || (!Rig.Nose.IsEmpty() && HorseMesh->DoesSocketExist(FName(*Rig.Nose))))) {
        const FVector ActualNose=NoseWorld();
        const double Along=FVector::DotProduct(ActualNose-GetActorLocation(),GetActorForwardVector());
        AddActorWorldOffset(-GetActorForwardVector()*Along*Pin);
    }
    const double AbsolutePhase=Meters/FMath::Max(Rig.Stride,1.)+Number*.137;
    const bool WheelsCarry=Number==13 && EventKind!=1 && Gag>=.26 && Gag<=.91;
    if(Seek||!Running||WheelsCarry)for(auto& C:Clods)C.Born=-1;
    for(int i=0;i<Rig.Hooves.Num();++i) {
        if(!Surface->DoesSocketExist(Rig.Hooves[i]))continue;
        const FVector Foot=Costume?FestivalRig->CostumeFoot(i):Surface->GetSocketLocation(Rig.Hooves[i]);
        const double ShoeOffset=(i==1||i==2?.5:0.)+(i>1?.52/(2.*PI):0.)+(Number==11?.3/(2.*PI):0.);
        const double Marker=Costume?-ShoeOffset:Rig.Contacts.IsValidIndex(i)?Rig.Contacts[i]:0.;
        const bool Contact=Costume||Rig.Contacts.IsValidIndex(i)?
            FMath::FloorToInt(AbsolutePhase-Marker)>FMath::FloorToInt(PriorPhase-Marker):
            LastHoof[i]>8. && Foot.Z<=8.;
        if(Running && !WheelsCarry && bHasPose && !Seek && Contact && FDerbyHorseMove::MayLand(Number,i,Gag,EventKind,Foot.Z-GetActorLocation().Z)){
            if(Audio)Audio->HoofContact(Number,i,Foot,FMath::Clamp(P.speed/17.,.35,1.15));
            auto& C=Clods[ClodIndex];ClodIndex=(ClodIndex+1)%12;
            C.Start=FVector(Foot.X,Foot.Y,3.);C.Born=Time;
            C.Velocity=-GetActorForwardVector()*FMath::Min(360.,P.speed*21.)+GetActorRightVector()*(i%2?-47:47)+FVector(0,0,120+i*8.);
        }
        LastHoof[i]=Foot.Z;
    }
    PriorPhase=AbsolutePhase;
    for(int I=0;I<12;++I){
        const auto& C=Clods[I];const double Age=Time-C.Born;
        const bool Live=C.Born>=0 && Age>=0 && Age<.27;
        const FVector Pos=Live?C.Start+C.Velocity*Age-FVector(0,0,490.*Age*Age):GetActorLocation();
        Kickup->UpdateInstanceTransform(I,FTransform(FRotator(Live?Age*280:0,Number*31.,I*17.),Pos,
            FVector(Live?1.15*(1.-Age/.27):0.)),true,I==11,true);
    }
    // Cache the eye from the neck independently of hidden head geometry.
    USkinnedMeshComponent* Visible=bGestureVisible?static_cast<USkinnedMeshComponent*>(GestureMesh.Get()):static_cast<USkinnedMeshComponent*>(RiderMesh.Get());
    CachedEye=Number==7?FestivalRig->DuetEye():Costume?FestivalRig->GetComponentTransform().TransformPosition(FVector(0,0,211.)):
        Visible->DoesSocketExist(FName(*Rig.Eye))?Visible->GetSocketLocation(FName(*Rig.Eye)):
        HorseMesh->GetComponentLocation()+GetActorForwardVector()*31+FVector(0,0,218);
    if(NeckRun.Weight>.001 && Visible->DoesSocketExist(TEXT("neck"))){
        const FVector StableEye=Visible->GetSocketLocation(TEXT("neck"))+GetActorForwardVector()*14.+FVector(0.,0.,18.);
        CachedEye=FMath::Lerp(CachedEye,StableEye,NeckRun.Weight);
    }
    bHasPose=true;
}
FVector ADerbyRunner::NoseWorld() const
{
    if(Number==7 || Number==11)return FestivalRig->CostumeNose();
    const USkinnedMeshComponent* Skin=HorseGestureMesh->IsVisible()?static_cast<const USkinnedMeshComponent*>(HorseGestureMesh.Get()):HorseMesh.Get();
    if(!Rig.Nose.IsEmpty() && Skin->DoesSocketExist(FName(*Rig.Nose))){
        const FVector Snout=Skin->GetSocketLocation(FName(*Rig.Nose));
        if(Number==10){const FVector Mask=FestivalRig->MaskNose();
            return FVector::DotProduct(Mask-Snout,GetActorForwardVector())>0.?Mask:Snout;}
        return Snout;
    }
    return GetActorLocation();
}
FVector ADerbyRunner::EyeLocation() const
{
    return CachedEye;
}
void ADerbyRunner::FirstPerson(bool Inside)
{
    if(Inside==bInside)return;
    bInside=Inside;
    FestivalRig->SetInside(Inside);
    if(Rig.Head.IsEmpty() || RiderMesh->GetBoneIndex(FName(*Rig.Head))==INDEX_NONE) {
        RiderMesh->SetVisibility(!Inside && !bGestureVisible);GestureMesh->SetVisibility(!Inside && bGestureVisible);return;
    }
    for(USkinnedMeshComponent* Visible:{static_cast<USkinnedMeshComponent*>(RiderMesh.Get()),static_cast<USkinnedMeshComponent*>(GestureMesh.Get())}){
        if(Inside)Visible->HideBoneByName(FName(*Rig.Head),EPhysBodyOp::PBO_None);
        else Visible->UnHideBoneByName(FName(*Rig.Head));
    }
}
