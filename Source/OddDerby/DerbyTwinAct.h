#pragma once
#include "CoreMinimal.h"

class USkeletalMeshComponent;
class UPoseableMeshComponent;
struct FDerbyNeckClimb;

namespace DerbyTwinAct {
// Each jockey trades two outward boot kicks with the other while riding the same stride.
bool Pose(USkeletalMeshComponent* Base, UPoseableMeshComponent* Output, double Progress, bool Rear);
bool Spotlight(USkeletalMeshComponent* Base,UPoseableMeshComponent* Output,int Type,int Kind,double Progress,bool Rear=false);
bool Exchange(USkeletalMeshComponent* Base,UPoseableMeshComponent* Output,int Kind,double Progress,double Side,bool FinalLap,bool Rear=false);
void GripNeck(USkeletalMeshComponent* Base,UPoseableMeshComponent* Output,FDerbyNeckClimb& Climb,const FTransform& Mount);
void SaddleStand(USkeletalMeshComponent* Base,UPoseableMeshComponent* Output,FVector FirstWorld,FVector SecondWorld,double Weight);
void Transfer(USkeletalMeshComponent* Base,UPoseableMeshComponent* Output,const FVector& Hip,
    const FVector (&Boots)[2],const FVector (&Hands)[2],const double (&Swing)[2],double Turn,bool KeepGesture);
void Dance(USkeletalMeshComponent* Base,UPoseableMeshComponent* Output,const FTransform& Seat,
    const FVector (&Ledge)[2],double Progress,bool Rear);
}
