#pragma once
#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "DerbyDuet.generated.h"

class UAnimSequence;
class UStaticMeshComponent;
class USplineMeshComponent;
class USkeletalMeshComponent;
class UPoseableMeshComponent;

UCLASS()
class UDerbyDuet : public USceneComponent
{
    GENERATED_BODY()
public:
    bool Build();
    void SetRivalContext(double Side,bool FinalLap);
    void Pose(double Phase,double Alpha,int32 Kind,double Clock,bool Running);
    void SetInside(bool Inside);
    USceneComponent* RearShell() const;
    UPoseableMeshComponent* Performer(int32 Index) const {return People.IsValidIndex(Index)?People[Index].Get():nullptr;}
    FVector Nose() const;
    FVector Eye() const;
    FVector Foot(int32 Index) const;
private:
    double RivalSide=1.;
    bool bRivalFinalLap=false;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Shells;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> SaddleFigure;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> FigureHead;
    UPROPERTY() TArray<TObjectPtr<USplineMeshComponent>> Reins;
    UPROPERTY() TArray<TObjectPtr<USplineMeshComponent>> RecoveryLoops;
    UPROPERTY() TArray<TObjectPtr<USkeletalMeshComponent>> Players;
    UPROPERTY() TArray<TObjectPtr<UPoseableMeshComponent>> People;
    UPROPERTY() TArray<TObjectPtr<UAnimSequence>> Clips;
};
