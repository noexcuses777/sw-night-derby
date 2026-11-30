#pragma once
#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "DerbySaddleCloth.generated.h"

class USkinnedMeshComponent;

// Both numerals, hem and stitching are printed on one pair of surface-fitted cloths.
UCLASS()
class UDerbySaddleCloth : public UProceduralMeshComponent
{
    GENERATED_BODY()
public:
    bool Fit(int32 Type);
    void AssignNumber(int32 Number);
    void MountOnSkin(USkinnedMeshComponent* Skin);
    void Drape(double IdlePhase,double RunPhase,double GaitBlend);
    FVector CentreWorld(const FVector* Viewer=nullptr) const;
private:
    int32 Columns=0,Rows=0,PrintedNumber=0;
    int32 AnimalIndex=INDEX_NONE;
    double PreviousIdle=-1.,PreviousRun=-1.,PreviousBlend=-1.;
    TArray<FVector> Points,Normals;
    TArray<int32> Indices;
    TArray<FProcMeshTangent> Tangents;
    FVector Centre=FVector::ZeroVector;
    FTransform InverseRest=FTransform::Identity;
    bool bCalibrated=false;
};
