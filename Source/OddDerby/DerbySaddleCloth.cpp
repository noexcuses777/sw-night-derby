#include "DerbySaddleCloth.h"
#include "Components/SkinnedMeshComponent.h"
#include "Engine/SkinnedAsset.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

namespace {
constexpr int32 Drapes=3,ClipCount=2,Phases=64,PanelVertices=330;
const TArray<uint8>& DrapeFrames(){
    static TArray<uint8> Bank;
    if(Bank.IsEmpty()){
        const FString File=FPaths::ProjectContentDir()/TEXT("Data/animal_saddles.bin");
        FFileHelper::LoadFileToArray(Bank,*File);
        if(Bank.Num()!=4+Drapes*ClipCount*Phases*PanelVertices*3*sizeof(int16)||
           FMemory::Memcmp(Bank.GetData(),"SDC1",4)!=0)Bank.Reset();
    }
    return Bank;
}
struct FClothKey {
    const int16 *A,*B;double Blend;
    FVector At(int I) const{
        const int K=3*I;
        return FVector(FMath::Lerp(double(A[K]),double(B[K]),Blend),
                       FMath::Lerp(double(A[K+1]),double(B[K+1]),Blend),
                       FMath::Lerp(double(A[K+2]),double(B[K+2]),Blend))*.1;
    }
};
FClothKey SampleDrape(const int16* Data,int Animal,int Clip,double Phase){
    const double Position=FMath::Frac(Phase)*Phases;
    const int Frame=FMath::FloorToInt(Position);
    const int16* Cycle=Data+(Animal*ClipCount+Clip)*Phases*PanelVertices*3;
    return {Cycle+Frame*PanelVertices*3,Cycle+((Frame+1)%Phases)*PanelVertices*3,FMath::Frac(Position)};
}
}
bool UDerbySaddleCloth::Fit(int32 Type)
{
    static const TCHAR* Types[] = {TEXT("Horse"),TEXT("Horse"),TEXT("Horse"),TEXT("Limo"),
        TEXT("EquinePad"),TEXT("EquinePad"),TEXT("Horse"),TEXT("ParadeBody"),
        TEXT("Horse"),TEXT("Pony"),TEXT("EquinePad"),TEXT("DrumBody"),TEXT("Pony"),TEXT("Horse"),TEXT("Pony")};
    if(Type<0||Type>=UE_ARRAY_COUNT(Types))return false;
    static TSharedPtr<FJsonObject> Layout;
    if(!Layout){
        FString Json;
        if(!FFileHelper::LoadFileToString(Json,*(FPaths::ProjectContentDir()/TEXT("Data/saddle_cloths.json"))) ||
           !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Layout) || !Layout)return false;
    }
    Columns=Layout->GetIntegerField(TEXT("across"))+1;Rows=Layout->GetIntegerField(TEXT("down"))+1;
    const auto& Data=Layout->GetObjectField(TEXT("shapes"))->GetArrayField(Types[Type]);
    if(Columns<2||Rows<2||Data.Num()!=2*Rows*Columns)return false;
    for(const auto& V:Data){
        const auto& P=V->AsArray();if(P.Num()!=3)return false;
        Points.Emplace(P[0]->AsNumber(),P[1]->AsNumber(),P[2]->AsNumber());
        Centre+=Points.Last();
    }
    if(Type==8){
        // Project the two numbers onto the outside faces of the red pods.
        // These cross sections are shared with make_derby_tack.fairing;
        // the 6 mm piping clearance follows the embossed side stripe.
        constexpr double SectionX[]={-31.,-5.,13.,27.5};
        constexpr double RadiusY[]={11.,14.1,13.,9.6};
        constexpr double RadiusZ[]={12.9,16.2,14.3,10.2};
        constexpr double Height[]={9.5,10.,9.3,7.3};
        Centre=FVector::ZeroVector;
        for(int Side=0;Side<2;++Side)for(int V=0;V<Rows;++V)for(int U=0;U<Columns;++U){
            const double Sign=Side?1.:-1.;
            const double X=-5.+Sign*(double(U)/(Columns-1)-.5)*44.;
            int K=0;while(K<2 && X>SectionX[K+1])++K;
            const double T=(X-SectionX[K])/(SectionX[K+1]-SectionX[K]);
            const double YRadius=FMath::Lerp(RadiusY[K],RadiusY[K+1],T);
            const double ZRadius=FMath::Lerp(RadiusZ[K],RadiusZ[K+1],T);
            const double Across=(.5-double(V)/(Rows-1))*21.;
            const double Y=YRadius*FMath::Sqrt(1.-FMath::Square(Across/ZRadius))+.72;
            const FVector P(X,Sign*(40.+Y),FMath::Lerp(Height[K],Height[K+1],T)+Across);
            Points[(Side*Rows+V)*Columns+U]=P;Centre+=P;
        }
    }
    Centre/=Points.Num();
    AnimalIndex=Type==4?0:Type==5?1:Type==10?2:INDEX_NONE;
    if(AnimalIndex!=INDEX_NONE){
        const auto& Bank=DrapeFrames();if(Bank.IsEmpty()||Points.Num()!=PanelVertices)return false;
        const auto First=SampleDrape(reinterpret_cast<const int16*>(Bank.GetData()+4),AnimalIndex,0,0.);
        Centre=FVector::ZeroVector;
        for(int I=0;I<Points.Num();++I){Points[I]=First.At(I);Centre+=Points[I];}
        Centre/=Points.Num();
    }
    for(int Side=0;Side<2;++Side){
        auto Index=[&](int U,int V){return Side*Rows*Columns+FMath::Clamp(V,0,Rows-1)*Columns+FMath::Clamp(U,0,Columns-1);};
        for(int V=0;V<Rows;++V)for(int U=0;U<Columns;++U){
            const FVector Right=(Points[Index(U+1,V)]-Points[Index(U-1,V)]).GetSafeNormal();
            const FVector Down=Points[Index(U,V+1)]-Points[Index(U,V-1)];
            Normals.Add(FVector::CrossProduct(Right,Down).GetSafeNormal());
            Tangents.Emplace(Right,false);
            if(U+1<Columns && V+1<Rows){
                const int A=Index(U,V),B=A+1,C=A+Columns,D=C+1;
                Indices.Append({A,D,B,A,C,D});
            }
        }
    }
    // Share the printed texture between runners. The existing lit, rough coat shader
    // supplies a fine surface normal under the woven fabric and the pigment.
    static TWeakObjectPtr<UTexture2D> Atlases[2];
    auto& Atlas=Atlases[AnimalIndex!=INDEX_NONE?1:0];
    const TCHAR* Image=AnimalIndex!=INDEX_NONE?TEXT("Data/FittedSaddleNumbers.png"):TEXT("Data/SaddleNumbers.png");
    if(!Atlas.IsValid())Atlas=FImageUtils::ImportFileAsTexture2D(FPaths::ProjectContentDir()/Image);
    auto* Parent=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Characters/RigLab/Materials/M_Rig_00.M_Rig_00"));
    if(!Atlas.IsValid()||!Parent)return false;
    auto* Fabric=UMaterialInstanceDynamic::Create(Parent,this);
    Fabric->SetTextureParameterValue(TEXT("CoatMap"),Atlas.Get());SetMaterial(0,Fabric);
    SetCollisionEnabled(ECollisionEnabled::NoCollision);SetCanEverAffectNavigation(false);SetCastShadow(false);
    AssignNumber(Type+1);return true;
}

