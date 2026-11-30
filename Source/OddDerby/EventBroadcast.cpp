#include "EventControl.h"
#include "DerbyRunner.h"
#include "DerbyGates.h"
#include "DerbyAudio.h"
#include "DerbyDuet.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkinnedMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/TextureRenderTarget2D.h"

namespace {
constexpr double IntroBeat=2.8;
const FVector Up=FVector::UpVector;
// Distance, look height and rear offset in centimetres, by costume.
struct FProfileShot {double Distance,Height,Back;};
constexpr FProfileShot Portraits[]={{700,137,116},{690,133,117},{775,146,119},{920,137,207},
    {730,130,130},{680,131,122},{960,183,134},{775,104,134},{800,146,122},
    {515,93,81},{995,196,190},{637,107,121},{660,106,114},{790,117,134},{720,104,120}};
static_assert(UE_ARRAY_COUNT(Portraits)==derby::event::MaxEntrants);

struct FActionShot {
    const derby::event::Cue* Cue=nullptr;
    bool Main=false;
    const derby::event::Cue* Partner=nullptr;
};

// Use race time and the recorded cue list so a replay or a return from a manual
// camera always joins the same edit. Hold through the follow-through; never
// insert a one-frame wide shot in the gap between two neighbouring gestures.
FActionShot ScheduledAction(const derby::event::RacePlan& Plan,double Clock){
    using derby::event::CueKind;
    FActionShot Result;
    const bool LongRace=Plan.rulesVersion>=6;
    if(LongRace){
        for(size_t I=1;I<Plan.events.size();++I){
            const auto& Invite=Plan.events[I-1];const auto& Reply=Plan.events[I];
            if(Invite.kind!=CueKind::Rival || Reply.kind!=CueKind::Response)continue;
            if(Clock<Invite.start-.65 || Clock>Reply.start+Reply.duration+.57)continue;
            const bool Handoff=Clock>=Reply.start+.12;
            return {Handoff?&Reply:&Invite,true,Handoff?&Invite:&Reply};
        }
    }
    int Signature=0,Best=-1;
    bool FirstFinale=true;
    for(const auto& Cue:Plan.events){
        const int Index=Signature;
        if(Cue.kind==CueKind::Signature)++Signature;
        if(Cue.kind==CueKind::LineBeat)continue;
        if(Cue.kind==CueKind::Finale){
            if(!FirstFinale || Clock>Plan.WinnerTime()-2.85)continue;
            FirstFinale=false;
        }
        const double Age=Clock-Cue.start;
        if(Age<(LongRace?-.70:-.30) || Age>Cue.duration+(LongRace?.52:.42))continue;
        const int Priority=Age>=0. && Age<=Cue.duration?3:Age<0.?1:LongRace?2:0;
        if(Priority<=Best)continue;
        Result.Cue=&Cue;
        // The enlarged inset periodically returns the main lens to the field.
        Result.Main=Cue.kind!=CueKind::Signature || Plan.types.size()<4 || (LongRace?Index%4!=2:Index%4<2);
        Best=Priority;
    }
    return Result;
}

// Fit the visible field in camera space. A long line and a tightly bunched
// field need different camera distances even if the outside lane is identical.
double FitDrone(const FBox& Box,const FVector& Aim,const FVector& Back,double TanHalfFov,double Aspect,double MinimumRange=920.) {
    const FRotationMatrix Rotation((-Back).Rotation());
    const FVector Right=Rotation.GetUnitAxis(EAxis::Y), CameraUp=Rotation.GetUnitAxis(EAxis::Z);
    double Range=MinimumRange;
    for(int Corner=0;Corner<8;++Corner){
        const FVector V=FVector(Corner&1?Box.Max.X:Box.Min.X,Corner&2?Box.Max.Y:Box.Min.Y,
                                Corner&4?Box.Max.Z:Box.Min.Z)-Aim;
        const double Depth=FVector::DotProduct(V,Back);
        Range=FMath::Max(Range,Depth+FMath::Abs(FVector::DotProduct(V,Right))/(TanHalfFov*.89));
        Range=FMath::Max(Range,Depth+FMath::Abs(FVector::DotProduct(V,CameraUp))*Aspect/(TanHalfFov*.79));
    }
    return Range;
}

}
bool AEventControl::FinishMarker(int32 Place,int32& Slot,FVector2D& Screen)const{
    if(Page!=EEventPage::Photo || !bPhotoHold || Clock>WinnerSeconds+.30 || Place<0 || Place>1)return false;
    const auto Finish=Plan.Ranking(Plan.Duration());if(Place>=int(Finish.size()))return false;
    Slot=Finish[Place];const auto* R=Animals[KindAt(Slot)].Get();
    return R && ProjectWorldLocationToScreen(R->NoseWorld(),Screen,false);
}
bool AEventControl::LockedFinishLens()const{
    return Page==EEventPage::Photo && LastShot==10 && Lens && FMath::Abs(Lens->GetActorLocation().X)<.05;
}
bool AEventControl::NumberPosition(int32 Slot,FVector2D& Out)const{
    const int K=KindAt(Slot);if(!Animals.IsValidIndex(K)||!Animals[K])return false;
    const FVector Viewer=Lens->GetActorLocation();
    return ProjectWorldLocationToScreen(Animals[K]->BibWorld(&Viewer),Out,false);
}
void AEventControl::PoseAndFilm(float Dt){
    if(ReadyModels!=derby::event::MaxEntrants){Lens->SetActorLocationAndRotation(FVector(-1500,1200,500),FRotator(-13,-45,0));return;}
    const bool Racing=Page==EEventPage::Race||Page==EEventPage::Photo;
    // Each recording contains roughly three seconds of motion beyond the last nose.
    const double LiveTime=Clock+(Page==EEventPage::Race?2.8*(1.-FMath::Exp(-FinishBoardTime/2.8)):0.);
    const bool Intro=Page==EEventPage::Intro,AllAtGate=Intro&&StageTime>=RaceKinds.Num()*IntroBeat;
    const bool Results=Page==EEventPage::Results;
    const int Leader=Order.IsEmpty()?0:Order[0];
    const int Show=Intro?KindAt(IntroSlot):Results?KindAt(Leader):Preview;
    const bool GateOnCamera=Page==EEventPage::Race && (CameraMode!=0 || Clock<.65);
    Gates->Sample(GateOnCamera||AllAtGate,AllAtGate?0.:Clock);
    for(int K=0;K<Animals.Num();++K){
        ADerbyRunner* R=Animals[K];int Slot=RaceKinds.IndexOfByKey(K);
        const bool Visible=(Racing||AllAtGate)?Slot!=INDEX_NONE:K==Show;
        R->SetActorHiddenInGame(!Visible);
        if(!Visible){R->FirstPerson(false);continue;}
        derby::Pose P;double Travel=0.,Gesture=-1.;int Mode=0;
        if((Racing||AllAtGate)&&Slot!=INDEX_NONE){
            P=Plan.Sample(Slot,LiveTime);Travel=Plan.TravelMetres(Slot,LiveTime);
            if(const auto* Cue=Plan.CueAt(Slot,LiveTime)){
                Gesture=Cue->Progress(LiveTime);Mode=Cue->runningSplit?7:int(Cue->kind);
                if(Cue->kind==derby::event::CueKind::Rival || Cue->kind==derby::event::CueKind::Response){
                    const bool Inviting=Cue->kind==derby::event::CueKind::Rival;
                    const auto Mate=(Cue-Plan.events.data())+(Inviting?1:-1);
                    if(Mate>=0 && size_t(Mate)<Plan.events.size()){
                        const auto& Partner=Plan.events[Mate];
                        if(Partner.kind==(Inviting?derby::event::CueKind::Response:derby::event::CueKind::Rival)){
                            const auto Other=Plan.Sample(Partner.slot,Clock);
                            const double Side=(Other.y-P.y)*FMath::Cos(P.yaw)-(Other.x-P.x)*FMath::Sin(P.yaw);
                            R->SetRivalContext(Side<0.?-1.:1.,P.distance>=derby::CourseLength);
                        }
                    }
                }
            }
        }else if(Intro){
            // Each entrant steps onto the same grass presentation mark at the starting line.
            // The following grid shot places the whole field in its assigned stalls.
            P=derby::TrackAt(-4.,0.);
            double T=FMath::Fmod(StageTime,IntroBeat)/IntroBeat;
            Gesture=.55*FMath::Sin(T*PI);
        }else{
            P=derby::TrackAt(Results?19.:24.,-2.);
            if(!Results)Gesture=.4*FMath::Max(0.,FMath::Sin(ViewClock*.62));
        }
        R->SetEventKind(Mode);R->PoseAt(P,Travel,Racing?LiveTime:ViewClock,Gesture,Racing,LastShot<0,Page==EEventPage::Photo?nullptr:Audio.Get());
        R->FirstPerson(Racing&&Page!=EEventPage::Photo&&CameraMode==2&&Slot==Target);
    }
    if(Racing&&Page==EEventPage::Race)Audio->SetRaceAmbience(Plan.Sample(Target,Clock).speed,CameraMode==2);
    Film(Dt,Leader);
}
void AEventControl::ActionView(const derby::event::Cue& Cue,bool ChooseAngle,double Aspect,FVector& Eye,FVector& Look,
                               const derby::event::Cue* Responder){
    const int Kind=KindAt(Cue.slot);
    const auto* Actor=Animals[Kind].Get();
    const auto Style=Portraits[Kind];
    const FVector F=Actor->GetActorForwardVector().GetSafeNormal2D(),S(-F.Y,F.X,0.);
    const bool Spill=Cue.kind==derby::event::CueKind::Tumble;
    const bool CostumeSpill=Spill && Kind==7 && Plan.rulesVersion>=6;
    const bool NeckJump=Kind==6 && (Cue.kind==derby::event::CueKind::Encore || Cue.kind==derby::event::CueKind::Finale ||
                                    Cue.kind==derby::event::CueKind::LineBeat);
    const bool Stand=(Kind==1 || Kind==10) && (Cue.kind==derby::event::CueKind::Encore || Cue.kind==derby::event::CueKind::Finale);
    const double ExtraHeight=NeckJump?65.:Stand?32.:Kind==0?38.:Kind==6?24.:Kind==14?16.:0.;
    Look=Actor->GetActorLocation()-F*Style.Back+Up*(Style.Height+ExtraHeight);
    if(Spill)Look+=Up*(Kind==7?34.:-12.);
    const auto* Second=Responder?Animals[KindAt(Responder->slot)].Get():nullptr;
    if(Second){
        const auto Profile=Portraits[KindAt(Responder->slot)];
        const FVector PartnerCentre=Second->GetActorLocation()-Second->GetActorForwardVector()*Profile.Back+Up*Profile.Height;
        const double Handoff=FMath::SmoothStep(Responder->start-.45,Responder->start+1.25,Clock);
        Look=FMath::Lerp(Look,PartnerCentre,.40+.20*Handoff);
    }
    double Range=Style.Distance*(NeckJump?1.44:Stand?1.43:Kind==0?1.38:Kind==14?1.16:1.08)*FMath::Max(1.,Aspect/(16./9.));
    if(ChooseAngle){
        // Compare the moving field at preparation, contact, separation, and
        // recovery. A free sightline at the edit can close a second later.
        struct FSightline {FVector Centres[derby::event::MaxEntrants],Dirs[derby::event::MaxEntrants];double Lane;};
        TArray<FSightline,TInlineAllocator<25>> Path;
        Path.SetNum(CostumeSpill?25:7);
        const double End=Responder?Responder->start+Responder->duration:Cue.start+Cue.duration;
        for(int I=0;I<Path.Num();++I){
            auto& Sample=Path[I];
            const double T=FMath::Lerp(Cue.start-.46,End+.23,double(I)/(Path.Num()-1));
            for(int Slot=0;Slot<int(Plan.types.size());++Slot){
                const auto Position=Plan.Sample(Slot,T);
                const auto Profile=Portraits[KindAt(Slot)];
                Sample.Dirs[Slot]=FVector(FMath::Cos(Position.yaw),FMath::Sin(Position.yaw),0.);
                Sample.Centres[Slot]=FVector(Position.x*100.,Position.y*100.,Profile.Height)-Sample.Dirs[Slot]*Profile.Back;
                if(Slot==Cue.slot)Sample.Lane=Position.lateral;
            }
        }
        double Best=1.e20;
        TArray<FVector,TInlineAllocator<12>> Candidates;
        if(CostumeSpill){
            // Look down from the track edge: the passing pack stays behind
            // the performers. The elevated sideline also sees their hands
            // and boots over the low rail as they kneel. Keep the normal
            // close lens and hold this same side throughout the recovery.
            const double Lane=Path[Path.Num()/2].Lane;
            const int NearSide=Lane<0.?1:-1;
            const bool AtEdge=derby::event::TurfRailOffset-FMath::Abs(Lane)<3.25;
            for(int Side:{NearSide,-NearSide}){
                if(AtEdge && Side!=NearSide)continue;
                Candidates.Emplace(.19,Side,1.41);
                Candidates.Emplace(-.28,Side,1.54);
                Candidates.Emplace(.35,Side,1.66);
            }
        }else{
            constexpr double Angles[][2]={{.19,.36},{-.43,.48},{.52,.58},{-.70,.80},{.82,.86},{-.12,1.07}};
            for(const auto& Angle:Angles)for(int Side:{1,-1})
                Candidates.Emplace(Angle[0],Side,Angle[1]+(Kind==14?.11:0.));
        }
        for(int View=0;View<Candidates.Num();++View){
            const FVector Axis=Candidates[View];
            const double Forward=Axis.X,Side=Axis.Y,Height=Axis.Z;
            double Total=0.,Worst=0.;
            for(const auto& Sample:Path){
                const FVector Along=Sample.Dirs[Cue.slot],Across(-Along.Y,Along.X,0.);
                const FVector Back=(Across*Side+Along*Forward+Up*Height).GetSafeNormal();
                const FRotationMatrix Axes((-Back).Rotation());
                const auto Right=Axes.GetUnitAxis(EAxis::Y),High=Axes.GetUnitAxis(EAxis::Z);
                double Loss=0.;
                const int Anchors=Spill?3:Responder?2:1;
                for(int Anchor=0;Anchor<Anchors;++Anchor){
                    const int Slot=Responder&&Anchor?Responder->slot:Cue.slot;
                    FVector Aim=Sample.Centres[Slot];
                    if(Spill)Aim+=Along*((Anchor-1)*91.)-Up*(CostumeSpill?67.:32.);
                    for(int Other=0;Other<int(Plan.types.size());++Other){
                        if(Other==Slot)continue;
                        const FVector Delta=Sample.Centres[Other]-Aim;
                        const double Depth=Delta.Dot(Back);
                        if(Depth<16. || Depth>Range+170.)continue;
                        const auto Size=Portraits[KindAt(Other)];
                        const double X=Delta.Dot(Right)/(68.+Size.Back*.90);
                        const double Y=Delta.Dot(High)/(36.+Size.Height*.62);
                        Loss+=FMath::Exp(-X*X-Y*Y);
                    }
                }
                Loss/=Anchors;
                const double Rail=derby::event::TurfRailOffset+Side*Sample.Lane;
                if(CostumeSpill){
                    const double RayHeight=FMath::Max(0.,Rail-.42)*Height;
                    Loss+=4.*(1.-FMath::SmoothStep(1.15,1.55,RayHeight));
                }else{
                    Loss+=(1.-FMath::SmoothStep(1.7,4.8,Rail))*(1.25-.4*Height);
                }
                Total+=Loss;Worst=FMath::Max(Worst,Loss);
            }
            const double Cost=Total/Path.Num()+.72*Worst+.022*View;
            if(Cost<Best){Best=Cost;ActionAxis=FVector(Forward,Side,Height);}
        }
    }
    const FVector Back=(S*ActionAxis.Y+F*ActionAxis.X+Up*ActionAxis.Z).GetSafeNormal();
    const FRotationMatrix Axes((-Back).Rotation());
    const FVector High=Axes.GetUnitAxis(EAxis::Z),Right=Axes.GetUnitAxis(EAxis::Y);
    const double Tx=FMath::Tan(FMath::DegreesToRadians(21.)),Ty=Tx/Aspect;
    auto Protect=[&](const FVector& Point){
        const FVector D=Point-Look;
        const double Depth=D.Dot(Back),Y=D.Dot(High);
        Range=FMath::Max(Range,Depth+FMath::Abs(Y)/(Ty*(Y>0.?(bActionMain?.70:.87):(bActionMain?.77:.88))));
        Range=FMath::Max(Range,Depth+FMath::Abs(D.Dot(Right))/(Tx*.80));
    };
    const FVector Foot=Actor->GetActorLocation();
    Protect(Foot);Protect(Foot-F*(2.*Style.Back+36.));
    Protect(Actor->NoseWorld()+Up*(Kind==6?50.:25.));
    Protect(Actor->EyeLocation()+Up*14.);
    if(Spill && Kind==7){
        if(const auto* Duet=Actor->FindComponentByClass<UDerbyDuet>()){
            TArray<USceneComponent*> Parts;
            Duet->GetChildrenComponents(true,Parts);
            for(const auto* Part:Parts){
                const auto* Shell=Cast<UStaticMeshComponent>(Part);
                if(!Shell || !Shell->IsVisible() || !Shell->GetStaticMesh())continue;
                FVector Min,Max;
                Shell->GetLocalBounds(Min,Max);
                const auto& World=Shell->GetComponentTransform();
                for(int I=0;I<8;++I)
                    Protect(World.TransformPosition(FVector(I&1?Max.X:Min.X,I&2?Max.Y:Min.Y,I&4?Max.Z:Min.Z)));
            }
            // Give the rotating rear shell its headroom before the break begins.
            Protect(Duet->GetComponentLocation()+Up*325.);
        }
    }
    if(Spill){
        Protect(Foot-F*(2.*Style.Back+105.)+S*64.);
        Protect(Foot-F*(2.*Style.Back+105.)-S*64.);
    }
    if(Second){
        const auto Profile=Portraits[KindAt(Responder->slot)];
        const FVector Root=Second->GetActorLocation(),Along=Second->GetActorForwardVector();
        Protect(Root);Protect(Root-Along*(2.*Profile.Back+32.));
        Protect(Second->NoseWorld()+Up*24.);Protect(Second->EyeLocation()+Up*28.);
    }
    // Screen-space rails protect actual animated wrists and helmets, including
    // both riders of the limousine; their reach is taller than the idle mesh.
    TInlineComponentArray<USkinnedMeshComponent*> Skins(Actor);
    static const FName HandsAndHead[]={TEXT("hand_L"),TEXT("hand_R"),TEXT("head")};
    for(const auto* Skin:Skins){
        if(!Skin->IsRegistered() || !Skin->IsVisible() || !Skin->DoesSocketExist(HandsAndHead[0]))continue;
        for(FName Bone:HandsAndHead)if(Skin->DoesSocketExist(Bone))Protect(Skin->GetSocketLocation(Bone)+Up*14.);
    }
    // Once a gesture needs more headroom, hold it through the recovery. A
    // flexing wrist or a galloping hoof must not pump the zoom on each stride.
    if(Responder)HeldActionRange=Range;
    else HeldActionRange=ChooseAngle?Range:FMath::Max(HeldActionRange,Range);
    if(bActionMain){
        Look-=Right*(HeldActionRange*.043);
    }
    const double End=Responder?Responder->start+Responder->duration:Cue.start+Cue.duration;
    const double Push=FMath::SmoothStep(Cue.start-.65,Cue.start+.62,Clock)*(1.-FMath::SmoothStep(End-.68,End+.44,Clock));
    const double Boom=HeldActionRange*(Plan.rulesVersion>=6?1.+.084*(1.-Push):1.);
    Eye=Look+Back*Boom;

}
void AEventControl::Film(float Dt,int Leader){
    int Shot=0,Subject=Preview;
    const double Distance=Order.IsEmpty()?0.:Plan.Sample(Leader,Clock).distance;
    const bool Intro=Page==EEventPage::Intro;
    if(Intro){Shot=StageTime<RaceKinds.Num()*IntroBeat?1:2;Subject=KindAt(IntroSlot);}
    if(Page==EEventPage::Results){Shot=11;Subject=KindAt(Leader);}
    if(Page==EEventPage::Photo){Shot=bPhotoHold && Clock>=WinnerSeconds+.38?12:10;Subject=KindAt(Leader);}
    if(Page==EEventPage::Race){
        Subject=KindAt(Leader);
        if(CameraMode){Shot=CameraMode==1?8:9;Subject=KindAt(Target);}
        else if(Clock<.65){Shot=2;ShotName=TEXT("출발");}
        else if(Clock>=WinnerSeconds-.32){Shot=14;}
        else if(Distance<167.){
            Shot=3;double Sweep=FMath::Clamp((Distance-7.)/153.,0.,1.)*(Order.Num()-1);
            ScanRank=FMath::Clamp(FMath::RoundToInt(Sweep),0,Order.Num()-1);Subject=KindAt(Order[ScanRank]);
        }else if(Distance<202.)Shot=4;
        else if(Distance>=Plan.RaceDistance()-176.)Shot=7;
        else if(Plan.RaceDistance()>derby::CourseLength && FMath::Abs(Distance-derby::CourseLength)<32.)Shot=13;
        else Shot=5;
    }
    // Establish the bend and the lap line before cutting in to a performer.
    // Earlier recordings keep their original first-straight editing window.
    const bool AllowAction=Shot==5 || Shot==7 || (Shot==4 && Plan.rulesVersion<6);
    const FActionShot Action=AllowAction?ScheduledAction(Plan,Clock):FActionShot{};
    const derby::event::Cue* JumpAtLine=nullptr;
    if(Shot==10){
        const int NeckSlot=RaceKinds.IndexOfByKey(6);
        if(NeckSlot!=INDEX_NONE){
            const auto* Cue=Plan.CueAt(NeckSlot,Clock);
            if(Cue && Cue->kind==derby::event::CueKind::LineBeat)JumpAtLine=Cue;
        }
    }
    const int NewSlot=Action.Cue?Action.Cue->slot:JumpAtLine?JumpAtLine->slot:INDEX_NONE;
    if(Action.Cue){
        Subject=KindAt(NewSlot);
        Shot=Action.Main?6:5;
    }
    const bool FallenPair=Shot==6 && Plan.rulesVersion>=6 && Action.Cue && Subject==7 &&
        Action.Cue->kind==derby::event::CueKind::Tumble &&
        (Plan.rulesVersion>=7 || Action.Cue->Progress(Clock)>=.23) && Action.Cue->Progress(Clock)<=.805;
    const int Partner=Action.Partner?Action.Partner->slot:INDEX_NONE;
    const bool Handoff=Partner!=INDEX_NONE && IncidentSlot==Partner && ExchangeSlot==NewSlot;
    const bool NewAction=IncidentSlot!=NewSlot || ExchangeSlot!=Partner || bActionMain!=Action.Main;
    if(NewAction || bRearReaction!=FallenPair){
        IncidentSlot=NewSlot;ExchangeSlot=Partner;bActionMain=Action.Main;
        bRearReaction=FallenPair;
        LastStrip=-1.;Strip->bCameraCutThisFrame=true;
        Refresh();
    }
    const bool Split=Shot==3;
    if(Split!=bSplit)SetSplit(Split);
    const bool PreviewChanged=Shot==0 && LastMenuKind!=Subject;
    const bool Cut=LastShot!=Shot || PreviewChanged || (Shot==6 && NewAction && !Handoff);
    LastMenuKind=Shot==0?Subject:INDEX_NONE;
    if(Cut && PlayerCameraManager)PlayerCameraManager->SetGameCameraCutThisFrame();
    auto* R=Animals[Subject].Get();FVector F=R->GetActorForwardVector().GetSafeNormal2D(),S(-F.Y,F.X,0);
    FVector N=R->GetActorLocation(),P,A=N+Up*125.;float Angle=48.;
    FVector Center=N;
    if(((Shot>=2&&Shot<=7)||Shot==13)&&RaceKinds.Num()){
        FBox Bounds(ForceInit);
        for(int K:RaceKinds){Bounds+=Animals[K]->GetActorLocation();}
        Center=Bounds.GetCenter();
    }
    switch(Shot){
    case 0:{
        const auto Style=Portraits[Subject];const double Wave=FMath::Sin(ViewClock*.18);
        Angle=50.;
        const bool BroadMenu=Page==EEventPage::Admin||Page==EEventPage::Join;
        A=N-F*Style.Back+Up*Style.Height;
        const double Scale=BroadMenu?1.18:1.02;
        P=A+(F*(Style.Distance*.42+Wave*32)-S*Style.Distance+Up*55.)*Scale;
        const FVector Right=FRotationMatrix((A-P).Rotation()).GetUnitAxis(EAxis::Y);
        const double Offset=(BroadMenu?.277:.198)*2.*(P-A).Size()*FMath::Tan(FMath::DegreesToRadians(Angle*.5));
        A-=Right*Offset;P-=Right*Offset;break;}
    case 1:{
        double T=FMath::Fmod(StageTime,IntroBeat)/IntroBeat;
        const auto Style=Portraits[Subject];A=N-F*Style.Back+Up*Style.Height;
        // Shoot across the infield: helmets and the long neck read against open turf and sky.
        P=A+F*(Style.Distance*(.39-T*.22))-S*Style.Distance+Up*48.;Angle=49.;break;}
    case 2:
        P=Center+F*1500.+S*1470.+Up*730.;A=Center+Up*122.;Angle=51.;break;
    case 3:{
        ShotName=TEXT("출발 직선");const double Sweep=FMath::Clamp((Distance-7.)/153.,0.,1.)*(Order.Num()-1);
        int L=FMath::FloorToInt(Sweep),H=FMath::Min(L+1,Order.Num()-1);
        auto Mid=FMath::Lerp(Animals[KindAt(Order[L])]->GetActorLocation(),Animals[KindAt(Order[H])]->GetActorLocation(),FMath::SmoothStep(0.,1.,Sweep-L));
        const auto Style=Portraits[Subject];A=Mid-F*80.+Up*Style.Height;P=A+S*(1050.+.27*Style.Distance)+F*160.+Up*175.;Angle=48.;
        // Fit in the actual shallow strip. Lateral gaps between lanes project
        // mostly into depth and must not count as screen-width separation.
        const FVector Back=(S+F*.13+Up*.17).GetSafeNormal();
        const FRotationMatrix Axes((-Back).Rotation());
        const FVector Right=Axes.GetUnitAxis(EAxis::Y),High=Axes.GetUnitAxis(EAxis::Z);
        const double Tan=FMath::Tan(FMath::DegreesToRadians(26.));
        const double Tx=.94*Tan,Ty=.89*Tan*StripTarget->SizeY/StripTarget->SizeX;
        double Left=1.e20,RightEdge=-1.e20,Bottom=1.e20,Top=-1.e20;
        auto Include=[&](const FVector& Point){
            const FVector V=Point-Center;
            const double X=V.Dot(Right),Y=V.Dot(High),Depth=V.Dot(Back);
            Left=FMath::Min(Left,X-Tx*Depth);RightEdge=FMath::Max(RightEdge,X+Tx*Depth);
            Bottom=FMath::Min(Bottom,Y-Ty*Depth);Top=FMath::Max(Top,Y+Ty*Depth);
        };
        for(int K:RaceKinds){
            const auto* Runner=Animals[K].Get();
            const FVector Nose=Runner->NoseWorld(),Dir=Runner->GetActorForwardVector().GetSafeNormal2D();
            const FVector Ground(Nose.X,Nose.Y,0.);
            const FVector Rear=Ground-Dir*(2.*Portraits[K].Back+75.);
            Include(Ground);Include(Rear);Include(Nose+Up*18.);Include(Runner->EyeLocation()+Up*32.);
            Include(Rear+Up*(1.5*Portraits[K].Height));
        }
        const double Range=FMath::Max3(650.,(RightEdge-Left)/(2.*Tx),(Top-Bottom)/(2.*Ty));
        FVector Look=Center+Right*((Left+RightEdge)*.5)+High*((Bottom+Top)*.5),Pos=Look+Back*Range;
        Strip->HiddenActors.Reset();Strip->TextureTarget=StripTarget;
        Strip->SetWorldLocationAndRotation(Pos,(Look-Pos).Rotation());Strip->FOVAngle=52.f;
        if(LastStrip<0||ViewClock-LastStrip>=1./28.){Strip->CaptureScene();LastStrip=ViewClock;}
        break;}
    case 4:
    case 5:
    case 13:
    case 6:{
        ShotName=Shot==13?TEXT("중간 통과"):Shot==4?TEXT("전체 대열"):TEXT("대열 추적");
        const double Station=(Distance+Plan.Sample(Order.Last(),Clock).distance)*.5;
        const double Yaw=derby::TrackAt(Station,0.).yaw;
        const FVector Along(FMath::Cos(Yaw),FMath::Sin(Yaw),0.), Across(-Along.Y,Along.X,0.);
        const double LengthMetres=Distance-Plan.Sample(Order.Last(),Clock).distance;
        const double Oblique=Shot==13?.64:.16+.43*FMath::SmoothStep(19.,49.,LengthMetres);
        const FVector Back=(Across+Along*Oblique+Up*.72).GetSafeNormal();
        const FRotationMatrix Axes((-Back).Rotation());
        const FVector Right=Axes.GetUnitAxis(EAxis::Y), High=Axes.GetUnitAxis(EAxis::Z);
        int W=0,H=0;GetViewportSize(W,H);Angle=46.;
        const double Tan=FMath::Tan(FMath::DegreesToRadians(Angle*.5));
        const double Aspect=Shot==6?16./9.:(H>0?double(W)/H:16./9.);
        const double Tx=.935*Tan, Ty=.76*Tan/Aspect;
        // Solve both perspective frusta directly in the rotating camera basis.
        // A diagonal on a bend should not cause a spurious zoom out.
        double Left=1e20,RightEdge=-1e20,Bottom=1e20,Top=-1e20;
        auto Include=[&](const FVector& Point){
            const FVector V=Point-Center;
            const double X=V.Dot(Right),Y=V.Dot(High),Z=V.Dot(Back);
            Left=FMath::Min(Left,X-Z*Tx);RightEdge=FMath::Max(RightEdge,X+Z*Tx);
            Bottom=FMath::Min(Bottom,Y-Z*Ty);Top=FMath::Max(Top,Y+Z*Ty);
        };
        for(int K:RaceKinds){
            const auto* Animal=Animals[K].Get();const FVector Foot=Animal->GetActorLocation();
            const FVector Dir=Animal->GetActorForwardVector().GetSafeNormal2D(),Side(-Dir.Y,Dir.X,0.);
            const double Width=derby::event::RunnerHalfWidth(K)*100.;
            const double Length=Portraits[K].Back*2.+(K==7?85.:45.);
            const double Height=FMath::Max(190.,Portraits[K].Height*1.72);
            for(int End=0;End<2;++End)for(int Edge:{-1,1}){
                FVector V=Foot+Dir*(End?30.:-Length)+Side*(Width*Edge);
                Include(V);Include(V+Up*Height);
            }
            Include(Animal->NoseWorld());
        }
        A=Center+Right*((RightEdge+Left)*.5)+High*((Top+Bottom)*.5);
        const double Range=FMath::Max3(780.,(RightEdge-Left)/(2.*Tx),(Top-Bottom)/(2.*Ty));
        const double D=!Cut?FMath::Max(Range,FMath::Lerp(LastDroneBoom.Size(),Range,1.-FMath::Exp(-5.*Dt))):Range;
        P=A+Back*D;
        LastDroneBoom=P-A;
        if(Action.Cue){
            FVector Eye,Look;
            const bool FollowingReply=Action.Cue->kind==derby::event::CueKind::Response && Action.Partner;
            ActionView(FollowingReply?*Action.Partner:*Action.Cue,(NewAction && !Handoff) || Cut,
                       Shot==6 && H>0?double(W)/H:16./9.,Eye,Look,FollowingReply?Action.Cue:Action.Partner);
            constexpr float ActionFov=42.f;
            Strip->TextureTarget=Shot==6?SmallFieldTarget.Get():DetailTarget.Get();
            if(Shot==6){
                const TCHAR* Label=Action.Cue->kind==derby::event::CueKind::Tumble?TEXT("코너 카메라"):
                    Action.Cue->kind==derby::event::CueKind::Finale?TEXT("결승 추적"):TEXT("측면 추적");
                ShotName=Action.Partner?FString::Printf(TEXT("%02d · %02d번 경합"),IncidentSlot+1,ExchangeSlot+1):
                    FString::Printf(TEXT("%02d번  /  %s"),IncidentSlot+1,Label);
                Strip->SetWorldLocationAndRotation(P,(A-P).Rotation());Strip->FOVAngle=Angle;
                P=Eye;A=Look;Angle=ActionFov;
            }else{
                Strip->SetWorldLocationAndRotation(Eye,(Look-Eye).Rotation());Strip->FOVAngle=ActionFov;
                if((NewAction || Cut) && W>0 && H>0){
                    // Hold the enlarged inset in the least occupied corner for
                    // this cue. Its four rectangles exclude the results ribbon
                    // above and the operator controls on the lower right.
                    static const FVector2D Corners[]={{18.,451.},{878.,398.},{18.,101.},{878.,101.}};
                    const double Focal=.5*W/(Tan*FMath::Min(W/1440.,H/810.));
                    double Score[4]={0.,.02,.035,.055};
                    for(int K:RaceKinds){
                        const auto* Runner=Animals[K].Get();
                        const FVector ToBib=Runner->BibWorld()-P;
                        const double Ahead=-ToBib.Dot(Back);
                        if(Ahead<=1.)continue;
                        const FVector2D Point(720.+Focal*ToBib.Dot(Right)/Ahead,405.-Focal*ToBib.Dot(High)/Ahead);
                        for(int I=0;I<UE_ARRAY_COUNT(Corners);++I){
                            const FVector2D Diff=Point-(Corners[I]+FVector2D(272.,169.));
                            const double X=FMath::Max(0.,FMath::Abs(Diff.X)-272.);
                            const double Y=FMath::Max(0.,FMath::Abs(Diff.Y)-169.);
                            Score[I]+=FMath::Exp(-X*X/2600.-Y*Y/1100.);
                        }
                    }
                    int Best=0;for(int I=1;I<UE_ARRAY_COUNT(Corners);++I)if(Score[I]<Score[Best])Best=I;
                    if(ActionInsetOrigin!=Corners[Best]){ActionInsetOrigin=Corners[Best];Refresh();}
                }
            }
            const double Interval=Shot==6?1./24.:1./30.;
            if(!bRearReaction && (LastStrip<0||ViewClock-LastStrip>=Interval)){Strip->CaptureScene();LastStrip=ViewClock;}
        }
        break;}
    case 7:{
        ShotName=TEXT("홈 스트레이트");Angle=44.;
        const double Yaw=derby::TrackAt(Distance,0.).yaw;
        const FVector Along(FMath::Cos(Yaw),FMath::Sin(Yaw),0.),Across(-Along.Y,Along.X,0.);
        const double Push=FMath::SmoothStep(0.,1.,(Distance-(Plan.RaceDistance()-91.))/63.);
        // The three-quarter view holds the two finalists' gestures and a third
        // contender in the same frame before the fixed finish-plane replay.
        const FVector Back=(Across*.93+Along*(.14+.34*Push)+Up*(.66+.33*Push)).GetSafeNormal();
        FBox Field(ForceInit),Front(ForceInit);
        for(int Rank=0;Rank<Order.Num();++Rank){
            const auto* Runner=Animals[KindAt(Order[Rank])].Get();
            const FVector Body=Runner->BibWorld(),Muzzle=Runner->NoseWorld();
            const double Rear=KindAt(Order[Rank])==3?256.:156.;
            FBox One(ForceInit);One+=Muzzle;One+=Body-Along*Rear;
            One+=FVector(Body.X,Body.Y,Runner->GetActorLocation().Z);
            One+=Body+Up*(KindAt(Order[Rank])==6?177.:124.);
            One+=Runner->EyeLocation()+Up*14.;
            if(KindAt(Order[Rank])==6){
                const auto* Beat=Plan.CueAt(Order[Rank],Clock);
                if(Beat && (Beat->kind==derby::event::CueKind::Finale || Beat->kind==derby::event::CueKind::LineBeat))
                    One+=Runner->GetActorLocation()+Up*525.;
            }
            One=One.ExpandBy(FVector(32.,45.,16.));Field+=One;
            if(Rank<3)Front+=One;
        }
        int32 W=0,H=0;GetViewportSize(W,H);
        const double Aspect=H>0?double(W)/H:16./9.;
        const double HalfTan=FMath::Tan(FMath::DegreesToRadians(double(Angle)*.5));
        const FVector Whole=Field.GetCenter(),Leaders=Front.GetCenter();
        const auto Centreline=derby::TrackAt(Distance,0.);
        const FVector Anchor(Centreline.x*100.,Centreline.y*100.,0.);
        const FVector DesiredOffset=FMath::Lerp(Whole,Leaders,Push)-Anchor;
        FinishAimOffset=Cut?DesiredOffset:FMath::Lerp(FinishAimOffset,DesiredOffset,1.-FMath::Exp(-7.*Dt));
        A=Anchor+FinishAimOffset;
        const double Range=FMath::Lerp(FitDrone(Field,Whole,Back,HalfTan,Aspect),
                                       FitDrone(Front,Leaders,Back,HalfTan,Aspect,765.)*1.025,Push);
        P=A+Back*Range;break;}
    case 14:{
        ShotName=TEXT("결승선 생중계");Angle=44.;
        const auto Final=Plan.Ranking(Plan.Duration());
        FBox Stripe(ForceInit);
        for(int Slot:Final){
            const double Y=Plan.Sample(Slot,FinishAt(Slot)).y*100.;
            const double Height=KindAt(Slot)==6?435.:KindAt(Slot)==10?370.:275.;
            Stripe+=FVector(-235.,Y-60.,0.);Stripe+=FVector(220.,Y+60.,Height);
        }
        // Looking across the stripe at an angle spreads the lanes horizontally.
        // Reserve the bottom of the live picture for all fifteen arrival names.
        const FVector Back=FVector(.82,-.72,.90).GetSafeNormal();
        const FRotationMatrix Axes((-Back).Rotation());
        const FVector Right=Axes.GetUnitAxis(EAxis::Y),High=Axes.GetUnitAxis(EAxis::Z);
        int32 W=0,H=0;GetViewportSize(W,H);
        const double Tx=FMath::Tan(FMath::DegreesToRadians(Angle*.5)),Ty=Tx/(H?double(W)/H:16./9.);
        const FVector StripeCenter=Stripe.GetCenter();
        double Range=1000.;
        constexpr double Top=.77,Bottom=.35,Offset=.21;
        for(int I=0;I<8;++I){
            const FVector V=FVector(I&1?Stripe.Max.X:Stripe.Min.X,I&2?Stripe.Max.Y:Stripe.Min.Y,
                                    I&4?Stripe.Max.Z:Stripe.Min.Z)-StripeCenter;
            const double Depth=V.Dot(Back),Y=V.Dot(High)/Ty;
            Range=FMath::Max(Range,Depth+FMath::Abs(V.Dot(Right))/(Tx*.90));
            Range=FMath::Max(Range,(Y+Top*Depth)/(Top-Offset));
            Range=FMath::Max(Range,(-Y+Bottom*Depth)/(Bottom+Offset));
        }
        A=StripeCenter-High*(Offset*Range*Ty);
        // Keep the post fixed until the final horse is well beyond it, then follow the tail out.
        if(FinishBoardTime>.55){
            const auto* Last=Animals[KindAt(Final.back())].Get();
            A.X+=FMath::Max(0.,Last->NoseWorld().X)*FMath::SmoothStep(.55,1.65,FinishBoardTime);
        }
        P=A+Back*Range;break;}
    case 8:{
        ShotName=NameAt(Target)+TEXT(" · 추적");A=N+F*335.+Up*139.;P=N-F*670.-S*185.+Up*263.;Angle=Fov;
        FHitResult Hit;const FVector Pivot=N+Up*200.;FCollisionQueryParams Params(SCENE_QUERY_STAT(FestivalChase),false,R);
        if(GetWorld()->SweepSingleByChannel(Hit,Pivot,P,FQuat::Identity,ECC_Camera,FCollisionShape::MakeSphere(14),Params))P=Hit.Location+Hit.Normal*14.;break;}
    case 9:
        ShotName=NameAt(Target)+TEXT(" · 기수");P=R->EyeLocation();
        if(!Cut&&CameraShake<.5f)P.Z=FMath::Clamp(FMath::FInterpTo(Lens->GetActorLocation().Z,P.Z,Dt,4.f),P.Z-5.,P.Z+5.);
        A=P+F*1400.-Up*270.;Angle=FMath::Clamp(Fov+28.f,76.f,111.f);break;
    case 10:{
        const auto Fin=Plan.Ranking(Plan.Duration());const auto P0=Plan.Sample(Fin[0],WinnerSeconds),P1=Plan.Sample(Fin[1],WinnerSeconds);
        const double MidY=(P0.y+P1.y)*50.;const double Ext=FMath::Abs(P0.y-P1.y)*50.;
        // Shoot across the line from the roomier side of the turf. Both ends
        // of the real stripe have a 4.48m judge post: keep the lens inboard.
        const double Side=MidY>0.?-1.:1.;
        const auto Pacing=Plan.Sample(Fin[0],Clock);
        const double ToLine=-Pacing.x*100.;
        const double X=-(ToLine-140.)*FMath::SmoothStep(140.,230.,ToLine);
        const auto NearNose=Animals[KindAt(Fin[0])]->NoseWorld(),FarNose=Animals[KindAt(Fin[1])]->NoseWorld();
        const double LookZ=(NearNose.Z+FarNose.Z)*.5;
        const double LensY=FMath::Clamp(MidY+Side*(Ext+605.),-881.,881.);
        P=FVector(X,LensY,LookZ+268.+Ext*.55);A=FVector(X,MidY,LookZ);Angle=40.;
        if(JumpAtLine){
            // The shutter stays tight on the muzzles. The tall rider's leap
            // travels above that frame, so show its entire arc simultaneously.
            FVector Eye,Look;
            ActionView(*JumpAtLine,NewAction || Cut,16./9.,Eye,Look);
            Strip->TextureTarget=DetailTarget;
            Strip->SetWorldLocationAndRotation(Eye,(Look-Eye).Rotation());Strip->FOVAngle=42.f;
            if(LastStrip<0. || ViewClock-LastStrip>=1./30.){Strip->CaptureScene();LastStrip=ViewClock;}
        }
        break;}
    case 12:{
        // Let the finishers run through the shutter and see the two reactions
        // together from ahead before displaying the result. The race clock and
        // saved finish positions continue to drive both the live and repeat cut.
        const auto Fin=Plan.Ranking(Plan.Duration());
        FBox Finishers(ForceInit);
        for(int I=0;I<FMath::Min(3,int(Fin.size()));++I){
            const auto* Runner=Animals[KindAt(Fin[I])].Get();
            const FVector Foot=Runner->GetActorLocation(),Bib=Runner->BibWorld();
            Finishers+=Runner->NoseWorld();Finishers+=Runner->EyeLocation();
            if(KindAt(Fin[I])==6)Finishers+=Foot+Up*525.;
            Finishers+=FVector(Bib.X-105.,Bib.Y,Foot.Z);
        }
        const FVector Back=(F*.82-S*.72+Up*.34).GetSafeNormal();
        int W=0,H=0;GetViewportSize(W,H);Angle=44.;
        A=Finishers.GetCenter();
        P=A+Back*FitDrone(Finishers,A,Back,FMath::Tan(FMath::DegreesToRadians(22.)),H>0?double(W)/H:16./9.,704.);
        break;}
    default:
        P=N+F*485.-S*830.+Up*208.;A=N-F*310.+Up*132.;Angle=48.;break;
    }
    if(!Cut&&Shot!=14&&Shot!=13&&Shot!=12&&Shot!=10&&Shot!=9&&Shot!=1&&Shot!=4&&Shot!=5&&Shot!=6){
        const double Damping=Shot==3?9.:12.;
        const double Blend=1.-FMath::Exp(-Damping*Dt);
        if(Shot==7){
            // Damp only the boom relative to the tracking target so travel
            // speed never pushes the leaders away from the centre of the lens.
            P=A+FMath::Lerp(LastDroneBoom,P-A,Blend);
        }else P=FMath::Lerp(Lens->GetActorLocation(),P,Blend);
    }
    if(Shot==7)LastDroneBoom=P-A;
    Lens->SetActorLocationAndRotation(P,(A-P).Rotation());Lens->GetCameraComponent()->SetFieldOfView(Angle);
    auto& FX=Lens->GetCameraComponent()->PostProcessSettings;FX.bOverride_MotionBlurAmount=true;FX.MotionBlurAmount=bBlur?.14f:0.f;
    LastShot=Shot;
}
