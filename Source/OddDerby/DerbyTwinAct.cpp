#include "DerbyTwinAct.h"
#include "DerbyNeckClimb.h"
#include "DerbyStuntTack.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkinnedAsset.h"
#include "ReferenceSkeleton.h"

namespace {
struct FPerformer {
    const FReferenceSkeleton& Ref;
    TArray<FTransform>& Local;

    FTransform At(int I) const {
        FTransform T=Local[I];
        while((I=Ref.GetParentIndex(I))!=INDEX_NONE)T=T*Local[I];
        return T;
    }
    void Turn(int Joint,const FQuat& Rotation) {
        const int Parent=Ref.GetParentIndex(Joint);
        const FQuat Basis=Parent==INDEX_NONE?FQuat::Identity:At(Parent).GetRotation();
        auto& T=Local[Joint];
        T.SetRotation((Basis.Inverse()*Rotation*Basis*T.GetRotation()).GetNormalized());
    }
    void Aim(int Joint,int Child,const FVector& Direction){
        const FVector Old=(At(Child).GetTranslation()-At(Joint).GetTranslation()).GetSafeNormal();
        Turn(Joint,FQuat::FindBetweenNormals(Old,Direction.GetSafeNormal()));
    }
    void Bend(FName Joint,double Pitch,double Yaw=0.,double Roll=0.){
        const int I=Ref.FindBoneIndex(Joint);
        if(I!=INDEX_NONE)Turn(I,FRotator(Pitch,Yaw,Roll).Quaternion());
    }
    void Reach(bool Left,FVector Offset,double Blend,const FVector* HoldPoint=nullptr){
        const int H=Ref.FindBoneIndex(Left?TEXT("arm_L"):TEXT("arm_R"));
        const int K=Ref.FindBoneIndex(Left?TEXT("forearm_L"):TEXT("forearm_R"));
        const int F=Ref.FindBoneIndex(Left?TEXT("hand_L"):TEXT("hand_R"));
        if(H==INDEX_NONE||K==INDEX_NONE||F==INDEX_NONE||Blend<.001)return;
        const FVector B=At(H).GetLocation(),E=At(K).GetLocation(),Hand=At(F).GetLocation();
        const double Sign=B.Y>=0?1.:-1.;Offset.Y*=Sign;
        const FVector Target=FMath::Lerp(Hand,HoldPoint?*HoldPoint:B+Offset,Blend);
        const FVector Axis=(Target-B).GetSafeNormal();
        const double Upper=(E-B).Size(),Lower=(Hand-E).Size();
        const double D=FMath::Clamp((Target-B).Size(),FMath::Abs(Upper-Lower)+.1,Upper+Lower-.1);
        const double Along=(D*D+Upper*Upper-Lower*Lower)/(2.*D);
        const FVector Pole=E-B+FVector(-7.,18.*Sign,0.)*Blend;
        const FVector Side=(Pole-FVector::DotProduct(Pole,Axis)*Axis).GetSafeNormal();
        Aim(H,K,Along*Axis+Side*FMath::Sqrt(FMath::Max(0.,Upper*Upper-Along*Along)));
        Aim(K,F,B+D*Axis-At(K).GetLocation());
    }
    void PlaceBoot(FName Thigh,FName Shin,FName Boot,double Lift,const FVector* Goal=nullptr,const FVector* KneeDirection=nullptr){
        const int H=Ref.FindBoneIndex(Thigh),K=Ref.FindBoneIndex(Shin),F=Ref.FindBoneIndex(Boot);
        if(F==INDEX_NONE||K==INDEX_NONE||H==INDEX_NONE||Lift<=0.)return;
        const FVector Hip=At(H).GetTranslation(),Knee=At(K).GetTranslation(),Foot=At(F).GetTranslation();
        const FQuat BootRest=At(F).GetRotation();
        const double Side=Foot.Y>=0.?1.:-1.;
        const double A=(Knee-Hip).Length(),B=(Foot-Knee).Length();
        const FVector Target=Goal?FMath::Lerp(Foot,*Goal,Lift):Foot+FVector(32.,48.*Side,46.)*Lift;
        const FVector Direction=(Target-Hip).GetSafeNormal();
        const double D=FMath::Clamp((Target-Hip).Length(),FMath::Abs(A-B)+.1,A+B-.1);
        // At zero weight the pole is exactly the live gallop knee; extend the
        // boot to the outside of the horse, never through its barrel.
        const FVector Pole=KneeDirection?*KneeDirection:Knee-Hip+FVector(0.,16.*Side,4.)*Lift;
        const FVector Out=(Pole-Direction*FVector::DotProduct(Pole,Direction)).GetSafeNormal();
        const double Along=(A*A-B*B+D*D)/(2.*D);
        Aim(H,K,Direction*Along+Out*FMath::Sqrt(FMath::Max(0.,A*A-Along*Along)));
        Aim(K,F,Hip+Direction*D-At(K).GetTranslation());
        const FQuat Raised=Goal?BootRest:FRotator(12.*Lift,10.*Side*Lift,0.).Quaternion()*BootRest;
        Turn(F,Raised*At(F).GetRotation().Inverse());
    }
};
double Beat(double A,double Center){
    const double U=FMath::Clamp(1.-FMath::Abs(A-Center)/.167,0.,1.);
    return U*U*(3.-2.*U);
}
double HoldPose(double A,double Begin,double Ready,double Leave,double Done){
    return FMath::SmoothStep(Begin,Ready,A)*(1.-FMath::SmoothStep(Leave,Done,A));
}
}