FVector UDerbySaddleCloth::CentreWorld(const FVector* Viewer) const
{
    const FTransform& World=GetComponentTransform();
    if(!Viewer || Points.Num()!=2*Rows*Columns || Columns<2 || Rows<2)return World.TransformPosition(Centre);
    // On the quilted saddles the printed patch sits lower than the middle of the fabric.
    const double Row=(Rows-1)*(AnimalIndex==INDEX_NONE?.5:158.5/256.);
    const int R=FMath::FloorToInt(Row),C=Columns/2;
    const auto PanelCentre=[&](int Side){
        const int I=Side*Rows*Columns+R*Columns+C;
        return World.TransformPosition(FMath::Lerp(Points[I],Points[I+Columns],FMath::Frac(Row)));
    };
    const FVector A=PanelCentre(0),B=PanelCentre(1);
    return FVector::DistSquared(*Viewer,A)<FVector::DistSquared(*Viewer,B)?A:B;
}

void UDerbySaddleCloth::AssignNumber(int32 Number)
{
    Number=FMath::Clamp(Number,1,15);if(Number==PrintedNumber||Points.IsEmpty())return;
    const int Tile=Number-1;
    TArray<FVector2D> UV;UV.Reserve(Points.Num());
    for(int Side=0;Side<2;++Side)for(int V=0;V<Rows;++V)for(int U=0;U<Columns;++U){
        const double X=(.5+(383.*U)/(Columns-1))/384.;
        const double Y=(.5+(255.*V)/(Rows-1))/256.;
        UV.Emplace(((Tile%4)+X)/4.,((Tile/4)+Y)/4.);
    }
    CreateMeshSection_LinearColor(0,Points,Indices,Normals,UV,TArray<FLinearColor>(),Tangents,false);
    PrintedNumber=Number;
}

