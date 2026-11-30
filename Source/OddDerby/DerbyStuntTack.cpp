#include "DerbyStuntTack.h"
#include "Components/SkinnedMeshComponent.h"
#include "Engine/SkinnedAsset.h"
#include "GameFramework/Actor.h"
#include "ProceduralMeshComponent.h"

namespace {
struct FTubes {
    TArray<FVector> Vertices,Normals;
    TArray<FVector2D> UV;
    TArray<int32> Faces;
    void Tube(const TArray<FVector>& Path,double Radius){
        constexpr int32 N=8;
        const int Base=Vertices.Num();
        for(int J=0;J<Path.Num();++J){
            const FVector Tangent=(Path[FMath::Min(J+1,Path.Num()-1)]-Path[FMath::Max(J-1,0)]).GetSafeNormal();
            const FVector Ref=FMath::Abs(Tangent.X)<.85?FVector::ForwardVector:FVector::UpVector;
            const FVector Up=FVector::CrossProduct(Tangent,Ref).GetSafeNormal();
            const FVector Across=FVector::CrossProduct(Tangent,Up);
            for(int K=0;K<N;++K){
                const double Angle=2.*PI*K/N;
                const FVector Normal=FMath::Cos(Angle)*Up+FMath::Sin(Angle)*Across;
                Vertices.Add(Path[J]+Radius*Normal);Normals.Add(Normal);UV.Emplace(double(K)/N,double(J)/(Path.Num()-1));
                if(J+1<Path.Num()){
                    const int A=Base+J*N+K,B=Base+J*N+(K+1)%N;
                    Faces.Append({A,B+N,B,A,A+N,B+N});
                }
            }
        }
    }
    void Finish(UProceduralMeshComponent* Mesh,int Section){
        Mesh->CreateMeshSection_LinearColor(Section,Vertices,Faces,Normals,UV,{}, {},false);
    }
};
}
FVector DerbyStuntTack::Ankle(bool Pony,double Side){return FVector(-1.,Side*(Pony?28.:36.),Pony?-27.:-39.);}
FVector DerbyStuntTack::Palm(bool Pony,double Side){return FVector(Pony?23.:19.,Side*(Pony?18.:17.),Pony?40.:17.);}

void DerbyStuntTack::HideRiderTack(USkinnedMeshComponent* Skin){
    for(FName Name:{FName(TEXT("SaddleLeather")),FName(TEXT("BitMetal"))}){
        const int Slot=Skin->GetMaterialIndex(Name);
        if(Slot!=INDEX_NONE)for(int L=0;L<Skin->GetSkinnedAsset()->GetLODNum();++L)
            Skin->ShowMaterialSection(Slot,INDEX_NONE,false,L);
    }
}

UProceduralMeshComponent* DerbyStuntTack::Build(USceneComponent* Parent,USkinnedMeshComponent* Skin,bool Pony){
    auto* Owner=Parent->GetOwner();
    auto* Mesh=NewObject<UProceduralMeshComponent>(Owner);
    Owner->AddInstanceComponent(Mesh);Mesh->SetupAttachment(Parent);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);Mesh->SetCanEverAffectNavigation(false);
    Mesh->RegisterComponent();
    FTubes Leather,Metal;
    for(const double Side:{-1.,1.}){
        const FVector Sole=Ankle(Pony,Side)+FVector(7.,0.,-4.);
        const FVector Top=Sole+FVector(0.,0.,12.);
        const FVector Hitch(4.,Side*(Pony?17.:21.),-2.);
        for(const double Edge:{-1.15,1.15}){
            const FVector Offset(Edge,0.,0.);
            Leather.Tube({Hitch+Offset,FMath::Lerp(Hitch,Top,.57)+Offset+FVector(0.,Side*2.5,0.),Top+Offset},1.25);
        }
        // The boot rests on the transverse bar. A second bar under the sole
        // gives it depth and closes the forged iron at the toe.
        for(const double X:{-1.3,1.3}){
            TArray<FVector> Loop;
            for(auto YZ:{FVector2D(-5.4,0),FVector2D(5.4,0),FVector2D(5.6,2),
                FVector2D(3.8,8),FVector2D(.8,12),FVector2D(-.8,12),FVector2D(-3.8,8),FVector2D(-5.6,2),FVector2D(-5.4,0)})
                Loop.Add(Sole+FVector(X,YZ.X,YZ.Y));
            Metal.Tube(Loop,.68);
        }
        const FVector Grip=Palm(Pony,Side)+FVector(3.,0.,-2.);
        const FVector Heel(Grip.X-9.,Side*(Pony?14.:17.),-2.),Toe(Grip.X+8.,Heel.Y,Heel.Z+.8);
        Leather.Tube({Heel,Heel+FVector(0.,0.,8.),Grip-FVector(5.,0,0),Grip+FVector(5.,0,0),Toe+FVector(0,0,7.),Toe},1.35);
        Metal.Tube({Grip-FVector(4.,0,0),Grip+FVector(4.,0,0)},1.65);
    }
    Leather.Finish(Mesh,0);Metal.Finish(Mesh,1);
    Mesh->SetMaterial(0,Skin->GetMaterial(Skin->GetMaterialIndex(TEXT("SaddleLeather"))));
    Mesh->SetMaterial(1,Skin->GetMaterial(Skin->GetMaterialIndex(TEXT("BitMetal"))));
    return Mesh;
}