bool DerbyTwinAct::Exchange(USkeletalMeshComponent* Base,UPoseableMeshComponent* Output,int Kind,double A,double Side,bool FinalLap,bool Rear){
    if(A<0. || A>1. || !Base || !Output || !Base->GetSkinnedAsset())return false;
    Output->BoneSpaceTransforms=Base->GetBoneSpaceTransforms();
    FPerformer P{Base->GetSkinnedAsset()->GetRefSkeleton(),Output->BoneSpaceTransforms};
    const int LeftHand=P.Ref.FindBoneIndex(TEXT("hand_L")),RightHand=P.Ref.FindBoneIndex(TEXT("hand_R"));
    if(LeftHand==INDEX_NONE || RightHand==INDEX_NONE)return false;
    const bool Left=(P.At(LeftHand).GetLocation().Y>P.At(RightHand).GetLocation().Y)==(Side>0.);
    const FVector Support=P.At(Left?RightHand:LeftHand).GetLocation();
    const double T=Rear?FMath::Clamp((A-.055)/.945,0.,1.):A;
    const double Notice=HoldPose(T,.02,.20,.65,.89);
    const double Act=HoldPose(T,.18,.41,.66,.88);
    const double Recover=HoldPose(T,.62,.78,.87,.99);
    const bool Reply=Kind==6;
    const double Startled=Reply?HoldPose(T,.07,.22,.29,.43):Recover;
    P.Bend(TEXT("spine"),(Reply?4.:9.)*Notice-11.*Recover,6.*Side*Notice);
    P.Bend(TEXT("chest"),4.*Startled-4.*Recover,15.*Side*Notice);
    P.Bend(TEXT("neck"),-3.*Startled,14.*Side*Notice);
    P.Bend(TEXT("head"),8.*Startled-5.*Recover,14.*Side*Notice);
    if(Rear){
        // The second seat follows the exchange a beat late. The raised
        // eyebrows are played by a distinct helmet tilt and checking glance.
        P.Bend(TEXT("head"),6.*Act,-17.*Side*Recover,9.*Side*Act);
        P.Reach(Left,FVector(16.,14.,24.),Act*.77);
    }else{
        FVector Target;
        if(Reply && FinalLap)Target=FVector(59.,11.,15.);
        else if(Reply){
            const double Accept=FMath::SmoothStep(.37,.61,T);
            Target=FMath::Lerp(FVector(3.,-10.,-7.),FVector(21.,39.,19.),Accept);
            P.Bend(TEXT("head"),-17.*HoldPose(T,.35,.47,.51,.64));
        }else if(FinalLap)Target=FVector(5.,16.,60.);
        else{
            const double Sweep=FMath::SmoothStep(.32,.61,T);
            Target=FMath::Lerp(FVector(2.,41.,21.),FVector(44.,32.,1.),Sweep);
        }
        P.Reach(Left,Target,Act);
        P.Bend(Left?TEXT("hand_L"):TEXT("hand_R"),(Reply?-6.:12.)*Act,8.*Side*Act,21.*Side*Act);
    }
    P.Reach(!Left,FVector::ZeroVector,1.,&Support);
    Output->MarkRefreshTransformDirty();Output->RefreshBoneTransforms(nullptr);
    // The free hand lets go of the strap. Its end rests by the saddle until
    // the fingers return, while the opposite hand retains the original contact.
    const FName FreeGrip=Left?TEXT("ReinGrip_L"):TEXT("ReinGrip_R");
    if(Base->DoesSocketExist(FreeGrip)){
        FTransform Rest=Base->GetSocketTransform(FreeGrip,RTS_Component);
        Rest.AddToTranslation(FVector(-2.,0.,-7.)*Act);
        Output->SetBoneTransformByName(FreeGrip,Rest,EBoneSpaces::ComponentSpace);
        Output->RefreshBoneTransforms(nullptr);
    }
    return true;
}

