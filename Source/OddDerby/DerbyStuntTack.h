#pragma once
#include "CoreMinimal.h"

class UProceduralMeshComponent;
class USceneComponent;
class USkinnedMeshComponent;

namespace DerbyStuntTack {
// Shoulder loops and stirrup irons have the same reference frame as the saddle seat.
UProceduralMeshComponent* Build(USceneComponent* Parent,USkinnedMeshComponent* MaterialSource,bool Pony);
void HideRiderTack(USkinnedMeshComponent* Skin);
FVector Ankle(bool Pony,double Side);
FVector Palm(bool Pony,double Side);
}
