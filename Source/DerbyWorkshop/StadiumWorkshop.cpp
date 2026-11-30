#include "StadiumWorkshop.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "PhysicsEngine/BodySetup.h"
#include "Serialization/JsonSerializer.h"
#include "Modules/ModuleManager.h"
#include "UObject/Package.h"
IMPLEMENT_MODULE(FDefaultModuleImpl, DerbyWorkshop)

UStaticMesh* UStadiumWorkshop::ImportParkMesh(const FString& SourceFile, const FString& PackageName)
{
    FString Text;
    TSharedPtr<FJsonObject> Data;
    if (!FFileHelper::LoadFileToString(Text,*SourceFile) ||
        !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Data) || !Data.IsValid()) return nullptr;
    FMeshDescription Desc;
    FStaticMeshAttributes Attr(Desc);
    Attr.Register();
    auto Positions=Attr.GetVertexPositions();
    auto UVs=Attr.GetVertexInstanceUVs();
    UVs.SetNumChannels(1);
    auto Slots=Attr.GetPolygonGroupMaterialSlotNames();
    TArray<FPolygonGroupID> Groups;
    TArray<FStaticMaterial> Materials;
    const TArray<TSharedPtr<FJsonValue>>* MaterialRows=nullptr;
    const TArray<TSharedPtr<FJsonValue>>* Faces=nullptr;
    if (!Data->TryGetArrayField(TEXT("materials"),MaterialRows) || MaterialRows->IsEmpty() ||
        !Data->TryGetArrayField(TEXT("faces"),Faces) || Faces->IsEmpty()) return nullptr;
    for (const auto& Value:*MaterialRows) {
        const FString Slot=Value->AsString();
        const FString MaterialPath=FString::Printf(TEXT("/Game/Environment/Materials/M_%s.M_%s"),*Slot,*Slot);
        auto* Mat=LoadObject<UMaterialInterface>(nullptr,*MaterialPath);
        if (!Mat) return nullptr;
        const FPolygonGroupID Group=Desc.CreatePolygonGroup();
        Groups.Add(Group); Slots[Group]=FName(*Slot);
        Materials.Add(FStaticMaterial(Mat,FName(*Slot)));
    }
    for (const auto& Value:*Faces) {
        if (Value->Type!=EJson::Array) return nullptr;
        const auto& Face=Value->AsArray();
        if (Face.Num()<4 || Face[0]->Type!=EJson::Number) return nullptr;
        const int Index=(int)Face[0]->AsNumber();
        if (!Groups.IsValidIndex(Index)) return nullptr;
        TArray<FVertexInstanceID> Corners;
        // Source faces run counterclockwise viewed from outside; UE uses clockwise front faces.
        for (int I=Face.Num()-1;I>=1;--I) {
            if (Face[I]->Type!=EJson::Array) return nullptr;
            const auto& V=Face[I]->AsArray();
            if (V.Num()!=5) return nullptr;
            for (const auto& Item:V)
                if (Item->Type!=EJson::Number || !FMath::IsFinite(Item->AsNumber())) return nullptr;
            const auto Vertex=Desc.CreateVertex();
            Positions[Vertex]=FVector3f(V[0]->AsNumber()*100,V[1]->AsNumber()*100,V[2]->AsNumber()*100);
            const auto Corner=Desc.CreateVertexInstance(Vertex);
            UVs.Set(Corner,0,FVector2f(V[3]->AsNumber(),V[4]->AsNumber())); Corners.Add(Corner);
        }
        Desc.CreatePolygon(Groups[Index],Corners);
    }
    const FString Name=FPackageName::GetLongPackageAssetName(PackageName);
    UPackage* Package=CreatePackage(*PackageName);
    UStaticMesh* Mesh=FindObject<UStaticMesh>(Package,*Name);
    if (!Mesh && FPackageName::DoesPackageExist(PackageName)) {
        Mesh=LoadObject<UStaticMesh>(nullptr,*(PackageName+TEXT(".")+Name));
        if (!Mesh) return nullptr;
    }
    const bool bNew=!Mesh;
    if (bNew) Mesh=NewObject<UStaticMesh>(Package,*Name,RF_Public|RF_Standalone|RF_Transactional);
    Mesh->Modify();
    Mesh->SetNumSourceModels(1);
    Mesh->GetStaticMaterials()=MoveTemp(Materials);
    Mesh->CreateMeshDescription(0,MoveTemp(Desc));
    Mesh->CommitMeshDescription(0);
    auto& Build=Mesh->GetSourceModel(0).BuildSettings;
    Build.bRecomputeNormals=true; Build.bRecomputeTangents=true;
    Build.bGenerateLightmapUVs=false;
    Mesh->Build(false);
    Mesh->CreateBodySetup();
    Mesh->GetBodySetup()->CollisionTraceFlag=CTF_UseComplexAsSimple;
    if (bNew) FAssetRegistryModule::AssetCreated(Mesh);
    Mesh->PostEditChange(); Mesh->MarkPackageDirty();
    return Mesh;
}