bool DerbyTwinAct::Spotlight(USkeletalMeshComponent* Base,UPoseableMeshComponent* Output,int Type,int Kind,double A,bool Rear){
    if(A<0. || A>1. || !Base || !Output || !Base->GetSkinnedAsset())return false;
    Output->BoneSpaceTransforms=Base->GetBoneSpaceTransforms();
    FPerformer P{Base->GetSkinnedAsset()->GetRefSkeleton(),Output->BoneSpaceTransforms};
    const double Hold=FMath::SmoothStep(.02,.22,A)*(1.-FMath::SmoothStep(.75,.98,A));
    if(Type==3 && Kind!=4){
        // The two jockeys lie back in turn on separate saddles, then sit up
        // together. Each keeps the hips and both stirrups in the sampled stride.
        const double Set=Rear?HoldPose(A,.33,.54,.69,.86):HoldPose(A,.07,.26,.41,.61);
        const double Check=Rear?HoldPose(A,.08,.19,.30,.43):HoldPose(A,.40,.51,.68,.83);
        P.Bend(TEXT("spine"),33.*Set);P.Bend(TEXT("spine1"),20.*Set);P.Bend(TEXT("chest"),11.*Set);
        P.Bend(TEXT("neck"),-13.*Set,24.*Check*(Rear?1.:-1.));
        P.Bend(TEXT("head"),-4.*Check,26.*Check*(Rear?1.:-1.));
        P.Reach(true,FVector(2.,14.,17.),Set);P.Reach(false,FVector(2.,14.,17.),Set);
    }else if(Type==6){
        // Weight stays forward, with both arms wrapping the neck. The
        // live grip solver sets the hands after the torso meets the surface.
        P.Bend(TEXT("spine"),8.*Hold);
        P.Bend(TEXT("chest"),4.*Hold);
        P.Bend(TEXT("neck"),7.*Hold);
    }else if(Kind==4){
        // A photograph catches the forward reach, or the premature salute on
        // the inside lane. The jockey recovers after the nose trips the shutter.
        const double Punch=FMath::SmoothStep(.18,.61,A)*(1.-FMath::SmoothStep(.68,.97,A));
        const bool High=(Type%3)==1;
        P.Bend(TEXT("spine"),(High?18.:-12.)*Punch);
        P.Bend(TEXT("chest"),(High?11.:-9.)*Punch,(Rear?-12.:12.)*Punch);
        P.Bend(TEXT("head"),6.*Punch,(High?-38.:14.)*Punch);
        P.Reach(High,FVector(High?8.:57.,High?14.:11.,High?59.:3.),Punch);
    }else if(Type==0){
        const double Victory=HoldPose(A,.10,.34,.51,.68),Alarm=HoldPose(A,.51,.63,.74,.93);
        P.Bend(TEXT("spine"),17.*Victory-15.*Alarm);
        P.Bend(TEXT("chest"),8.*Victory-7.*Alarm,-22.*Alarm);
        P.Bend(TEXT("head"),6.*Victory,-44.*Alarm);
        P.Reach(true,FVector(1.,16.,62.),Victory);
    }else if(Type==2 || Type==8){
        const double Clutch=HoldPose(A,.05,.21,.34,.51),Check=HoldPose(A,.31,.47,.62,.79);
        const double Signal=HoldPose(A,.53,.68,.78,.95);
        P.Bend(TEXT("spine"),-9.*Clutch-7.*Signal);
        P.Bend(TEXT("chest"),-5.*Clutch,20.*Check);
        P.Bend(TEXT("head"),-8.*Clutch,32.*Check);
        P.Reach(false,FVector(33.,15.,-27.),Clutch);
        P.Reach(true,Type==8?FVector(-11.,47.,-9.):FVector(51.,11.,7.),Signal);
    }else if(Type==4){
        // The outside hand sweeps the actual cape from horn level to overhead.
        const double Lift=FMath::SmoothStep(.12,.57,A);
        P.Reach(true,FVector(44.-31.*Lift,39.,-12.+66.*Lift),Hold);
        P.Bend(TEXT("chest"),8.*Hold,-19.*Hold);
        P.Bend(TEXT("head"),-5.*Hold,-28.*Hold);
    }else if(Type==1 || Type==10){
        const double Brace=HoldPose(A,.01,.12,.19,.31),Present=HoldPose(A,.23,.44,.66,.84);
        P.Bend(TEXT("spine"),-12.*Brace+17.*Present);
        P.Bend(TEXT("head"),6.*Present,-26.*HoldPose(A,.56,.68,.76,.91));
        P.Reach(true,FVector(9.,19.,57.),Present);P.Reach(false,FVector(13.,50.,5.),Present);
    }else if(Type==5){
        const double Left=HoldPose(A,.06,.22,.31,.48),Right=HoldPose(A,.30,.45,.54,.72);
        const double Downbeat=HoldPose(A,.61,.73,.81,.93);
        P.Reach(true,FVector(12.,24.,49.),Left);P.Reach(false,FVector(12.,24.,49.),Right);
        P.Reach(true,FVector(44.,17.,-15.),Downbeat);P.Reach(false,FVector(44.,17.,-15.),Downbeat);
        P.Bend(TEXT("chest"),-11.*Downbeat,12.*(Left-Right));
    }else if(Type==9){
        // The tiny jockey nearly grabs the next saddle, thinks better of it
        // and pulls back. The support boot remains in the near stirrup.
        P.Bend(TEXT("spine"),3.*Hold,0.,-17.*Hold);
        P.Bend(TEXT("chest"),-6.*Hold,-31.*Hold,-13.*Hold);
        P.Reach(true,FVector(21.,52.,8.),Hold);
        P.PlaceBoot(TEXT("thigh_R"),TEXT("leg_R"),TEXT("foot_R"),.68*Hold);
    }else{
        P.Bend(TEXT("chest"),13.*Hold,-26.*Hold);
        P.Bend(TEXT("head"),-2.*Hold,-32.*Hold);
        P.Reach(true,FVector(8.,24.,44.+8.*FMath::Sin(4.*PI*A)),Hold);
    }
    Output->MarkRefreshTransformDirty();Output->RefreshBoneTransforms(nullptr);
    return true;
}

