#pragma once

#include "CoreMinimal.h"

class USkeletalMeshComponent;
class USkinnedMeshComponent;
class USceneComponent;
class UPoseableMeshComponent;

// These transforms are sampled on the race clock, including slow motion and seeks.
// Race distances and the finish-line reference remain in the race controller.
struct FDerbyHorseMove
{
    static FTransform Body(int32 Type, double Phase, double Progress, int32 Kind,
                           double Clock, bool Running, double NoseCm);
    static void PrepareOverlay(USkeletalMeshComponent* Base, UPoseableMeshComponent* Overlay);
    static bool Layer(int32 Type, double Phase, double Progress, int32 Kind, bool Running,
                      USkeletalMeshComponent* Base, UPoseableMeshComponent* Overlay, bool AlreadyLayered,double RivalSide=1.);
    static void Plant(int32 Type, double Phase, double Progress, int32 Kind, bool Running,
                      USkinnedMeshComponent* Horse, USceneComponent* BodyComponent);
    static bool MayLand(int32 Type,int32 Foot,double Progress,int32 Kind,double GroundHeightCm);
};
