#pragma once
#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "DerbyEncore.generated.h"

class UStaticMeshComponent;
class USkeletalMeshComponent;
class UPoseableMeshComponent;
class UProceduralMeshComponent;

// Mechanical parts and the second live mount sample the same seconds and metres
// as their own runner, including when the photo replay seeks backwards.
UCLASS()
class ODDDERBY_API UDerbyEncore : public USceneComponent
{
    GENERATED_BODY()
public:
    bool Build(int32 TypeIndex,USkeletalMeshComponent* Mount);
    void Pose(USkeletalMeshComponent* Mount,double Phase,double Distance,double Time,
              double Alpha,int32 Kind,bool Racing);
    USkeletalMeshComponent* SecondPony() const { return Partner; }
    void PlaceSeats(USkeletalMeshComponent* Mount,double Idle,double Gallop,bool Racing,double PushOff);
    void SetTeamBib(int32 OneBased);
    bool FitRider(USkeletalMeshComponent* Rider,UPoseableMeshComponent* Overlay,bool AlreadyPosed,double Alpha,int32 Kind);
private:
    UStaticMeshComponent* AddPart(const TCHAR* Name,USceneComponent* Parent);
    void Rock(USkeletalMeshComponent* Mount,double Phase,double Distance,double Time,double Alpha,bool Racing);
    void Shift(double Distance,double Alpha);
    void PairForTransfer(double Phase,double Alpha,int32 Kind,bool Racing);
    int32 Type=INDEX_NONE;
    double TransferPhase=0.;
    bool bSeparateTack=false;
    UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> StuntTack;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Parts;
    UPROPERTY() TObjectPtr<USkeletalMeshComponent> Partner;
    UPROPERTY() TObjectPtr<class UDerbySaddleCloth> PartnerCloth;
};
