#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/DerbyCore.h"
#include "DerbyRunner.generated.h"

class UDerbyAudio;
class USkeletalMeshComponent;
class UAnimSequence;
class UPoseableMeshComponent;
class UInstancedStaticMeshComponent;
class UDerbyFestivalRig;
class UDerbyEncore;
class UDerbyTwinTack;
struct FDerbyRig
{
    FString Horse, Rider, Gallop, Ride, Idle, Rest, Head, Eye, Seat, Nose, GagHorse, GagRider;
    TArray<FName> Hooves;
    TArray<double> Contacts;
    TArray<double> IdleSaddle,RunSaddle;
    double BibWidth=0.;
    TArray<int> CoatSlots,ClothSlots,SilkSlots;
    FString CoatMap,EntrantColor;
    FString Species;
    float RiderScale=1.f;
    FVector SpeciesSeat=FVector(0,0,145),SpeciesNose=FVector(150,0,150);
    FVector RiderOffset=FVector::ZeroVector, MeshOffset=FVector::ZeroVector;
    FRotator MeshRotation=FRotator::ZeroRotator;
    double Stride=6.4, NoseCm=120, CuePhase=.2;
    bool RiderAtOrigin=false;
    static bool Load(TArray<FDerbyRig>& Out,FString& Status);
};
UCLASS()
class ODDDERBY_API ADerbyRunner : public AActor
{
    GENERATED_BODY()
public:
    ADerbyRunner();
    bool Bind(const FDerbyRig& InRig,int Id);
    void SetBib(int32 OneBased);
    FVector BibWorld(const FVector* Viewer=nullptr) const;
    void SetEventKind(int32 Kind) {EventKind=Kind;}
    void SetRivalContext(double Side,bool FinalLap);
    void PoseAt(const derby::Pose& Pose,double Meters,double Time,double GagAlpha,bool bRunning,bool bSeek,UDerbyAudio* Audio);
    FVector EyeLocation() const;
    FVector NoseWorld() const;
    void FirstPerson(bool Inside);
    bool HasGesture() const {return FestivalRig!=nullptr || GagRiderClip!=nullptr || GagHorseClip!=nullptr;}
    double SoundPhase() const {return Rig.CuePhase;}
private:
    struct FClod {FVector Start,Velocity;double Born=-1;};
    FClod Clods[12];
    int ClodIndex=0;
    double PriorPhase=-1;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Kickup;
    UPROPERTY() TObjectPtr<USkeletalMeshComponent> HorseMesh;
    UPROPERTY() TObjectPtr<USkeletalMeshComponent> RiderMesh;
    UPROPERTY() TObjectPtr<USkeletalMeshComponent> TwinMesh;
    UPROPERTY() TObjectPtr<UPoseableMeshComponent> TwinGestureMesh;
    UPROPERTY() TObjectPtr<UPoseableMeshComponent> GestureMesh;
    UPROPERTY() TObjectPtr<UPoseableMeshComponent> HorseGestureMesh;
    UPROPERTY() TObjectPtr<UDerbyFestivalRig> FestivalRig;
    UPROPERTY() TObjectPtr<UDerbyEncore> Encore;
    UPROPERTY() TObjectPtr<UDerbyTwinTack> TwinTack;
    UPROPERTY() TObjectPtr<UAnimSequence> GallopClip;
    UPROPERTY() TObjectPtr<UAnimSequence> RideClip;
    UPROPERTY() TObjectPtr<UAnimSequence> IdleClip;
    UPROPERTY() TObjectPtr<UAnimSequence> RestClip;
    UPROPERTY() TObjectPtr<UAnimSequence> GagHorseClip;
    UPROPERTY() TObjectPtr<UAnimSequence> GagRiderClip;
    FDerbyRig Rig;
    int Number=0, EventKind=0;
    double RivalSide=1.;
    bool bFinalLapExchange=false;
    bool bInside=false,bHasPose=false;
    bool bGestureVisible=false;
    FVector CachedEye=FVector::ZeroVector;
    TArray<TArray<FTransform>> GestureCorrections;
    TArray<TArray<FTransform>> HorseCorrections;
    TArray<double> LastHoof;
};
