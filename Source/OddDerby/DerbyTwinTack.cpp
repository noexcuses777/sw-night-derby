#include "DerbyTwinTack.h"
#include "DerbyStuntTack.h"
#include "Components/SkinnedMeshComponent.h"
#include "Engine/SkinnedAsset.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace {
constexpr int Cols=11,Rows=9,Panel=Cols*Rows,Seats=2,Frames=48;
constexpr int Sections=10,Ring=6,Curves=6;

FVector At(const int16* Data,int Clip,double Phase,int Vertex){
    const double Frame=FMath::Frac(Phase)*Frames;
    const int A=FMath::FloorToInt(Frame),B=(A+1)%Frames;
    auto Read=[&](int K){
        const int16* P=Data+((Clip*Frames+K)*Seats*Panel+Vertex)*3;
        return FVector(P[0],P[1],P[2])*.1;
    };
    return FMath::Lerp(Read(A),Read(B),FMath::Frac(Frame));
}
void Section(UProceduralMeshComponent* Mesh,int Index,const TArray<FVector>& P,const TArray<int32>& Faces,
             const TArray<FVector>& N,const TArray<FVector2D>& UV){
    if(!Mesh->GetProcMeshSection(Index))
        Mesh->CreateMeshSection_LinearColor(Index,P,Faces,N,UV,{}, {},false);
    else Mesh->UpdateMeshSection_LinearColor(Index,P,N,UV,{},{});
}
}

bool UDerbyTwinTack::Fit(USkinnedMeshComponent* Front,USkinnedMeshComponent* FrontAct,
                         USkinnedMeshComponent* Rear,USkinnedMeshComponent* RearAct){
    const FString Path=FPaths::ProjectContentDir()/TEXT("Data/twin_saddles.bin");
    if(!FFileHelper::LoadFileToArray(Samples,*Path) ||
       Samples.Num()!=4+2*Frames*Seats*Panel*3*sizeof(int16) || FMemory::Memcmp(Samples.GetData(),"TS01",4))return false;
    const int Slot=Front->GetMaterialIndex(TEXT("SaddleLeather"));if(Slot==INDEX_NONE)return false;
    SetMaterial(0,Front->GetMaterial(Slot));SetMaterial(1,Front->GetMaterial(Slot));
    // The original rider mesh has full-length reins skinned to its wrists.
    // The tandem has one physical bit and a short rear safety strap.
    for(auto* Skin:{Front,FrontAct,Rear,RearAct})DerbyStuntTack::HideRiderTack(Skin);
    Irons.Add(DerbyStuntTack::Build(this,Front,false));Irons.Add(DerbyStuntTack::Build(this,Rear,false));
    SetCollisionEnabled(ECollisionEnabled::NoCollision);SetCanEverAffectNavigation(false);
    Covers.SetNum(Seats*Panel);CoverNormals.SetNum(Seats*Panel);
    for(int S=0;S<Seats;++S)for(int Y=0;Y<Rows;++Y)for(int X=0;X<Cols;++X){
        CoverUV.Emplace(double(X)/(Cols-1),double(Y)/(Rows-1));
        if(X+1<Cols && Y+1<Rows){
            int I=S*Panel+Y*Cols+X;CoverFaces.Append({I,I+1,I+Cols+1,I,I+Cols+1,I+Cols});
        }
    }
    Straps.SetNum(Curves*(Sections+1)*Ring);StrapNormals.SetNum(Straps.Num());
    for(int C=0;C<Curves;++C)for(int J=0;J<=Sections;++J)for(int K=0;K<Ring;++K){
        StrapUV.Emplace(double(J)/Sections,double(K)/Ring);
        if(J==Sections)continue;
        const int I=(C*(Sections+1)+J)*Ring+K,N=I-K+(K+1)%Ring;
        StrapFaces.Append({I,N+Ring,N,I,I+Ring,N+Ring});
    }
    return true;
}
void UDerbyTwinTack::Drape(double Idle,double Gallop,double Blend,const FVector& FrontDelta,const FVector& RearDelta){
    const auto* Data=reinterpret_cast<const int16*>(Samples.GetData()+4);
    for(int I=0;I<Covers.Num();++I){
        const FVector P=Blend>=1.?At(Data,1,Gallop,I):Blend<=0.?At(Data,0,Idle,I):
            FMath::Lerp(At(Data,0,Idle,I),At(Data,1,Gallop,I),Blend);
        Covers[I]=P+(I/Panel?RearDelta:FrontDelta);
    }
    for(int S=0;S<Seats;++S)for(int Y=0;Y<Rows;++Y)for(int X=0;X<Cols;++X){
        auto P=[&](int U,int V){return Covers[S*Panel+FMath::Clamp(V,0,Rows-1)*Cols+FMath::Clamp(U,0,Cols-1)];};
        CoverNormals[S*Panel+Y*Cols+X]=FVector::CrossProduct(P(X,Y+1)-P(X,Y-1),P(X+1,Y)-P(X-1,Y)).GetSafeNormal();
    }
    Section(this,0,Covers,CoverFaces,CoverNormals,CoverUV);
    for(int Index=0;Index<2;++Index)Irons[Index]->SetWorldTransform(SeatFrame(Index!=0));
}
FVector UDerbyTwinTack::Seat(bool Rear) const{return Covers[(Rear?Panel:0)+(Rows/2)*Cols+Cols/2];}
FTransform UDerbyTwinTack::SeatFrame(bool Rear) const{
    const int Centre=(Rear?Panel:0)+(Rows/2)*Cols+Cols/2;
    const FVector Forward=Covers[Centre+1]-Covers[Centre-1];
    const FQuat Tilt=FRotationMatrix::MakeFromXY(Forward,FVector::RightVector).ToQuat();
    return FTransform(Tilt,Covers[Centre])*GetComponentTransform();
}
FVector UDerbyTwinTack::DanceFoot(bool Rear,int Side) const{
    const int Row=Side?2:6; // FBX row order is Blender +Y, Unreal -Y.
    const int I=(Rear?Panel:0)+Row*Cols+Cols/2;
    return GetComponentTransform().TransformPosition(Covers[I]+FVector(-2.,0.,4.4));
}