void DerbyTwinAct::GripNeck(USkeletalMeshComponent* Base,UPoseableMeshComponent* Output,FDerbyNeckClimb& Climb,const FTransform& Mount){
    const auto& Space=Base->GetComponentTransform();
    const double Weight=Climb.Weight;
    const auto InRider=[&](const FVector& V){return Space.InverseTransformPosition(Mount.TransformPosition(V));};
    FPerformer P{Base->GetSkinnedAsset()->GetRefSkeleton(),Output->BoneSpaceTransforms};
    const FVector Rim=InRider(Climb.FaceCrest);
    const FVector Normal=Space.InverseTransformVectorNoScale(Mount.TransformVectorNoScale(Climb.Outward)).GetSafeNormal();
    const int Skull=P.Ref.FindBoneIndex(TEXT("head"));
    // Lift the torso away from the measured moving crest before solving
    // the arms. The face stays clear even when the neck swings towards it.
    if(Skull!=INDEX_NONE){
        for(int Iteration=0;Iteration<9;++Iteration){
            const double Gap=FVector::DotProduct(P.At(Skull).GetLocation()-Rim,Normal);
            const double Lift=FMath::Clamp((22.-Gap)*.9,0.,5.)*Weight;
            if(Lift<.025)break;
            P.Bend(TEXT("spine"),Lift*.56);P.Bend(TEXT("spine1"),Lift*.28);
            P.Bend(TEXT("chest"),Lift*.16);
        }
    }
    const int L=P.Ref.FindBoneIndex(TEXT("arm_L")),R=P.Ref.FindBoneIndex(TEXT("arm_R"));
    if(L==INDEX_NONE || R==INDEX_NONE)return;
    const bool FirstIsLeft=(P.At(L).GetLocation().Y>P.At(R).GetLocation().Y)==
        (InRider(Climb.LeftPalm).Y>InRider(Climb.RightPalm).Y);
    TArray<FVector,TInlineAllocator<16>> Coat[2];
    double ArmLength[2];
    for(int Side=0;Side<2;++Side){
        const bool Left=Side==0?FirstIsLeft:!FirstIsLeft;
        const FVector Arm=P.At(Left?L:R).GetLocation();
        const FVector Elbow=P.At(P.Ref.FindBoneIndex(Left?TEXT("forearm_L"):TEXT("forearm_R"))).GetLocation();
        const FVector Hand=P.At(P.Ref.FindBoneIndex(Left?TEXT("hand_L"):TEXT("hand_R"))).GetLocation();
        ArmLength[Side]=FVector::Dist(Arm,Elbow)+FVector::Dist(Elbow,Hand)-.8;
        for(const auto& Point:Climb.PalmRail[Side])Coat[Side].Add(InRider(Point));
    }
    // At the beginning of a climb the coat can be below even a fully
    // extended arm. Let the performer lean from the waist only as far as
    // necessary. Keep the hips planted and preserve helmet clearance.
    auto Shortfall=[&](){
        double Error=0.;
        for(int Side=0;Side<2;++Side){
            const FVector Arm=P.At((Side==0)==FirstIsLeft?L:R).GetLocation();
            const auto& Rail=Coat[Side];
            double Closest=TNumericLimits<double>::Max();
            for(int I=1;I<Rail.Num();++I)
                Closest=FMath::Min(Closest,FVector::DistSquared(Arm,FMath::ClosestPointOnSegment(Arm,Rail[I-1],Rail[I])));
            Error=FMath::Max(Error,FMath::Sqrt(Closest)-ArmLength[Side]+.12);
        }
        return Error;
    };
    const double Initial=Shortfall();
    if(Initial>.02 && Skull!=INDEX_NONE && FVector::DotProduct(P.At(Skull).GetLocation()-Rim,Normal)>28.){
        const int Spine=P.Ref.FindBoneIndex(TEXT("spine")),Middle=P.Ref.FindBoneIndex(TEXT("spine1")),Chest=P.Ref.FindBoneIndex(TEXT("chest"));
        const FQuat Before[]={P.Local[Spine].GetRotation(),P.Local[Middle].GetRotation(),P.Local[Chest].GetRotation()};
        auto Lean=[&](double Angle){
            P.Local[Spine].SetRotation(Before[0]);P.Local[Middle].SetRotation(Before[1]);P.Local[Chest].SetRotation(Before[2]);
            P.Turn(Spine,FRotator(Angle*.57,0.,0.).Quaternion());
            P.Turn(Middle,FRotator(Angle*.30,0.,0.).Quaternion());
            P.Turn(Chest,FRotator(Angle*.13,0.,0.).Quaternion());
        };
        double BestAngle=0.,BestError=Initial;
        for(const double Dir:{-1.,1.}){
            for(int Step=1;Step<=14;++Step){
                const double Angle=Dir*Step*4.;
                if(BestError<=.01 && FMath::Abs(Angle)-4.>FMath::Abs(BestAngle))break;
                Lean(Angle);
                if(FVector::DotProduct(P.At(Skull).GetLocation()-Rim,Normal)<20.)break;
                const double Miss=Shortfall();
                if(Miss<.01){
                    double Lo=FMath::Abs(Angle)-4.,Hi=FMath::Abs(Angle);
                    for(int Search=0;Search<6;++Search){
                        const double Mid=(Lo+Hi)*.5;Lean(Dir*Mid);
                        if(Shortfall()<.01)Hi=Mid;else Lo=Mid;
                    }
                    if(BestError>.01 || Hi<FMath::Abs(BestAngle)){BestAngle=Dir*Hi;BestError=0.;}
                    break;
                }
                if(Miss<BestError){BestAngle=Angle;BestError=Miss;}
            }
        }
        Lean(BestAngle*Weight);
    }
    for(int Side=0;Side<2;++Side){
        const bool Left=Side==0?FirstIsLeft:!FirstIsLeft;
        const FVector Shoulder=P.At(Left?L:R).GetLocation();
        const double Radius=ArmLength[Side];
        FVector& Mark=Side==0?Climb.LeftPalm:Climb.RightPalm;
        FVector Target=InRider(Mark);
        // As the neck pitches, the next planned handhold can travel
        // beyond the arm. Slide the palm along this side of the actual
        // coat until it meets the rider's reach sphere.
        if(FVector::DistSquared(Target,Shoulder)>Radius*Radius){
            const FVector Desired=Target;
            double Best=TNumericLimits<double>::Max();
            const auto& Rail=Coat[Side];
            for(int I=1;I<Rail.Num();++I){
                const FVector A=Rail[I-1],AB=Rail[I]-A;
                const double Length2=AB.SizeSquared();
                if(Length2<.001)continue;
                const double Axis=FVector::DotProduct(Shoulder-A,AB)/Length2;
                const double Remaining=Radius*Radius-FVector::DistSquared(A+Axis*AB,Shoulder);
                const double Span=FMath::Sqrt(FMath::Max(Remaining,0.)/Length2);
                const double Low=FMath::Clamp(Axis-Span,0.,1.),High=FMath::Clamp(Axis+Span,0.,1.);
                const FVector Point=A+FMath::Clamp(FVector::DotProduct(Desired-A,AB)/Length2,Low,High)*AB;
                const double Miss=FMath::Max(0.,FVector::Dist(Point,Shoulder)-Radius);
                const double Score=FVector::DistSquared(Desired,Point)+1.e6*Miss*Miss;
                if(Score<Best){Target=Point;Best=Score;}
            }
            Mark=Mount.InverseTransformPosition(Space.TransformPosition(Target));
        }
        P.Reach(Left,FVector::ZeroVector,Weight,&Target);
    }
    Output->MarkRefreshTransformDirty();Output->RefreshBoneTransforms(nullptr);
}

