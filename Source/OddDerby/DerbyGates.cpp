#include "DerbyGates.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
ADerbyGates::ADerbyGates(){
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("GateAssembly")));
    Frames=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("StartingBoxes"));
    Leaves=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("SpringDoors"));
    for(auto* Mesh:{Frames.Get(),Leaves.Get()}){
        Mesh->SetupAttachment(RootComponent);Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    }
}
void ADerbyGates::Prepare(const derby::Plan& Plan,int Subject,int OtherHorse){
    TArray<double> Positions;
    for(int H=0;H<8;++H){
        if(OtherHorse<0 || H==Subject || H==OtherHorse)Positions.Add(Plan.Sample(H,0).y);
    }
    PrepareLanes(Positions);
}
void ADerbyGates::PrepareLanes(const TArray<double>& LaneMeters,const TArray<double>& RunnerHalfWidths){
    Frames->ClearInstances();Leaves->ClearInstances();Lanes.Reset();DoorHalfWidths.Reset();LastAngle=-1;
    Frames->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Environment/Geometry/Stall.Stall")));
    Leaves->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Environment/Geometry/GateLeaf.GateLeaf")));
    for(int I=0;I<LaneMeters.Num();++I){
        const double Body=RunnerHalfWidths.IsValidIndex(I)?RunnerHalfWidths[I]:.41;
        double Gap=.40;
        for(int J=0;J<LaneMeters.Num();++J)if(J!=I){
            const double Other=RunnerHalfWidths.IsValidIndex(J)?RunnerHalfWidths[J]:.41;
            Gap=FMath::Min(Gap,FMath::Abs(LaneMeters[I]-LaneMeters[J])-Body-Other);
        }
        const double HalfWidth=(Body+FMath::Max(0.,Gap*.5))*100.;
        const double Y=LaneMeters[I]*100.;
        Frames->AddInstance(FTransform(FRotator::ZeroRotator,FVector(28,Y,0),FVector(1.,HalfWidth/77.5,1.)));Lanes.Add(Y);
        Leaves->AddInstance(FTransform::Identity);Leaves->AddInstance(FTransform::Identity);
        DoorHalfWidths.Add(HalfWidth-4.);
    }
    Sample(true,0);
}
void ADerbyGates::Sample(bool InRace,double Seconds){
    SetActorHiddenInGame(!InRace || Seconds>11);
    if(!InRace || Seconds>11)return;
    // Shift the gantry to the service apron once the last horse is clear.
    SetActorLocation(FVector(0,-2000.*FMath::SmoothStep(6.,11.,Seconds),0));
    const double Angle=95.*FMath::SmoothStep(0.,.42,Seconds);
    if(FMath::IsNearlyEqual(LastAngle,Angle))return;
    for(int I=0;I<Lanes.Num();++I){
        const double DoorHalfWidth=DoorHalfWidths[I];
        const FVector Size(1.,DoorHalfWidth/71.,1.);
        Leaves->UpdateInstanceTransform(2*I,FTransform(FRotator(0,-Angle,0),FVector(31,Lanes[I]-DoorHalfWidth,0),Size),false,false);
        Leaves->UpdateInstanceTransform(2*I+1,FTransform(FRotator(0,180.+Angle,0),FVector(31,Lanes[I]+DoorHalfWidth,0),Size),false,I+1==Lanes.Num());
    }
    LastAngle=Angle;
}
