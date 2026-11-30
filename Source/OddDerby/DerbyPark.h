#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DerbyPark.generated.h"

UCLASS()
class ODDDERBY_API ADerbyPark : public AActor
{
    GENERATED_BODY()
public:
    ADerbyPark();
    UFUNCTION(BlueprintCallable,Category="Park") void AddParkGroup(UStaticMesh* Mesh,const TArray<FTransform>& Transforms);
    void RefreshScalability();
protected:
    virtual void BeginPlay() override;
private:
    bool bTreeBandsReady=false;
    int32 AppliedFoliage=INDEX_NONE,AppliedShadow=INDEX_NONE;
    void SeparateDistantTrees();
    void DressFestivalTrack();
};