void DerbyTwinAct::SaddleStand(USkeletalMeshComponent* Base,UPoseableMeshComponent* Output,FVector FirstWorld,FVector SecondWorld,double Weight){
    if(Weight<.001 || !Base || !Output || !Base->GetSkinnedAsset())return;
    const auto& Space=Base->GetComponentTransform();
    FVector Left=Space.InverseTransformPosition(FirstWorld),Right=Space.InverseTransformPosition(SecondWorld);
    FPerformer P{Base->GetSkinnedAsset()->GetRefSkeleton(),Output->BoneSpaceTransforms};
    const int Foot=P.Ref.FindBoneIndex(TEXT("foot_L")),Other=P.Ref.FindBoneIndex(TEXT("foot_R"));
    if(Foot==INDEX_NONE || Other==INDEX_NONE)return;
    if((P.At(Foot).GetLocation().Y>P.At(Other).GetLocation().Y)!=(Left.Y>Right.Y))Swap(Left,Right);
    P.PlaceBoot(TEXT("thigh_L"),TEXT("leg_L"),TEXT("foot_L"),Weight,&Left);
    P.PlaceBoot(TEXT("thigh_R"),TEXT("leg_R"),TEXT("foot_R"),Weight,&Right);
    Output->MarkRefreshTransformDirty();Output->RefreshBoneTransforms(nullptr);
}

