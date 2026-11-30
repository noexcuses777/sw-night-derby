#include "DerbyNeckClimb.h"
#include "Components/SkinnedMeshComponent.h"
#include "Engine/SkinnedAsset.h"

namespace {
struct FSkinInfluence {uint8 Bone;float Weight,X,Y,Z;};
struct FSkinPoint {uint16 Start,Count;};
struct FSurfaceStation {float X; FSkinPoint Crest,LeftPalm,RightPalm,LeftBoot,RightBoot;};
#include "TowerSurface.inl"

struct FNeckSurface {
    FTransform Posed[UE_ARRAY_COUNT(TowerBones)];
    bool Fit(USkinnedMeshComponent* Horse){
        if(!Horse || !Horse->GetSkinnedAsset())return false;
        const auto& Ref=Horse->GetSkinnedAsset()->GetRefSkeleton();
        const auto& Local=Ref.GetRefBonePose();
        for(int I=0;I<UE_ARRAY_COUNT(TowerBones);++I){
            const int Bone=Ref.FindBoneIndex(TowerBones[I]);
            if(Bone==INDEX_NONE)return false;
            FTransform Rest=Local[Bone];
            for(int P=Ref.GetParentIndex(Bone);P!=INDEX_NONE;P=Ref.GetParentIndex(P))Rest*=Local[P];
            Posed[I]=Rest.Inverse()*Horse->GetSocketTransform(TowerBones[I],RTS_Component);
        }
        return true;
    }
    FVector Point(FSkinPoint Key) const{
        FVector Result=FVector::ZeroVector;
        for(int I=Key.Start;I<Key.Start+Key.Count;++I){
            const auto& W=Influences[I];
            Result+=Posed[W.Bone].TransformPosition(FVector(W.X,W.Y,W.Z))*W.Weight;
        }
        return Result;
    }
    FVector Sample(double X,FSkinPoint FSurfaceStation::*Contact) const{
        int I=0;
        while(I+2<UE_ARRAY_COUNT(Stations) && Stations[I+1].X<X)++I;
        const auto& A=Stations[I];const auto& B=Stations[I+1];
        return FMath::Lerp(Point(A.*Contact),Point(B.*Contact),FMath::Clamp((X-A.X)/(B.X-A.X),0.,1.));
    }
};
}

FDerbyNeckClimb SampleNeckClimb(USkinnedMeshComponent* Horse,double A,int Kind){
    FDerbyNeckClimb Run{};
    if(A<=0. || A>=1.)return Run;
    FNeckSurface Surface;
    if(!Surface.Fit(Horse))return Run;
    const auto S=[A](double Start,double End){return FMath::SmoothStep(Start,End,A);};
    // A longer act gets two reaches. At the finish the rider leans onto
    // the withers and returns in the shorter time available.
    const double Extent=Kind==2||Kind==4?39.:90.;
    const double Body=.48*S(.12,.37)+.52*S(.38,.56)-.46*S(.64,.78)-.54*S(.79,.96);
    const double Hands[2]={.55*S(.025,.20)+.45*S(.29,.46)-.50*S(.64,.76)-.50*S(.80,.94),
                           .53*S(.15,.32)+.47*S(.38,.54)-.53*S(.70,.83)-.47*S(.86,.98)};
    Run.Weight=S(.015,.18)*(1.-S(.83,.995));
    const double X=-9.+Extent*Body;
    Run.Seat=Surface.Sample(X,&FSurfaceStation::Crest);
    Run.FaceCrest=Surface.Sample(X+25.,&FSurfaceStation::Crest);
    const FVector NeckUp=Surface.Sample(X+34.,&FSurfaceStation::Crest)-Surface.Sample(X+15.,&FSurfaceStation::Crest);
    const FVector Across=Surface.Sample(X+25.,&FSurfaceStation::RightPalm)-Surface.Sample(X+25.,&FSurfaceStation::LeftPalm);
    Run.Outward=FVector::CrossProduct(NeckUp,Across).GetSafeNormal();
    Run.LeftBoot=Surface.Sample(X-2,&FSurfaceStation::LeftBoot)+FVector(0,-3.,1.);
    Run.RightBoot=Surface.Sample(X-2,&FSurfaceStation::RightBoot)+FVector(0,3.,1.);
    // The hand joint is the wrist. Four centimetres of glove extend around
    // the coat, with the fingers pointing forward along the neck.
    Run.LeftPalm=Surface.Sample(23.+Extent*Hands[0],&FSurfaceStation::LeftPalm)+FVector(-2,-2.6,3.);
    Run.RightPalm=Surface.Sample(23.+Extent*Hands[1],&FSurfaceStation::RightPalm)+FVector(-2,2.6,3.);
    for(const auto& Station:Stations){
        Run.PalmRail[0].Add(Surface.Point(Station.LeftPalm)+FVector(-2.,-2.6,3.));
        Run.PalmRail[1].Add(Surface.Point(Station.RightPalm)+FVector(-2.,2.6,3.));
    }
    return Run;
}
