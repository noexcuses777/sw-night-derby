#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/DerbyCore.h"
#include "DerbyGates.generated.h"
class UInstancedStaticMeshComponent;
UCLASS()
class ODDDERBY_API ADerbyGates:public AActor
{
    GENERATED_BODY()
public:
    ADerbyGates();
    void Prepare(const derby::Plan& Plan,int Subject,int OtherHorse);
    void PrepareLanes(const TArray<double>& LaneMeters,const TArray<double>& RunnerHalfWidths = {});
    void Sample(bool InRace,double Seconds);
private:
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Frames;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Leaves;
    TArray<double> Lanes,DoorHalfWidths;
    double LastAngle=-1;
};
