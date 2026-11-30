#pragma once
#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "DerbyTwinTack.generated.h"

class USkinnedMeshComponent;

UCLASS()
class UDerbyTwinTack : public UProceduralMeshComponent
{
    GENERATED_BODY()
public:
    bool Fit(USkinnedMeshComponent* Front,USkinnedMeshComponent* FrontAct,
        USkinnedMeshComponent* Rear,USkinnedMeshComponent* RearAct);
    void Drape(double Idle,double Gallop,double Blend,const FVector& FrontDelta,const FVector& RearDelta);
    FVector Seat(bool Rear) const;
    FTransform SeatFrame(bool Rear) const;
    FVector DanceFoot(bool Rear,int Side) const;
    void Reins(USkinnedMeshComponent* Horse,USkinnedMeshComponent* Front,USkinnedMeshComponent* Rear,
        double FrontRelease,double RearRelease,double ReleasedSide=0.);
private:
    TArray<uint8> Samples;
    TArray<FVector> Covers,CoverNormals,Straps,StrapNormals;
    TArray<int32> CoverFaces,StrapFaces;
    TArray<FVector2D> CoverUV,StrapUV;
    UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> Irons;
};
