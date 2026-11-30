#include "DerbyCarrotProp.h"
#include "Components/SkinnedMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"

namespace
{
constexpr double RodCm=112.0, CordCm=48.0, VegetableCm=23.5, Bite=.46;

void Segment(UStaticMeshComponent* Mesh, const FVector& Start, const FVector& End, double Length)
{
    const FVector Line=End-Start;
    Mesh->SetWorldTransform(FTransform(Line.Rotation().Quaternion(), Start, FVector(Line.Size()/Length,1.,1.)));
}
}

bool UDerbyCarrotProp::Bind()
{
    if (Carrot) return true;
    const TCHAR* Names[]={TEXT("CarrotRod"),TEXT("CarrotCord"),TEXT("CarrotRoot")};
    UStaticMesh* Meshes[3];
    for(int I=0;I<3;++I){
        const FString Path=FString::Printf(TEXT("/Game/Environment/Geometry/%s.%s"),Names[I],Names[I]);
        Meshes[I]=LoadObject<UStaticMesh>(nullptr,*Path);
        if(!Meshes[I]) return false;
    }
    TObjectPtr<UStaticMeshComponent>* Parts[]={&Rod,&Cord,&Carrot};
    AActor* Owner=GetOwner();
    for(int I=0;I<3;++I){
        auto* Piece=NewObject<UStaticMeshComponent>(Owner,FName(Names[I]));
        Piece->SetupAttachment(Owner->GetRootComponent());
        Piece->SetMobility(EComponentMobility::Movable);
        Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Piece->SetGenerateOverlapEvents(false);
        Piece->SetCanEverAffectNavigation(false);
        Piece->SetStaticMesh(Meshes[I]);
        Piece->SetVisibility(false);
        Owner->AddInstanceComponent(Piece);
        Piece->RegisterComponent();
        *Parts[I]=Piece;
    }
    return true;
}

void UDerbyCarrotProp::Apply(double Alpha, USkinnedMeshComponent* Horse, USkinnedMeshComponent* Rider)
{
    if(!Rod || !Horse || !Rider) return;
    const bool Valid=Horse->DoesSocketExist(TEXT("PhotoNose")) && Rider->DoesSocketExist(TEXT("hand_R"));
    Rod->SetVisibility(Valid);Cord->SetVisibility(Valid);
    if(!Valid){Carrot->SetVisibility(false);return;}
    const FVector Forward=GetOwner()->GetActorForwardVector();
    const FVector Up=GetOwner()->GetActorUpVector();
    FVector Right=GetOwner()->GetActorRightVector();
    const FVector ShoulderSpan=Rider->GetSocketLocation(TEXT("arm_R"))-Rider->GetSocketLocation(TEXT("arm_L"));
    if(FVector::DotProduct(Right,ShoulderSpan)<0)Right=-Right;
    const FVector Hand=Rider->GetSocketLocation(TEXT("hand_R"));
    const FVector Nose=Horse->GetSocketLocation(TEXT("PhotoNose"));
    const FVector HeadAxis=(Nose-Horse->GetSocketLocation(TEXT("Horse_Head"))).GetSafeNormal();
    const FVector EarSpan=Horse->GetSocketLocation(TEXT("Horse_ear_R"))-Horse->GetSocketLocation(TEXT("Horse_ear_L"));
    const FVector HeadSide=(EarSpan-HeadAxis*FVector::DotProduct(EarSpan,HeadAxis)).GetSafeNormal();
    FVector FaceUp=FVector::CrossProduct(HeadSide,HeadAxis).GetSafeNormal();
    if(FVector::DotProduct(FaceUp,Up)<0.)FaceUp=-FaceUp;
    const FVector Lip=Nose-HeadAxis*.23+HeadSide*3.39-FaceUp*5.24;
    const FVector BiteAxis=(-Forward*.83+Right*.03-Up*.55).GetSafeNormal();
    const FVector ParkAxis=(-Forward*.16-Right*.05-Up*.99).GetSafeNormal();
    const bool Consumed=Alpha<=-2.;
    const double T=Consumed?1.:FMath::Clamp(Alpha,0.,1.);
    const double Offer=FMath::SmoothStep(.04,.405,T)*(1.-FMath::SmoothStep(.53,.89,T));
    const FVector Park=Hand+Forward*70.+Right*25.-Up*13.;
    const FVector BiteCrown=Lip-BiteAxis*VegetableCm;
    const double Standoff=1.-FMath::SmoothStep(.25,Bite,T);
    const FVector Knot=FMath::Lerp(Park,BiteCrown+(Forward*11.5+Up*2.5)*Standoff,Offer);
    const FVector Span=Knot-Hand;
    const FVector Direct=Span.GetSafeNormal();
    const double Distance=FMath::Clamp(Span.Size(),RodCm-CordCm+.1,RodCm+CordCm-.1);
    const FVector Guide=Up+Right*.15;
    const FVector Branch=(Guide-Direct*FVector::DotProduct(Guide,Direct)).GetSafeNormal();
    const double Along=(RodCm*RodCm-CordCm*CordCm+Distance*Distance)/(2.*Distance);
    const FVector Tip=Hand+Direct*Along+Branch*FMath::Sqrt(FMath::Max(0.,RodCm*RodCm-Along*Along));
    FVector End=Knot;
    FVector Axis=FMath::Lerp(ParkAxis,BiteAxis,Offer).GetSafeNormal();
    FVector Root=Knot;
    double Scale=1.;
    if(T>=Bite){
        const FVector Free=(Forward*.11+Right*.10-Up).GetSafeNormal();
        End=Tip+FMath::Lerp((Knot-Tip).GetSafeNormal(),Free,FMath::SmoothStep(Bite,.58,T)).GetSafeNormal()*CordCm;
        Scale=1.-FMath::SmoothStep(.50,.72,T);
        Axis=(BiteAxis+Up*.085*FMath::Sin((T-Bite)*2.*PI*13.)).GetSafeNormal();
        Root=Lip-Axis*(VegetableCm*Scale);
    }
    Segment(Rod,Hand,Tip,RodCm);
    Segment(Cord,Tip,End,CordCm);
    Carrot->SetVisibility(Scale>=.002);
    if(Scale>=.002)Carrot->SetWorldTransform(FTransform(Axis.Rotation().Quaternion(),Root,FVector(Scale)));
}
