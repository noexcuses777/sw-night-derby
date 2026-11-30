#include "DerbyPark.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Scalability.h"
#include "Core/DerbyCore.h"

namespace {
const FName DistantTreeTag(TEXT("DerbyDistantTrees"));
}

ADerbyPark::ADerbyPark()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("ParkOrigin")));
    RootComponent->SetMobility(EComponentMobility::Static);
}
void ADerbyPark::BeginPlay()
{
    Super::BeginPlay();
    DressFestivalTrack();
    RefreshScalability();
}
void ADerbyPark::DressFestivalTrack()
{
    // The original arena retains its survey, rails and grandstand. Each section of
    // its race surface uses scanned grass, overlapping apron edges and real mown stripes.
    auto Load=[](const FString& Name){
        return LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/Environment/EventField/%s.%s"),*Name,*Name));
    };
    TInlineComponentArray<UHierarchicalInstancedStaticMeshComponent*> Sections(this);
    bool Decorated=false;
    for(auto* Group:Sections){
        const UStaticMesh* Original=Group->GetStaticMesh();
        if(Original && Original->GetName()==TEXT("TerracePlanter"))Decorated=true;
        if(!Original || !Original->GetName().StartsWith(TEXT("Bend")))continue;
        if(auto* Turf=Load(TEXT("FestivalTurf")+Original->GetName().Right(2))){
            Group->UnregisterComponent();Group->SetStaticMesh(Turf);Group->RegisterComponent();
        }
    }
    if(Decorated)return;
    const double Radius=derby::TurnRadius;
    const double Straight=(derby::CourseLength-2.*PI*Radius)*.5;
    const auto Course=[&](double Station,double Side){
        double D=FMath::Fmod(Station+Straight*.5,derby::CourseLength);
        double X,Y,Angle;
        if(D<Straight){X=-Straight*.5+D;Y=0;Angle=0.;}
        else if(D<Straight+PI*Radius){Angle=(D-Straight)/Radius;X=Straight*.5+Radius*FMath::Sin(Angle);Y=Radius-Radius*FMath::Cos(Angle);}
        else if(D<2.*Straight+PI*Radius){X=Straight*.5-(D-Straight-PI*Radius);Y=2.*Radius;Angle=PI;}
        else{Angle=PI+(D-2.*Straight-PI*Radius)/Radius;X=-Straight*.5+Radius*FMath::Sin(Angle);Y=Radius-Radius*FMath::Cos(Angle);}
        return FTransform(FRotator(0,FMath::RadiansToDegrees(Angle),0),FVector((X+Side*FMath::Sin(Angle))*100.,
            (Y-Side*FMath::Cos(Angle))*100.,0));
    };
    TArray<FTransform> Flowers,Pennants,Shelters;
    for(int I=0;I<58;++I)Flowers.Add(Course(derby::CourseLength-116.+4.*I,11.2));
    for(int I=0;I<38;++I)Pennants.Add(Course(18.+31.*I,-12.3));
    for(double Station:{147.,317.,632.,850.,1089.})Shelters.Add(Course(Station,-20.5));
    if(auto* Mesh=Load(TEXT("TerracePlanter")))AddParkGroup(Mesh,Flowers);
    if(auto* Mesh=Load(TEXT("FestivalPennants")))AddParkGroup(Mesh,Pennants);
    if(auto* Mesh=Load(TEXT("BroadcastShelter")))AddParkGroup(Mesh,Shelters);
}
void ADerbyPark::SeparateDistantTrees()
{
    // Old cooked maps combine near and distant instances in a group for each species.
    // Split those groups once, only when a player first selects inexpensive shadows.
    TInlineComponentArray<UHierarchicalInstancedStaticMeshComponent*> Groups(this);
    const double HalfStraight=(derby::CourseLength-2.*PI*derby::TurnRadius)*25.;
    const double Radius=derby::TurnRadius*100.;
    for(auto* Group:Groups){
        UStaticMesh* Mesh=Group->GetStaticMesh();
        if(!Mesh || !Mesh->GetName().StartsWith(TEXT("Park")))continue;
        TArray<int32> Indices;
        TArray<FTransform> FarTransforms;
        for(int32 I=0;I<Group->GetInstanceCount();++I){
            FTransform T;
            if(!Group->GetInstanceTransform(I,T,false))continue;
            const FVector P=T.GetLocation();
            const double Dx=P.X-FMath::Clamp(P.X,-HalfStraight,HalfStraight);
            const double FromCourse=FMath::Abs(FMath::Sqrt(Dx*Dx+FMath::Square(P.Y-Radius))-Radius);
            if(FromCourse>=5500.){Indices.Add(I);FarTransforms.Add(T);}
        }
        if(Indices.IsEmpty())continue;
        if(Indices.Num()==Group->GetInstanceCount()){Group->ComponentTags.AddUnique(DistantTreeTag);continue;}
        auto* Far=NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
        Far->SetupAttachment(Group);Far->SetMobility(EComponentMobility::Static);
        Far->SetStaticMesh(Mesh);Far->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Far->SetCanEverAffectNavigation(false);Far->ComponentTags=Group->ComponentTags;Far->ComponentTags.AddUnique(DistantTreeTag);
        // Coordinates belong to the existing instance group. Keep its local transform.
        if(!Group->RemoveInstances(Indices))continue;
        AddInstanceComponent(Far);Far->RegisterComponent();Far->AddInstances(FarTransforms,false,false,false);
    }
    bTreeBandsReady=true;
}
void ADerbyPark::RefreshScalability()
{
    const auto Level=Scalability::GetQualityLevels();
    const int32 Density=FMath::Clamp(Level.FoliageQuality,0,2);
    const int32 Shadows=FMath::Clamp(Level.ShadowQuality,0,2);
    if(Density==AppliedFoliage && Shadows==AppliedShadow)return;
    if(Shadows<2 && !bTreeBandsReady)SeparateDistantTrees();
    TInlineComponentArray<UHierarchicalInstancedStaticMeshComponent*> Groups(this);
    for(auto* Group:Groups){
        UStaticMesh* Mesh=Group->GetStaticMesh();if(!Mesh)continue;
        const FString Name=Mesh->GetName();
        FIntPoint Distance;
        bool bCast=true;
        if(Name==TEXT("TerraceChair")){
            const FIntPoint ByTier[]={{4000,8500},{6500,13500},{9000,19000}};
            Distance=ByTier[Density];bCast=Shadows>=2;
        }else if(Name.StartsWith(TEXT("Gallery"))){
            const FIntPoint ByTier[]={{7000,14000},{10000,22000},{15000,32000}};
            Distance=ByTier[Density];bCast=false;
        }else if(Group->ComponentHasTag(TEXT("SWGardenMeadow"))){
            const FIntPoint ByTier[]={{1800,4200},{3000,7900},{5000,11200}};
            Distance=ByTier[Density];bCast=false;
        }else if(Group->ComponentHasTag(TEXT("SWGardenHedge"))){
            const FIntPoint ByTier[]={{4000,8500},{7000,13500},{9500,19000}};
            Distance=ByTier[Density];bCast=false;
        }else if(Group->ComponentHasTag(TEXT("SWGardenWoodland"))){
            const FIntPoint ByTier[]={{17500,32000},{22500,41000},{32000,60000}};
            Distance=ByTier[Density];bCast=false;
        }else if(Group->ComponentHasTag(TEXT("SWGardenCopse"))){
            const FIntPoint ByTier[]={{10500,21500},{13500,29000},{19000,41000}};
            Distance=ByTier[Density];bCast=Shadows>=2 && !Group->ComponentHasTag(DistantTreeTag);
        }else if(Name.StartsWith(TEXT("Park"))){
            const FIntPoint ByTier[]={{15500,32000},{24000,48000},{33000,67500}};
            Distance=ByTier[Density];bCast=Shadows>=2 || !Group->ComponentHasTag(DistantTreeTag);
        }else continue;
        if(Group->InstanceStartCullDistance!=Distance.X || Group->InstanceEndCullDistance!=Distance.Y)
            Group->SetCullDistances(Distance.X,Distance.Y);
        Group->SetCastShadow(bCast);
    }
    AppliedFoliage=Density;AppliedShadow=Shadows;
}
void ADerbyPark::AddParkGroup(UStaticMesh* Mesh,const TArray<FTransform>& Transforms)
{
    if (!Mesh || Transforms.IsEmpty()) return;
    auto* Group=NewObject<UHierarchicalInstancedStaticMeshComponent>(this,MakeUniqueObjectName(this,UHierarchicalInstancedStaticMeshComponent::StaticClass(),Mesh->GetFName()),RF_Transactional);
    Group->SetupAttachment(RootComponent); Group->SetMobility(EComponentMobility::Static);
    Group->SetStaticMesh(Mesh); Group->SetCollisionProfileName(TEXT("BlockAll"));
    if (Mesh->GetName()==TEXT("TerraceChair")) {
        Group->SetCullDistances(9000,19000);
        Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    }
    if (Mesh->GetName().StartsWith(TEXT("Gallery"))) {
        Group->SetCullDistances(15000,32000);
        Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Group->SetCastShadow(false);
    }
    if (Mesh->GetName().StartsWith(TEXT("Park"))) {
        Group->SetCullDistances(33000,67500);
        Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    }
    AddInstanceComponent(Group); Group->RegisterComponent(); Group->AddInstances(Transforms,false,false);
    if(!HasActorBegunPlay())MarkPackageDirty();
}