void DerbyTwinAct::Transfer(USkeletalMeshComponent* Base,UPoseableMeshComponent* Output,const FVector& Hip,
    const FVector (&Boots)[2],const FVector (&Hands)[2],const double (&Swing)[2],double Turn,bool KeepGesture){
    FPerformer P{Base->GetSkinnedAsset()->GetRefSkeleton(),Output->BoneSpaceTransforms};
    const int Pelvis=P.Ref.FindBoneIndex(TEXT("hip"));
    Base->AddWorldOffset(Hip-Base->GetComponentTransform().TransformPosition(P.At(Pelvis).GetLocation()));
    const FTransform& Space=Base->GetComponentTransform();
    P.Bend(TEXT("hip"),0.,-15.*Turn,-4.*Turn);
    P.Bend(TEXT("spine"),-13.*FMath::Abs(Turn),9.*Turn);
    P.Bend(TEXT("chest"),-7.*FMath::Abs(Turn),13.*Turn);
    P.Bend(TEXT("head"),3.*FMath::Abs(Turn),25.*Turn);
    // Fold from the waist toward the pair of handles until both arms can
    // reach. The two independently galloping seats move several cm relative
    // to one another; preserve real arm lengths and each load-bearing hold.
    if(!KeepGesture){
        const int Waist=P.Ref.FindBoneIndex(TEXT("spine"));
        const int Upper[2]={P.Ref.FindBoneIndex(TEXT("arm_L")),P.Ref.FindBoneIndex(TEXT("arm_R"))};
        const int Elbow[2]={P.Ref.FindBoneIndex(TEXT("forearm_L")),P.Ref.FindBoneIndex(TEXT("forearm_R"))};
        const int Wrist[2]={P.Ref.FindBoneIndex(TEXT("hand_L")),P.Ref.FindBoneIndex(TEXT("hand_R"))};
        const FVector Hold[2]={Space.InverseTransformPosition(Hands[0]),Space.InverseTransformPosition(Hands[1])};
        double Reach[2];
        for(int I=0;I<2;++I)
            Reach[I]=FVector::Dist(P.At(Upper[I]).GetLocation(),P.At(Elbow[I]).GetLocation())+
                FVector::Dist(P.At(Elbow[I]).GetLocation(),P.At(Wrist[I]).GetLocation())-.25;
        auto Error=[&](){
            double Sum=0.;
            for(int I=0;I<2;++I)
                Sum+=FMath::Square(FMath::Max(0.,FVector::Dist(P.At(Upper[I]).GetLocation(),Hold[I])-Reach[I]));
            return Sum;
        };
        // Search from the current pose, retaining the smallest waist bend
        // that puts both wrists inside reach. This is evaluated on the exact
        // stride pose so revisiting any replay time gives the same lean.
        for(const double Degrees:{10.,10.,7.,4.,2.,1.}){
            double Best=Error();
            if(Best<.001)break;
            const FQuat Before=P.Local[Waist].GetRotation();FQuat Chosen=Before;
            for(const FVector2D& Axis:{FVector2D(-1.,0.),FVector2D(1.,0.),FVector2D(0.,-1.),FVector2D(0.,1.),
                FVector2D(-.707,-.707),FVector2D(-.707,.707),FVector2D(.707,-.707),FVector2D(.707,.707)}){
                P.Local[Waist].SetRotation(Before);
                P.Turn(Waist,FRotator(Axis.X*Degrees,0.,Axis.Y*Degrees).Quaternion());
                const double Miss=Error();
                if(Miss<Best){Best=Miss;Chosen=P.Local[Waist].GetRotation();}
            }
            P.Local[Waist].SetRotation(Chosen);
        }
    }
    for(int I=0;I<2;++I){
        const double Side=I?1.:-1.;
        const FVector Foot=Space.InverseTransformPosition(Boots[I]);
        const FVector Pole=FMath::Lerp(FVector(33.,Side*27.,5.),FVector(-25.,Side*24.,57.),Swing[I]);
        P.PlaceBoot(I?TEXT("thigh_R"):TEXT("thigh_L"),I?TEXT("leg_R"):TEXT("leg_L"),I?TEXT("foot_R"):TEXT("foot_L"),1.,&Foot,&Pole);
        if(!KeepGesture){
            const FVector Wrist=Space.InverseTransformPosition(Hands[I]);
            P.Reach(I==0,FVector::ZeroVector,1.,&Wrist);
        }
    }
    Output->MarkRefreshTransformDirty();Output->RefreshBoneTransforms(nullptr);
}

