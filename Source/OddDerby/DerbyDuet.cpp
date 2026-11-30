#include "DerbyDuet.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/Actor.h"

namespace {
#include "DerbyDuetSupport.inl"

template<typename T> T* Artwork(const TCHAR* Name){
    return LoadObject<T>(nullptr,*FString::Printf(TEXT("/Game/Characters/DuetHorse/%s.%s"),Name,Name));
}
template<typename T> T* Attach(UDerbyDuet* Rig){
    AActor* Owner=Rig->GetOwner();
    T* Part=NewObject<T>(Owner);Owner->AddInstanceComponent(Part);
    Part->SetupAttachment(Rig);Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetCanEverAffectNavigation(false);
    Part->PrimaryComponentTick.bStartWithTickEnabled=false;
    Part->RegisterComponent();Part->SetComponentTickEnabled(false);return Part;
}
double Ease(double A,double B,double T){return FMath::SmoothStep(A,B,T);}
double Window(double A,double B,double C,double D,double T){return Ease(A,B,T)*(1.-Ease(C,D,T));}
void Sample(USkeletalMeshComponent* Player,UAnimSequence* Clip,double Fraction){
    UAnimSingleNodeInstance* Node=Player->GetSingleNodeInstance();
    if(!Node || Node->GetCurrentAsset()!=Clip){Player->SetAnimation(Clip);Player->Stop();}
    Player->SetPosition(Clip->GetPlayLength()*FMath::Clamp(Fraction,0.,.9999999),false);
    Player->TickAnimation(0.f,false);Player->RefreshBoneTransforms();
}
template<SIZE_T N> double LowPoint(const double (&Points)[N][3],const FQuat& Rot,const FVector& At){
    double Z=TNumericLimits<double>::Max();
    const FVector Axis=Rot.UnrotateVector(FVector::UpVector);
    for(const auto& P:Points)Z=FMath::Min(Z,P[0]*Axis.X+P[1]*Axis.Y+P[2]*Axis.Z);
    return Z+At.Z;
}
FTransform JointSpace(const TArray<FTransform>& Local,const FReferenceSkeleton& Ref,int32 I){
    FTransform At=Local[I];
    for(int32 P=Ref.GetParentIndex(I);P!=INDEX_NONE;P=Ref.GetParentIndex(P))At*=Local[P];
    return At;
}
void TurnInMeshSpace(TArray<FTransform>& Local,const FReferenceSkeleton& Ref,int32 I,const FQuat& Delta){
    if(I==INDEX_NONE)return;
    const int32 P=Ref.GetParentIndex(I);
    const FQuat Axes=P==INDEX_NONE?FQuat::Identity:JointSpace(Local,Ref,P).GetRotation();
    Local[I].SetRotation((Axes.Inverse()*Delta*Axes*Local[I].GetRotation()).GetNormalized());
}
void CarryHandle(TArray<FTransform>& Local,const FReferenceSkeleton& Ref,bool Left,const FVector& Offset){
    const int32 Shoulder=Ref.FindBoneIndex(Left?TEXT("arm_L"):TEXT("arm_R"));
    const int32 Elbow=Ref.FindBoneIndex(Left?TEXT("forearm_L"):TEXT("forearm_R"));
    const int32 Wrist=Ref.FindBoneIndex(Left?TEXT("hand_L"):TEXT("hand_R"));
    if(Shoulder==INDEX_NONE||Elbow==INDEX_NONE||Wrist==INDEX_NONE)return;
    const FVector A=JointSpace(Local,Ref,Shoulder).GetLocation();
    const FVector B=JointSpace(Local,Ref,Elbow).GetLocation();
    const FVector C=JointSpace(Local,Ref,Wrist).GetLocation();
    const double Upper=(B-A).Size(),Lower=(C-B).Size();
    const FVector Toward=C+Offset-A,Axis=Toward.GetSafeNormal();
    const double D=FMath::Clamp(Toward.Size(),FMath::Abs(Upper-Lower)+.01,Upper+Lower-.01);
    const double Along=(Upper*Upper-Lower*Lower+D*D)/(2.*D);
    const FVector Fold=((B-A)-Axis*FVector::DotProduct(B-A,Axis)).GetSafeNormal();
    const FVector NewElbow=A+Along*Axis+FMath::Sqrt(FMath::Max(0.,Upper*Upper-Along*Along))*Fold;
    TurnInMeshSpace(Local,Ref,Shoulder,FQuat::FindBetweenNormals((B-A).GetSafeNormal(),(NewElbow-A).GetSafeNormal()));
    const FVector Reach=JointSpace(Local,Ref,Wrist).GetLocation()-NewElbow;
    TurnInMeshSpace(Local,Ref,Elbow,FQuat::FindBetweenNormals(Reach.GetSafeNormal(),(A+Axis*D-NewElbow).GetSafeNormal()));
}
}
bool UDerbyDuet::Build(){
    auto* Model=Artwork<USkeletalMesh>(TEXT("DuetRunner"));
    if(!Model)return false;
    for(const TCHAR* Name:{TEXT("DuetWait"),TEXT("DuetSprint"),TEXT("DuetFrontFall"),TEXT("DuetRearFall")}){
        auto* Clip=Artwork<UAnimSequence>(Name);if(!Clip)return false;Clips.Add(Clip);
    }
    for(int I=0;I<2;++I){
        auto* Shell=Attach<UStaticMeshComponent>(this);Shells.Add(Shell);
        auto* Mesh=Artwork<UStaticMesh>(I?TEXT("DuetRear"):TEXT("DuetFront"));
        if(!Mesh)return false;
        Shell->SetStaticMesh(Mesh);
        auto* Player=Attach<USkeletalMeshComponent>(this);Players.Add(Player);
        Player->SetSkinnedAssetAndUpdate(Model);Player->SetAnimationMode(EAnimationMode::AnimationSingleNode);
        Player->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
        Player->SetCastShadow(false);Player->SetVisibility(false);
        auto* Visible=Attach<UPoseableMeshComponent>(this);People.Add(Visible);
        Visible->SetSkinnedAssetAndUpdate(Model);
        const int Slot=Visible->GetMaterialIndex(TEXT("Silks"));
        if(Slot!=INDEX_NONE)if(auto* Shirt=Visible->CreateDynamicMaterialInstance(Slot))
            Shirt->SetVectorParameterValue(TEXT("EntrantTint"),FLinearColor::FromSRGBColor(I?FColor(243,137,42):FColor(60,192,180))*2.8f);
    }
    SaddleFigure=Attach<UStaticMeshComponent>(this);
    FigureHead=Attach<UStaticMeshComponent>(this);
    auto* Torso=Artwork<UStaticMesh>(TEXT("DuetPilot"));
    auto* Cap=Artwork<UStaticMesh>(TEXT("DuetPilotHead"));
    if(!Torso || !Cap)return false;
    SaddleFigure->SetStaticMesh(Torso);FigureHead->SetStaticMesh(Cap);
    auto* Strap=Artwork<UStaticMesh>(TEXT("DuetRein"));if(!Strap)return false;
    for(int I=0;I<2;++I){
        auto* Line=Attach<USplineMeshComponent>(this);Line->SetMobility(EComponentMobility::Movable);
        Line->SetStaticMesh(Strap);Line->SetForwardAxis(ESplineMeshAxis::X,false);Reins.Add(Line);
    }
    // Each performer carries a short webbing loop inside their own half.
    // It stays around the free glove when the two housings are thrown clear.
    for(int I=0;I<2;++I){
        auto* Loop=Attach<USplineMeshComponent>(this);
        Loop->SetStaticMesh(Strap);Loop->SetForwardAxis(ESplineMeshAxis::X,false);
        Loop->SetStartScale(FVector2D(1.35f,.55f),false);
        Loop->SetEndScale(FVector2D(1.35f,.55f),false);
        RecoveryLoops.Add(Loop);
    }
    for(UStaticMeshComponent* Part:{SaddleFigure.Get(),FigureHead.Get()}){
        const int Shirt=Part->GetMaterialIndex(TEXT("GalleryBlue"));
        if(Shirt!=INDEX_NONE)if(auto* Silk=Part->CreateDynamicMaterialInstance(Shirt))
            Silk->SetVectorParameterValue(TEXT("EntrantTint"),FLinearColor::FromSRGBColor(FColor(196,64,91))*2.5f);
    }
    Pose(0.,-1.,0,0.,false);return true;
}
void UDerbyDuet::SetRivalContext(double Side,bool FinalLap){
    RivalSide=Side>=0.?1.:-1.;
    bRivalFinalLap=FinalLap;
}
void UDerbyDuet::Pose(double Phase,double Alpha,int32 Kind,double Clock,bool Running){
    if(People.Num()!=2)return;
    const bool RunningSplit=Kind==7;
    const bool Tumble=Running && (Kind==1 || RunningSplit) && Alpha>=0. && Alpha<=1.;
    const bool Duel=Running && (Kind==5 || Kind==6) && Alpha>=0.;
    const double Nod=!Tumble && !Duel && Alpha>=0.?FMath::Square(FMath::Sin(PI*Alpha)):0.;
    const double Gait=Running?Phase:FMath::Frac(Clock*.27);
    // Matched normal poses keep the seam closed. On the corner it pulls apart
    // lengthways, with successive impacts and different axes for the two halves.
    const double Spread=Tumble?Window(.16,.37,.68,.88,Alpha):0.;
    const double Bob=(Running?2.15:.42)*FMath::Sin(4.*PI*Gait);
    for(int I=0;I<2;++I){
        const bool Rear=I==1;
        const double OperatorX=Rear?-59.:50.;
        const double Delay=Rear?(RunningSplit?.047:.032):0.;
        const double T=Tumble?FMath::Clamp((Alpha-Delay)/(1.-Delay),0.,1.):0.;
        const double Down=Tumble?Window(.15,.37,.67,.89,T):0.;
        const double Held=Tumble?Window(.065,.160,.885,.982,T):0.;
        // A light shell rocks once when its lower edge hits. Its operator
        // has already released the rail and remains supported by glove and boot.
        const double Rock=Tumble?Window(.365,.425,.425,.51,T):0.;
        const double Tilt=Down-.105*Rock;
        const double Roll=Rear?-70.:77.;
        // The rear runner lands beside the tail rail. Keep its closest end
        // within a kneeling actor's reach before either half starts rising.
        FVector Drift((Rear?-29.:73.)*Spread,(Rear?-10.:3.)*Spread,0.);
        if(RunningSplit){
            // Pull the open waist past the wearer's shoulder before tipping.
            // On pickup the actor steps to the opening while it is still on its side.
            const double Clear=Window(Rear?.052:.085,Rear?.164:.19,.790,.875,T);
            Drift.X+=(Rear?-68.:68.)*Clear;
            // The tail and dummy roll past the operator's flying boot before
            // the recovery webbing arrests them, then recoil along the grass.
            if(Rear)Drift.X-=26.*Window(.085,.145,.408,.50,T)+12.*Window(.778,.806,.824,.861,T);
        }
        // The front half catches on its nose as the rear still has forward
        // momentum. Pitch and lift it over the leading runner's planted leg;
        // settle both halves within reach before their operators pick them up.
        const double Toss=RunningSplit?Window(.155,.283,.29,.408,T):0.;
        const double Rebound=RunningSplit?Window(.341,.408,.412,.48,T):0.;
        Drift.X+=(Rear?-39.:34.)*Toss;
        if(Running && Kind>=3 && !Duel && !Tumble){
            // A missed fastening pulls the tail half behind the leader, then
            // its momentum closes the gap in two progressively smaller knocks.
            const double Miss=Window(.08,.27,.31,.43,Alpha)+.40*Window(.46,.56,.60,.69,Alpha);
            Drift.Z+=2.1*Miss;
        }
        const double StepPhase=FMath::Frac(Gait+(Rear?.52/(2.*PI):0.));
        USkeletalMeshComponent* Player=Players[I];
        UPoseableMeshComponent* Visible=People[I];
        auto& Pose=Visible->BoneSpaceTransforms;
        if(Held<.99999){Sample(Player,Clips[Running?1:0],StepPhase);Pose=Player->GetBoneSpaceTransforms();}
        if(Held>0.){
            Sample(Player,Clips[2+I],T);
            const auto& Spill=Player->GetBoneSpaceTransforms();
            if(Held>=.99999 || Pose.Num()!=Spill.Num())Pose=Spill;
            else for(int B=0;B<Pose.Num();++B)Pose[B].BlendWith(Spill[B],Held);
        }
        // Let the open end clear the runner during take-off. By touchdown
        // the component is stationary, so the load-bearing glove and heel
        // stay on their patches for the entire kneel and first step.
        const double StepToSeam=RunningSplit?Window(.115,.213,.245,.365,T):0.;
        Visible->SetRelativeLocation(FVector(OperatorX+(Rear?18.:-24.)*StepToSeam,0,0)+(Tumble?FVector::ZeroVector:Drift));
        double RockTogether=0.;
        if(Duel){
            const double Echo=Rear?.085:0.;
            const double Present=Window(.10+Echo,.32+Echo,.55+Echo,.83+Echo,Alpha);
            const double Answer=Window(.46,.60,.72,.92,Alpha);
            RockTogether=Kind==5?4.*Window(.10,.32,.55,.83,Alpha):-3.*Answer;
            const auto& Ref=Player->GetSkinnedAsset()->GetRefSkeleton();
            TurnInMeshSpace(Pose,Ref,Ref.FindBoneIndex(TEXT("neck")),
                FRotator(0.,RivalSide*(Rear?32.:44.)*Present,0.).Quaternion());
            if(bRivalFinalLap || !Rear){
                const FVector Signal=FVector(17.,RivalSide*18.,bRivalFinalLap?28.:7.)*(Kind==5?Present:Answer);
                CarryHandle(Pose,Ref,RivalSide<0.,Signal);
            }
        }
        // Both performers run under one continuous hide. Outside of the
        // crash their hands rock the assembled animal about one common axle.
        const FVector Pivot(OperatorX,0,105.);
        const double BasePitch=1.2*FMath::Cos(2.*PI*Gait)*(Running?1.:0.)+3.*Nod+RockTogether;
        const double BaseRoll=2.*FMath::Sin(2.*PI*Gait)*(Running?1.:0.);
        const FQuat Joined=FRotator(BasePitch*(1.-Held),0.,BaseRoll*(1.-Held)).Quaternion();
        double Pitch=(Rear?10.:-12.)*Tilt,Bank=Roll*Tilt;
        if(RunningSplit){
            // Nose catches turf first. The tail keeps its momentum, tips
            // over the seam and corkscrews onto its side one footfall later.
            if(Rear){
                Pitch=-141.*Window(.149,.300,.312,.46,T)-28.*Down+12.*Rebound;
                Bank=-110.*Tilt+19.*Toss+10.*Rebound;
            }else{
                Pitch-=73.*Toss-15.*Rebound;
                Bank=86.*Tilt+19.*Toss-12.*Rebound;
            }
        }
        const FQuat Separately=FRotator(Pitch,(Rear?-15.:11.)*Spread,Bank).Quaternion();
        const FQuat Q=Separately*Joined;
        // A common axle during running avoids opening a gap on every footfall.
        FVector At=FVector(0,0,105.)-Joined.RotateVector(FVector(0,0,105.))+FVector(0,0,Bob*(1.-Held));
        At=Pivot+Separately.RotateVector(At-Pivot)+Drift;
        // The top-heavy back piece rolls around its outside sill. Its centre
        // moves as it turns, keeping the stitched figure inside the fall lane.
        At.Y+=(Rear?(RunningSplit?90.:-8.):8.)*Down;
        // The upper figure is a stuffed silk jockey stitched to the back.
        // Its waistband arrests the flop, before the lightweight shell rebounds.
        const FVector Belt(-40.,0.,194.);
        const FQuat Flex=FRotator(Rear?(-24.*Toss+14.*Rebound+2.8*FMath::Sin(4.*PI*Gait)*(1.-Held)):0.,
                                  0.,Rear?15.*Toss-8.*Rebound:0.).Quaternion();
        const FQuat FigureRot=Q*Flex;
        const FVector FigureOffset=Q.RotateVector(Belt-Flex.RotateVector(Belt));
        double Lowest=Rear?LowPoint(RearSupport,Q,At):LowPoint(FrontSupport,Q,At);
        if(Rear)Lowest=FMath::Min(Lowest,LowPoint(PilotSupport,FigureRot,At+FigureOffset));
        const double SetDown=Tumble?Window(.095,.37,.68,.89,T):0.;
        At.Z+=SetDown*(.55-Lowest);
        if(RunningSplit)
            At.Z+=FMath::Max(0.,.55-(Lowest+SetDown*(.55-Lowest)))+
                  (Rear?51.:7.)*Toss+(Rear?10.:3.)*Rebound;
        Shells[I]->SetRelativeLocationAndRotation(At,Q);
        if(Rear){
            SaddleFigure->SetRelativeLocationAndRotation(At+FigureOffset,FigureRot);
            FigureHead->SetRelativeLocationAndRotation(At+FigureOffset,FigureRot);
        }
        USplineMeshComponent* Loop=RecoveryLoops[I];
        Loop->SetVisibility(Tumble && T>.072 && T<.947);
        if(Tumble && T>.072 && T<.947){
            const auto& Ref=Player->GetSkinnedAsset()->GetRefSkeleton();
            // First pull the soft loop toward the ribs with a bent elbow.
            // The other hand remains on the turf until the front heel takes
            // the load. Both hands transfer to the hard rails as they arrive.
            const bool PullLeft=Rear;
            const FVector Anchor=At+Q.RotateVector(FVector(OperatorX+(Rear?19.:-16.),
                                                         Rear?28.6:-28.6,113.));
            const FVector Base=Visible->GetRelativeLocation();
            const FName PullWrist=PullLeft?TEXT("hand_L"):TEXT("hand_R");
            const int32 PullIndex=Ref.FindBoneIndex(PullWrist);
            if(PullIndex!=INDEX_NONE){
                const double Haul=Window(.48,.595,.665,.795,T);
                const FVector Pull=FVector(Rear?-17.:17.,Rear?9.:-9.,17.)*Haul;
                CarryHandle(Pose,Ref,PullLeft,Pull);
                for(bool Left:{false,true}){
                    const double Weight=Window(Left==PullLeft?.744:.766,.863,.905,.947,T);
                    if(Weight<=0.)continue;
                    const int32 Wrist=Ref.FindBoneIndex(Left?TEXT("hand_L"):TEXT("hand_R"));
                    if(Wrist==INDEX_NONE)continue;
                    const FVector Rail(OperatorX+3.5,(Left?-28.6:28.6),113.);
                    const FVector Desired=At+Q.RotateVector(Rail)-Base;
                    const FVector Current=JointSpace(Pose,Ref,Wrist).GetLocation();
                    CarryHandle(Pose,Ref,Left,(Desired-Current)*Weight);
                }
                const FVector Glove=Base+JointSpace(Pose,Ref,PullIndex).GetLocation();
                const FVector Span=Glove-Anchor;
                const double Sag=FMath::Min3(30.,.8*FMath::Min(Anchor.Z,Glove.Z),
                                                FMath::Max(1.,(180.-Span.Size())*.35));
                const FVector Bend(0.,(Rear?-4.:4.)*(1.-Haul),-Sag);
                Loop->SetStartAndEnd(Anchor,Span+Bend,Glove,Span-Bend,true);
            }
        }
        Visible->MarkRefreshTransformDirty();Visible->RefreshBoneTransforms(nullptr);
    }
    const double Loose=Tumble?Window(.135,.252,.775,.91,Alpha):0.;
    for(int I=0;I<Reins.Num();++I){
        const double Side=I?1.:-1.;
        const FVector Bit=Shells[0]->GetRelativeTransform().TransformPosition(FVector(155.,Side*10.5,195.));
        const FVector Mitt=SaddleFigure->GetRelativeTransform().TransformPosition(FVector(36.,Side*11.7,223.));
        FVector Hanging=Bit+FVector(-26.,Side*19.,-112.);
        Hanging.Z=FMath::Max(3.,Hanging.Z);
        const FVector End=FMath::Lerp(Mitt,Hanging,Loose),Span=End-Bit;
        const FVector Sag(0.,Side*(7.+6.*Loose),-20.-18.*Loose);
        Reins[I]->SetStartAndEnd(Bit,Span+Sag,End,Span-Sag,true);
    }
}
void UDerbyDuet::SetInside(bool Inside){
    if(People.IsEmpty())return;
    if(FigureHead)FigureHead->SetVisibility(!Inside);
}
USceneComponent* UDerbyDuet::RearShell()const{return Shells.IsValidIndex(1)?Shells[1].Get():nullptr;}
FVector UDerbyDuet::Nose()const{return Shells.IsEmpty()?GetComponentLocation():Shells[0]->GetComponentTransform().TransformPosition(FVector(CostumeTip[0],CostumeTip[1],CostumeTip[2]));}
FVector UDerbyDuet::Eye()const{
    if(!FigureHead)return GetComponentLocation();
    FVector View=FigureHead->GetComponentTransform().TransformPosition(FVector(24.,6.,247.));
    View.Z=FMath::Max(View.Z,GetComponentLocation().Z+66.);
    return View;
}
FVector UDerbyDuet::Foot(int32 I)const{
    if(People.Num()!=2)return GetComponentLocation();
    return People[I<2?0:1]->GetSocketLocation((I==1 || I==2)?TEXT("foot_L"):TEXT("foot_R"));
}