void UDerbyTwinTack::Reins(USkinnedMeshComponent* Horse,USkinnedMeshComponent* Front,USkinnedMeshComponent* Rear,
                          double FrontRelease,double RearRelease,double ReleasedSide){
    auto Local=[&](USkinnedMeshComponent* S,FName Joint){return GetComponentTransform().InverseTransformPosition(S->GetSocketLocation(Joint));};
    auto Curve=[&](int Index,FVector A,FVector B,FVector Bow,double Radius){
        for(int J=0;J<=Sections;++J){
            const double T=double(J)/Sections;
            const FVector Mid=FMath::Lerp(A,B,T)+Bow*(4.*T*(1.-T));
            const FVector Along=(B-A+Bow*(4.-8.*T)).GetSafeNormal();
            FVector Wide=FVector::CrossProduct(Along,FVector::UpVector).GetSafeNormal();
            if(Wide.IsNearlyZero())Wide=FVector::RightVector;
            const FVector Other=FVector::CrossProduct(Along,Wide).GetSafeNormal();
            for(int K=0;K<Ring;++K){
                const double Angle=2.*PI*K/Ring;
                const FVector N=Wide*FMath::Cos(Angle)+Other*FMath::Sin(Angle);
                const int I=(Index*(Sections+1)+J)*Ring+K;
                StrapNormals[I]=N;Straps[I]=Mid+N*Radius;
            }
        }
    };
    auto Palm=[&](USkinnedMeshComponent* S,bool Left){
        return FMath::Lerp(Local(S,Left?TEXT("finger_L"):TEXT("finger_R")),
            Local(S,Left?TEXT("hand_L"):TEXT("hand_R")),.24);
    };
    const FVector Nose=Local(Horse,TEXT("PhotoNose")),Head=Local(Horse,TEXT("Horse_Head"));
    const FVector RingCentre=Nose+(Head-Nose).GetSafeNormal()*15.2+FVector(0,0,1.9);
    for(int Side=0;Side<2;++Side){
        const FVector Hand=Palm(Front,Side==0),BackHand=Palm(Rear,Side==0);
        const double Sign=Hand.Y>=0.?1.:-1.;
        const FVector FrontRest=Seat(false)+FVector(24.,Sign*20.,-1.);
        const bool Free=ReleasedSide==0. || Sign==ReleasedSide;
        const FVector FrontGrip=FMath::Lerp(Hand,FrontRest,Free?FrontRelease:0.);
        Curve(Side,RingCentre+FVector(0,Sign*10.5,0),FrontGrip,FVector(0.,Sign*10.,-8.),.78);
        const FVector BackRest=Seat(true)+FVector(22.,Sign*18.,3.);
        const FVector RearGrip=FMath::Lerp(BackHand,BackRest,Free?RearRelease:0.);
        // Both ends are stitched into the same rear saddle. The loop settles
        // on its pommel while the rider uses both hands for the sit-up.
        Curve(2+2*Side,Seat(true)+FVector(19.,Sign*13.,-1.),RearGrip,FVector(1.,Sign*1.8,1.),1.);
        Curve(3+2*Side,RearGrip,Seat(true)+FVector(5.,Sign*23.,-5.),FVector(-1.,Sign*1.8,1.),1.);
    }
    Section(this,1,Straps,StrapFaces,StrapNormals,StrapUV);
}