void DerbyTwinAct::Dance(USkeletalMeshComponent* Base,UPoseableMeshComponent* Output,const FTransform& Seat,
    const FVector (&Ledge)[2],double A,bool Rear){
    // First mount the seat with one boot, bring the other beside it, then
    // trade three accented heel kicks. One sole stays on its leather mark.
    FPerformer P{Base->GetSkinnedAsset()->GetRefSkeleton(),Output->BoneSpaceTransforms};
    const double Lead=HoldPose(A,.03,.23,.81,.98),Follow=HoldPose(A,.16,.33,.69,.86);
    const double Deck[2]={Rear?Follow:Lead,Rear?Lead:Follow};
    const double FirstKick=FMath::Sin(PI*FMath::SmoothStep(.32,.425,A));
    const double SecondKick=FMath::Sin(PI*FMath::SmoothStep(.439,.565,A));
    const double ThirdKick=FMath::Sin(PI*FMath::SmoothStep(.575,.696,A));
    const double Accent[2]={Rear?SecondKick:FirstKick+ThirdKick,Rear?FirstKick+ThirdKick:SecondKick};
    const double Dance=HoldPose(A,.30,.35,.67,.71);
    const double Balance=(Accent[0]-Accent[1])*Dance;
    const double Size=Base->GetComponentScale().Z;
    const FVector HipJoint=P.At(P.Ref.FindBoneIndex(TEXT("hip"))).GetLocation();
    const FVector SeatedHip=Base->GetComponentTransform().TransformPosition(HipJoint);
    const double Stand=.45*Lead+.55*Follow;
    const FVector UprightHip=Seat.TransformPosition(FVector(-3.,5.5*Balance,(73.-6.*FMath::Abs(Balance))*Size));
    Base->AddWorldOffset(FMath::Lerp(SeatedHip,UprightHip,Stand)-SeatedHip);
    const auto& Space=Base->GetComponentTransform();
    P.Bend(TEXT("spine"),24.*Stand,0.,5.*Balance);
    P.Bend(TEXT("spine1"),9.*Stand);P.Bend(TEXT("chest"),3.*Stand,12.*Balance,-7.*Balance);
    P.Bend(TEXT("neck"),-18.*Stand);P.Bend(TEXT("head"),-9.*Stand,15.*Balance);
    FVector Targets[2];
    for(int I=0;I<2;++I){
        const double Sign=I?1.:-1.,Travel=Deck[I];
        const double Step=FMath::SmoothStep(.20,.78,Travel);
        const double Lift=FMath::Sin(PI*Travel);
        const double Kick=Accent[I]*Dance;
        const FVector Iron=Seat.TransformPosition(DerbyStuntTack::Ankle(false,Sign));
        const FVector Toe=FMath::Lerp(Iron,Ledge[I],Step)+Seat.TransformVectorNoScale(
            FVector(23.*Kick-8.*Lift,Sign*(9.*Kick+7.*Lift),17.*Kick+25.*Lift));
        Targets[I]=Toe;
        const FVector Goal=Space.InverseTransformPosition(Toe);
        const FVector Pole(37.,Sign*29.,13.+31.*Lift);
        P.PlaceBoot(I?TEXT("thigh_R"):TEXT("thigh_L"),I?TEXT("leg_R"):TEXT("leg_L"),
                    I?TEXT("foot_R"):TEXT("foot_L"),1.,&Goal,&Pole);
        const double Cheer=I?FMath::Max(0.,Balance):FMath::Max(0.,-Balance);
        P.Reach(I==0,FVector(12.+9.*Cheer,43.-22.*Cheer,9.+46.*Cheer),Stand);
    }
    Output->MarkRefreshTransformDirty();Output->RefreshBoneTransforms(nullptr);
#if UE_BUILD_DEVELOPMENT
    static const bool Measure=FParse::Param(FCommandLine::Get(),TEXT("FestivalActs"));
    if(Measure && Dance>.999){
        const double Left=FVector::Dist(Targets[0],Output->GetSocketLocation(TEXT("foot_L")));
        const double Right=FVector::Dist(Targets[1],Output->GetSocketLocation(TEXT("foot_R")));
        UE_LOG(LogTemp,Display,TEXT("Tandem dance rear=%d phase=%.4f boots=%.3f/%.3f kick=%.3f/%.3f cm"),Rear,A,Left,Right,Accent[0],Accent[1]);
    }
#endif
}

