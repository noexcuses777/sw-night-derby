#pragma once
#include "CoreMinimal.h"

class USkinnedMeshComponent;

struct FDerbyNeckClimb {
    FVector Seat,LeftBoot,RightBoot,LeftPalm,RightPalm,FaceCrest,Outward;
    TArray<FVector,TInlineAllocator<16>> PalmRail[2];
    double Weight=0.;
};

// Returned contacts use the visible horse's component space.
FDerbyNeckClimb SampleNeckClimb(USkinnedMeshComponent* Horse,double Phase,int Kind);
