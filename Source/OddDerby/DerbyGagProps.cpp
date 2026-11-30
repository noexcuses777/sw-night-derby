#include "DerbyGagProps.h"
#include "Components/SkinnedMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

UDerbyGagProps::UDerbyGagProps()
{
    PrimaryComponentTick.bCanEverTick=false;
}

bool UDerbyGagProps::Bind(int32 Entrant)
{
    for (auto& Part:Parts) if (Part) Part->DestroyComponent();
    Parts.Reset();
    Tracks.Reset();
    if (Entrant!=1 && Entrant!=3 && Entrant!=6) return true;
    AnchorBone=Entrant==3 ? FName(TEXT("neck")) : FName(TEXT("hip"));
    FString Text;
    TSharedPtr<FJsonObject> Doc;
    const FString Filename=FPaths::ProjectContentDir()/TEXT("Data/prop_motion.json");
    if (!FFileHelper::LoadFileToString(Text,*Filename) ||
        !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Doc) || !Doc.IsValid()) return false;

    const TArray<TSharedPtr<FJsonValue>>* Rows=nullptr;
    const TCHAR* Routine=Entrant==1 ? TEXT("papers") : Entrant==3 ? TEXT("cape") : TEXT("flag");
    if (!Doc->TryGetArrayField(Routine,Rows) || Rows->IsEmpty()) return false;
    TArray<UStaticMesh*> Meshes;
    TArray<FPropTrack> NewTracks;
    for (const auto& Element:*Rows) {
        if (!Element.IsValid() || Element->Type!=EJson::Object) return false;
        auto Row=Element->AsObject();
        FString Name;
        const TArray<TSharedPtr<FJsonValue>>* Keys=nullptr;
        if (!Row->TryGetStringField(TEXT("mesh"),Name) || !Row->TryGetArrayField(TEXT("frames"),Keys) || Keys->Num()<2) return false;
        const FString Path=FString::Printf(TEXT("/Game/Environment/Geometry/%s.%s"),*Name,*Name);
        UStaticMesh* Mesh=LoadObject<UStaticMesh>(nullptr,*Path);
        if (!Mesh) return false;
        FPropTrack Track;
        for (const auto& Key:*Keys) {
            if (Key->Type!=EJson::Array) return false;
            const auto& V=Key->AsArray();
            if (V.Num()!=11) return false;
            for (const auto& N:V) if (N->Type!=EJson::Number || !FMath::IsFinite(N->AsNumber())) return false;
            const FVector Location(V[0]->AsNumber(),V[1]->AsNumber(),V[2]->AsNumber());
            const FQuat Rotation(V[3]->AsNumber(),V[4]->AsNumber(),V[5]->AsNumber(),V[6]->AsNumber());
            const FVector Scale(V[7]->AsNumber(),V[8]->AsNumber(),V[9]->AsNumber());
            Track.Frames.Emplace(Rotation.GetNormalized(),Location*100.,Scale);
            Track.HandWeights.Add(FMath::Clamp(static_cast<float>(V[10]->AsNumber()),0.f,1.f));
        }
        NewTracks.Add(MoveTemp(Track));
        Meshes.Add(Mesh);
    }
    Tracks=MoveTemp(NewTracks);
    for (UStaticMesh* Mesh:Meshes) {
        auto* Part=NewObject<UStaticMeshComponent>(GetOwner());
        GetOwner()->AddInstanceComponent(Part);
        Part->SetupAttachment(GetOwner()->GetRootComponent());
        Part->SetMobility(EComponentMobility::Movable);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetStaticMesh(Mesh);
        Part->SetVisibility(false);
        Part->RegisterComponent();
        Parts.Add(Part);
    }
    return true;
}

void UDerbyGagProps::Apply(USkinnedMeshComponent* Rider,double EventAlpha)
{
    if (Parts.IsEmpty() || !Rider) return;
    const FQuat Facing=GetOwner()->GetActorQuat();
    const FVector Origin=Rider->GetSocketLocation(AnchorBone);
    const FVector Hand=Rider->GetSocketLocation(TEXT("hand_R"));
    const double Alpha=FMath::Clamp(EventAlpha,0.,1.);
    for (int32 I=0;I<Parts.Num();++I) {
        const auto& Track=Tracks[I];
        const double Sample=Alpha*(Track.Frames.Num()-1);
        const int32 A=FMath::FloorToInt(Sample);
        const int32 B=FMath::Min(A+1,Track.Frames.Num()-1);
        const double T=Sample-A;
        const float Weight=FMath::Lerp(Track.HandWeights[A],Track.HandWeights[B],static_cast<float>(T));
        FTransform Local;
        Local.Blend(Track.Frames[A],Track.Frames[B],static_cast<float>(T));
        const bool Visible=Local.GetScale3D().GetMax()>.001;
        auto* Part=Parts[I].Get();
        Part->SetVisibility(Visible);
        if (Visible) {
            const FVector Position=FMath::Lerp(Origin,Hand,Weight)+Facing.RotateVector(Local.GetLocation());
            Part->SetWorldTransform(FTransform(Facing*Local.GetRotation(),Position,Local.GetScale3D()));
        }
    }
}
