#pragma once
#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "DerbyFestivalRig.generated.h"

class UStaticMeshComponent;
class UProceduralMeshComponent;
class UTextRenderComponent;
class USkinnedMeshComponent;
class USkeletalMeshComponent;
class UPoseableMeshComponent;
class UDerbySaddleCloth;
class UDerbyDuet;

UCLASS()
class ODDDERBY_API UDerbyFestivalRig : public USceneComponent
{
    GENERATED_BODY()
public:
    bool Build(int32 TypeIndex,float NoseOffset);
    void SetBib(int32 OneBased);
    FVector BibWorld(const FVector* Viewer=nullptr) const;
    void SetInside(bool Inside);
    void SetRivalContext(double Side,bool FinalLap);
    void PoseBody(double Phase,double Alpha,int32 EventKind,double Clock,bool Running);
    void Dress(const FVector& Seat,const FVector& Nose,double Phase,double Alpha,int32 EventKind,bool Running,USkinnedMeshComponent* Horse,USkinnedMeshComponent* Rider);
    void DrapeSaddle(double Idle,double Run,double Blend);
    FVector CostumeNose() const;
    FVector CostumeFoot(int32 Index) const;
    FVector DuetEye() const;
    FVector MaskNose() const;
    bool FitMaskReins(USkeletalMeshComponent* Rider,UPoseableMeshComponent* PosedRider,bool AlreadyPosed) const;
    void PrepareLooseTack(USkeletalMeshComponent* Rider);
    void LeaveTackOnMount(double Release,USkeletalMeshComponent* Rider,UPoseableMeshComponent* RiderPose,
        USkinnedMeshComponent* Horse,FVector SeatedOrigin);
private:
    UStaticMeshComponent* Part(const TCHAR* MeshName);
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Gear;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Confetti;
    UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> Exhaust;
    UPROPERTY() TObjectPtr<UDerbySaddleCloth> NumberCloth;
    UPROPERTY() TObjectPtr<UDerbyDuet> Duet;
    UPROPERTY() TObjectPtr<UPoseableMeshComponent> LooseTack;
    int32 ReinsSlot=INDEX_NONE,IronsSlot=INDEX_NONE;
    int32 Type=0;
    float NoseCm=160.f;
    double MaskScale=1.;
    double RivalSide=1.;
    FVector MuzzleTip=FVector::ZeroVector;
    bool bInside=false;
};
