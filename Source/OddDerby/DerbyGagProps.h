#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DerbyGagProps.generated.h"

class USkinnedMeshComponent;
class UStaticMeshComponent;

// Time-sampled local transforms keep the mounted props and loose pages replayable.
UCLASS()
class ODDDERBY_API UDerbyGagProps : public UActorComponent
{
    GENERATED_BODY()
public:
    UDerbyGagProps();
    bool Bind(int32 Entrant);
    void Apply(USkinnedMeshComponent* Rider, double EventAlpha);
private:
    struct FPropTrack {
        TArray<FTransform> Frames;
        TArray<float> HandWeights;
    };
    TArray<FPropTrack> Tracks;
    FName AnchorBone=TEXT("hip");
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Parts;
};
