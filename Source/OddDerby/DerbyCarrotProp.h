#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DerbyCarrotProp.generated.h"

class USkinnedMeshComponent;
class UStaticMeshComponent;

UCLASS()
class ODDDERBY_API UDerbyCarrotProp : public UActorComponent
{
    GENERATED_BODY()
public:
    bool Bind();
    // A negative alpha is ordinary riding. -2 is the same race after the bite.
    void Apply(double Alpha, USkinnedMeshComponent* Horse, USkinnedMeshComponent* Rider);
private:
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Rod;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Cord;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Carrot;
};
