#pragma once
#include "CoreMinimal.h"

class USkeletalMeshComponent;
class UPoseableMeshComponent;
class USkinnedMeshComponent;

// Fit clothed thighs and boots to the current gallop or idle body. Returns the
// visible rider overlay, preserving any gesture already written to its bones.
namespace DerbyMountFit {
bool Fit(int32 Number, double IdlePhase, double RunPhase, double RunWeight, double Weight,
         USkeletalMeshComponent* Horse, USkeletalMeshComponent* Rider,
         UPoseableMeshComponent* Pose, bool AlreadyPosed);
bool Available();
void Inspect(int32 Number,double Idle,double Run,double Mix,double Clock,double Gag,int Kind,
             USkeletalMeshComponent* Horse,USkinnedMeshComponent* Visible);
}