bool DerbyTwinAct::Pose(USkeletalMeshComponent* Base,UPoseableMeshComponent* Output,double A,bool Rear){
    if(A<=.005||A>=.995||!Base||!Output||!Base->GetSkinnedAsset())return false;
    Output->BoneSpaceTransforms=Base->GetBoneSpaceTransforms();
    FPerformer P{Base->GetSkinnedAsset()->GetRefSkeleton(),Output->BoneSpaceTransforms};
    const double Left=Beat(A,Rear?.43:.25)+Beat(A,Rear?.81:.63);
    const double Right=Beat(A,Rear?.25:.43)+Beat(A,Rear?.63:.81);
    P.PlaceBoot(TEXT("thigh_L"),TEXT("leg_L"),TEXT("foot_L"),Left);
    P.PlaceBoot(TEXT("thigh_R"),TEXT("leg_R"),TEXT("foot_R"),Right);
    // Spine and hands retain their paired gallop pose on the two saddles.
    const int Head=P.Ref.FindBoneIndex(TEXT("head"));
    const double Look=FMath::SmoothStep(.02,.16,A)*(1.-FMath::SmoothStep(.65,.93,A));
    if(Head!=INDEX_NONE)P.Turn(Head,FRotator(1.5*Look,(Rear?15.:-36.)*Look,4.*(Left-Right)).Quaternion());
    Output->MarkRefreshTransformDirty();Output->RefreshBoneTransforms(nullptr);
    return true;
}