void UDerbySaddleCloth::MountOnSkin(USkinnedMeshComponent* Skin)
{
    const FName Saddle(TEXT("prop_saddle"));
    if(GetAttachParent()==Skin)return;
    const int Bone=Skin->GetBoneIndex(Saddle);if(Bone==INDEX_NONE || !Skin->GetSkinnedAsset())return;
    if(!bCalibrated){
        const FReferenceSkeleton& Ref=Skin->GetSkinnedAsset()->GetRefSkeleton();
        const auto& Poses=Ref.GetRefBonePose();FTransform Rest=Poses[Bone];
        for(int I=Ref.GetParentIndex(Bone);I!=INDEX_NONE;I=Ref.GetParentIndex(I))Rest*=Poses[I];
        InverseRest=Rest.Inverse();bCalibrated=true;
    }
    AttachToComponent(Skin,FAttachmentTransformRules::KeepRelativeTransform,Saddle);
    SetRelativeTransform(InverseRest);
}

void UDerbySaddleCloth::Drape(double Idle,double Run,double Blend)
{
    if(AnimalIndex==INDEX_NONE||PrintedNumber==0)return;
    if(FMath::IsNearlyEqual(PreviousBlend,Blend) &&
       (Blend>=1. || FMath::IsNearlyEqual(PreviousIdle,Idle)) &&
       (Blend<=0. || FMath::IsNearlyEqual(PreviousRun,Run)))return;
    PreviousIdle=Idle;PreviousRun=Run;PreviousBlend=Blend;
    const auto* Data=reinterpret_cast<const int16*>(DrapeFrames().GetData()+4);
    const auto IdlePose=SampleDrape(Data,AnimalIndex,0,Idle);
    const auto RunPose=SampleDrape(Data,AnimalIndex,1,Run);
    Centre=FVector::ZeroVector;
    for(int I=0;I<Points.Num();++I){
        Points[I]=Blend>=1.?RunPose.At(I):Blend<=0.?IdlePose.At(I):FMath::Lerp(IdlePose.At(I),RunPose.At(I),Blend);
        Centre+=Points[I];
    }
    Centre/=Points.Num();
    for(int Side=0;Side<2;++Side)for(int J=0;J<Rows;++J)for(int I=0;I<Columns;++I){
        const int K=Side*Rows*Columns+J*Columns+I;
        const FVector Right=(Points[K+(I+1<Columns)]-Points[K-(I>0)]).GetSafeNormal();
        const FVector Down=Points[K+(J+1<Rows?Columns:0)]-Points[K-(J>0?Columns:0)];
        Normals[K]=FVector::CrossProduct(Right,Down).GetSafeNormal();Tangents[K]=FProcMeshTangent(Right,false);
    }
    // Keep the GPU section and indices. Only the 330 woven surface samples
    // change; body skinning, ray tracing, mesh rebuilding and collision are unnecessary.
    UpdateMeshSection_LinearColor(0,Points,Normals,TArray<FVector2D>(),TArray<FLinearColor>(),Tangents);
}
