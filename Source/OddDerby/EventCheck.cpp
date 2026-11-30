#include "EventControl.h"

#if UE_BUILD_DEVELOPMENT
#include <algorithm>
#include "EventBoard.h"
#include "DerbyRunner.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkinnedMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/GameUserSettings.h"
#include "GenericPlatform/GenericApplication.h"
#include "DynamicRHI.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Layout/Children.h"
#include "Layout/WidgetPath.h"
#include "Misc/FileHelper.h"
#include "RenderTimer.h"
#include "UnrealClient.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"

namespace {
struct FMeasuredFrame{double Clock,Milliseconds;int32 Shot;bool Split;double Game,Render,Gpu;};
struct FEventTrial {
    FString Folder, Pending, Report, LastClick;
    TWeakPtr<SButton> Pressed;
    TSet<int32> SeenRanks;
    int32 ObservedArrivals=0;
    int32 Step=0, CameraStep=0, Pictures=0, ReplayClicks=0;
    double Began=0., Changed=0., DownAt=0., ShotAt=0.;
    double PreviousWall=0.,PreviousClock=0.;
    double ManualStart=0.,CandidateSince=0.;
    int32 StableLeader=INDEX_NONE,CandidateLeader=INDEX_NONE,LeadChanges=0;
    int32 PreviousShot=0;
    bool bPriorRace=false,bPriorSplit=false,bTimed=false;
    TArray<FMeasuredFrame> Times;
    bool bEnded=false, bNoFrames=false, bFilm=false, bPortraits=false, bActs=false;
};
const TCHAR* const Nicknames[] = {TEXT("은빛 삼관"),TEXT("장미빛 질주"),TEXT("밤의 질주"),TEXT("쌍둥이 특급"),
    TEXT("붉은 나팔"),TEXT("줄무늬 별"),TEXT("높은 구름"),TEXT("앞뒤 한마음"),TEXT("황금 기어"),
    TEXT("작은 번개"),TEXT("긴 코 신사"),TEXT("둥근 축제"),TEXT("째깍이"),TEXT("바퀴 셋"),TEXT("바통 터치")};
static_assert(UE_ARRAY_COUNT(Nicknames)==derby::event::MaxEntrants);
FString TestName(int Kind){
    static const bool Long=FParse::Param(FCommandLine::Get(),TEXT("FestivalLongNames"));
    return Long?FString(TEXT("우리학교연말축제잔디위달리는명"))+TEXT("가나다라마바사아자차카타파하봄")[Kind]:FString(Nicknames[Kind]);
}

TSharedPtr<SButton> VisibleButton(const TSharedRef<SWidget>& W,const FString& Text,TSharedPtr<SButton> Parent={}) {
    if(!W->GetVisibility().IsVisible())return {};
    if(W->GetType()==TEXT("SButton"))Parent=StaticCastSharedRef<SButton>(W);
    if(Parent && W->GetType()==TEXT("STextBlock") && StaticCastSharedRef<STextBlock>(W)->GetText().ToString()==Text)return Parent;
    FChildren* Children=W->GetChildren();
    if(Children)for(int32 I=0;I<Children->Num();++I)if(auto Found=VisibleButton(Children->GetChildAt(I),Text,Parent))return Found;
    return {};
}
TSharedPtr<SEditableTextBox> VisibleInput(const TSharedRef<SWidget>& W){
    if(!W->GetVisibility().IsVisible())return {};
    if(W->GetType()==TEXT("SEditableTextBox"))return StaticCastSharedRef<SEditableTextBox>(W);
    FChildren* Children=W->GetChildren();
    if(Children)for(int32 I=0;I<Children->Num();++I)if(auto Found=VisibleInput(Children->GetChildAt(I)))return Found;
    return {};
}
// Separate down and up by at least two display frames on fast machines.
// The coordinates and target widget are rediscovered from Slate's live layout.
bool MouseClick(FEventTrial& R,const TSharedRef<SWidget>& Root,const FString& Caption,double Now){
    if(Now-R.Changed<.16 || !FSlateApplication::IsInitialized())return false;
    auto Button=VisibleButton(Root,Caption);
    if(!Button||!Button->IsEnabled())return false;
    const auto& Geometry=Button->GetTickSpaceGeometry();
    if(Geometry.GetLocalSize().X<=2. || Geometry.GetLocalSize().Y<=2.)return false;
    const FVector2D Pos=Geometry.GetAbsolutePositionAtCoordinates(FVector2D(.5,.5));
    auto& App=FSlateApplication::Get();
    const auto Path=App.LocateWindowUnderMouse(Pos,App.GetInteractiveTopLevelWindows(),false,0);
    if(!Path.IsValid()||!Path.ContainsWidget(Button.Get()))return false;
    const uint32 Cursor=FSlateApplication::CursorPointerIndex;
    const FModifierKeysState Mods;const TSet<FKey> Empty,Down{EKeys::LeftMouseButton};
    if(R.Pressed.Pin()!=Button){
        App.ProcessMouseMoveEvent(FPointerEvent(Cursor,Pos,App.GetCursorPos(),Empty,EKeys::Invalid,0.f,Mods));
        App.ProcessMouseButtonDownEvent(Path.GetWindow()->GetNativeWindow(),FPointerEvent(Cursor,Pos,Pos,Down,EKeys::LeftMouseButton,0.f,Mods));
        R.Pressed=Button;R.DownAt=Now;return false;
    }
    if(Now-R.DownAt<.095)return false;
    App.ProcessMouseMoveEvent(FPointerEvent(Cursor,Pos,Pos,Down,EKeys::Invalid,0.f,Mods));
    App.ProcessMouseButtonUpEvent(FPointerEvent(Cursor,Pos,Pos,Empty,EKeys::LeftMouseButton,0.f,Mods));
    R.LastClick=Caption;R.Pressed.Reset();R.Changed=Now;
    return true;
}
void Append(FEventTrial& R,const FString& Line){
    R.Report+=Line+TEXT("\n");
    FFileHelper::SaveStringToFile(Line+TEXT("\n"),*(R.Folder/TEXT("status.txt")),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,&IFileManager::Get(),FILEWRITE_Append);
}
void WriteTimings(FEventTrial& R){
    if(R.Times.IsEmpty())return;
    FString Csv=TEXT("race_seconds,frame_ms,opening_split,broadcast_shot,game_thread_ms,render_thread_ms,gpu_ms\n");
    Csv.Reserve(80*R.Times.Num());
    for(const auto& Frame:R.Times)Csv+=FString::Printf(TEXT("%.4f,%.4f,%d,%d,%.3f,%.3f,%.3f\n"),
        Frame.Clock,Frame.Milliseconds,int(Frame.Split),Frame.Shot,Frame.Game,Frame.Render,Frame.Gpu);
    if(!FFileHelper::SaveStringToFile(Csv,*(R.Folder/TEXT("frames.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
        Append(R,TEXT("Frame timing CSV could not be saved."));
    for(int Mode=0;Mode<3;++Mode){
        TArray<double> Values;double Total=0.;
        for(const auto& F:R.Times)if(Mode==0 || F.Split==(Mode==1)){Values.Add(F.Milliseconds);Total+=F.Milliseconds;}
        if(Values.IsEmpty()||Total<=0)continue;
        Values.Sort();
        const int Count=Values.Num(),Worst=FMath::Max(1,FMath::CeilToInt(.01*Count));
        double SlowMs=0.;for(int I=Count-Worst;I<Count;++I)SlowMs+=Values[I];
        Append(R,FString::Printf(TEXT("TIMING %s  %d frames / %.3f wall s, mean %.2f FPS, 1%% low %.2f FPS, p95 %.3f ms, max %.3f ms."),
            Mode==0?TEXT("race"):Mode==1?TEXT("opening split"):TEXT("single camera"),Count,Total/1000.,
            1000.*Count/Total,1000.*Worst/SlowMs,Values[FMath::CeilToInt(.95*Count)-1],Values.Last()));
    }
}
void Stop(FEventTrial& R,const FString& Reason,bool Pass=false){
    if(R.bEnded)return;
    R.bEnded=true;const FString Text=(Pass?TEXT("PASS "):TEXT("FAIL "))+Reason;
    Append(R,Text);UE_LOG(LogTemp,Display,TEXT("FestivalCheck %s"),*Text);
    // Request orderly engine exit so UDerbyRecording::Finish flushes its
    // pending frame writers and master-submix samples at OnEnginePreExit.
    FPlatformMisc::RequestExitWithStatus(false,Pass?0:1);
}
bool IsPNG(const FString& File,const FIntPoint& Size){
    TArray<uint8> Data;
    if(!FFileHelper::LoadFileToArray(Data,*File)||Data.Num()<128)return false;
    constexpr uint8 Magic[]={137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82};
    constexpr uint8 End[]={0,0,0,0,73,69,78,68,174,66,96,130};
    auto Number=[&](int I){return (uint32(Data[I])<<24)|(uint32(Data[I+1])<<16)|(uint32(Data[I+2])<<8)|Data[I+3];};
    return !FMemory::Memcmp(Data.GetData(),Magic,sizeof(Magic)) && Number(16)==uint32(Size.X)&&Number(20)==uint32(Size.Y)&&
           !FMemory::Memcmp(Data.GetData()+Data.Num()-sizeof(End),End,sizeof(End));
}
}

void AEventControl::QA(){
    if(FParse::Param(FCommandLine::Get(),TEXT("FestivalPhoneCheck"))){PhoneQA();return;}
    static FEventTrial R;
    const FString Folder=QAPath/TEXT("Evidence");
    const double Now=FPlatformTime::Seconds();
    if(R.Folder!=Folder){
        R=FEventTrial{};R.Folder=Folder;R.Began=R.Changed=Now;
        R.bNoFrames=FParse::Param(FCommandLine::Get(),TEXT("FestivalNoFrames"));
        R.bFilm=FParse::Param(FCommandLine::Get(),TEXT("FestivalFilm"));
        R.bPortraits=FParse::Param(FCommandLine::Get(),TEXT("FestivalPortraits")) && !R.bNoFrames;
        R.bActs=FParse::Param(FCommandLine::Get(),TEXT("FestivalActs")) && !R.bNoFrames && !R.bFilm;
        R.bTimed=R.bNoFrames&&!FParse::Param(FCommandLine::Get(),TEXT("benchmark"))&&
            !FParse::Param(FCommandLine::Get(),TEXT("DerbyRecord"));
        if(R.bTimed)R.Times.Reserve(9500);
        IFileManager::Get().MakeDirectory(*Folder,true);
        if(R.bPortraits && !FFileHelper::SaveStringArrayToFile(Kinds,*(Folder/TEXT("portrait-roster.txt")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)){
            Stop(R,TEXT("Could not record the portrait lineup."));return;
        }
        Append(R,FString::Printf(TEXT("Student Festival Windows Development. Teams %d; 3D models bound %d; path %s."),QACount,ReadyModels,*Folder));
        if(R.bTimed){
            Append(R,TEXT("Unrecorded real-time run, render interval is wall time between consecutive game ticks. No screenshot readbacks."));
            for(const TCHAR* Key:{TEXT("r.ScreenPercentage"),TEXT("r.AntiAliasingMethod"),TEXT("r.DynamicRes.OperationMode"),TEXT("sg.FoliageQuality"),TEXT("sg.ShadowQuality"),TEXT("t.MaxFPS"),TEXT("r.VSync")})
                if(auto* Var=IConsoleManager::Get().FindConsoleVariable(Key))Append(R,FString::Printf(TEXT("%s %s"),Key,*Var->GetString()));
        }
    }
    if(R.bEnded)return;
    if(Page==EEventPage::Race && bSplit)R.SeenRanks.Add(ScanRank);
    if(R.bTimed){
        if(R.bPriorRace && Now>R.PreviousWall)R.Times.Add({R.PreviousClock,(Now-R.PreviousWall)*1000.,R.PreviousShot,R.bPriorSplit,
            FPlatformTime::ToMilliseconds(GGameThreadTime),FPlatformTime::ToMilliseconds(GRenderThreadTime),
            FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0))});
        R.bPriorRace=Page==EEventPage::Race && !bPaused;R.PreviousWall=Now;R.PreviousClock=Clock;R.PreviousShot=LastShot;R.bPriorSplit=bSplit;
    }
    if(ReadyModels!=derby::event::MaxEntrants||!Board||!GEngine||!GEngine->GameViewport||!GEngine->GameViewport->Viewport){
        Stop(R,TEXT("Missing entrant models, Slate board or game viewport. ")+Notice);return;
    }
    if(Now-R.Began>420.||(R.Step<20 && Now-R.Changed>28.)){
        Stop(R,FString::Printf(TEXT("Timeout, step %d, page %d, last hit '%s', notice '%s'."),R.Step,int(Page),*R.LastClick,*Notice));return;
    }
    const auto Size=GEngine->GameViewport->Viewport->GetSizeXY();
    if(!R.Pending.IsEmpty()){
        if(IsPNG(Folder/(R.Pending+TEXT(".png")),Size)){
            ++R.Pictures;QAFrames.Add(R.Pending);R.Pending.Empty();
        }else{if(Now-R.ShotAt>15.)Stop(R,TEXT("PNG not written: ")+R.Pending);return;}
    }
    auto Capture=[&](const FString& Name,bool WithUi=true){
        if(QAFrames.Contains(Name))return true;
        if(!R.Pending.IsEmpty()||FScreenshotRequest::IsScreenshotRequested())return false;
        Append(R,FString::Printf(TEXT("Frame %-22s clock %.4f, intro %d, scan %d, camera %d, shot %d, split %d, %dx%d. Native mark %.8f"),
            *Name,Clock,IntroSlot+1,ScanRank+1,CameraMode,LastShot,int(bSplit),Size.X,Size.Y,Now));
        if(R.bNoFrames){QAFrames.Add(Name);return true;}
        R.Pending=Name;R.ShotAt=Now;
        FScreenshotRequest::RequestScreenshot(Folder/(Name+TEXT(".png")),WithUi,false,false);return false;
    };
    auto Next=[&](){++R.Step;R.Changed=Now;};
    auto Click=[&](const FString& Name){return MouseClick(R,Board.ToSharedRef(),Name,Now);};
    auto Fill=[&](const FString& Text){if(auto Edit=VisibleInput(Board.ToSharedRef()))Edit->SetText(FText::FromString(Text));};
    if(FParse::Param(FCommandLine::Get(),TEXT("FestivalDisplayFit"))){
        if(R.Step==0){if(Click(TEXT("개인 설정")))Next();return;}
        if(R.Step==1){if(Click(TEXT("이 화면에 맞춰 전체 화면")))Next();return;}
        if(Now-R.Changed<1.5)return;
        FDisplayMetrics Displays;
        FDisplayMetrics::RebuildDisplayMetrics(Displays);
        bool Fits=false;
        for(const auto& Monitor:Displays.MonitorInfo){
            const auto& Rect=Monitor.DisplayRect;
            if(Size.X==Rect.Right-Rect.Left && Size.Y==Rect.Bottom-Rect.Top)Fits=true;
        }
        if(!Fits || GEngine->GetGameUserSettings()->GetFullscreenMode()!=EWindowMode::WindowedFullscreen){
            Stop(R,FString::Printf(TEXT("Display fit mismatch: %d x %d"),Size.X,Size.Y));return;
        }
        if(!Capture(TEXT("display-native")))return;
        Stop(R,FString::Printf(TEXT("Native display fit through settings: %d x %d, %d display(s)."),Size.X,Size.Y,Displays.MonitorInfo.Num()),true);
        return;
    }
    const int FirstKind=7;
    switch(R.Step){
    case 0:
        if(Page!=EEventPage::Home){Stop(R,TEXT("Unexpected first page."));return;}
        if(!Capture(TEXT("title")))return;
        if(Click(TEXT("개인 설정")))Next();return;
    case 1:
        if(Page!=EEventPage::Personal){Stop(R,TEXT("Personal settings did not open."));return;}
        if(!Capture(TEXT("01-personal")))return;
        if(Click(TEXT("돌아가기")))Next();return;
    case 2:if(Click(TEXT("운영진 관리")))Next();return;
    case 3:
        if(Page!=EEventPage::Pin||bAdmin){Stop(R,TEXT("Operator authentication gate missing."));return;}
        Fill(TEXT("682451"));if(Click(TEXT("인증")))Next();return;
    case 4:
        if(!bAdmin||Page!=EEventPage::Admin){Stop(R,TEXT("Operator PIN was not accepted."));return;}
        if(DesiredPlayers!=QACount){Click(DesiredPlayers<QACount?TEXT("+"):TEXT("−"));return;}
        if(Click(TEXT("참가 접수 열기")))Next();return;
    case 5:
        if(!bRoomOpen||Lobby.Capacity()!=QACount){Stop(R,TEXT("Operator roster capacity mismatch."));return;}
        if(!Capture(TEXT("02-admin")))return;
        if(Click(TEXT("참가자 화면으로")))Next();return;
    case 6:if(Click(TEXT("참가자 등록")))Next();return;
    case 7:
        if(Page!=EEventPage::Join||bAdmin){Stop(R,TEXT("Personal registration bypassed operator boundary."));return;}
        if(!Capture(TEXT("03-choices")))return;
        if(Click(Kinds[FirstKind]))Next();return;
    case 8:
        if(Page!=EEventPage::Name||!Busy(FirstKind)){Stop(R,TEXT("First choice was not reserved."));return;}
        Fill(TestName(FirstKind));if(Click(TEXT("이 이름으로 등록")))Next();return;
    case 9:{
        const auto Seats=Lobby.Seats();FString Error;
        if(Seats.Num()!=1||!Seats[0].bConfirmed||Seats[0].HorseName!=TestName(FirstKind)||
           Lobby.Reserve(FEventLobby::NewToken(),FirstKind,Error)){Stop(R,TEXT("Custom name or exclusive registration failed."));return;}
        if(Click(TEXT("참가자 등록")))Next();return;
    }
    case 10:{
        auto Locked=VisibleButton(Board.ToSharedRef(),Kinds[FirstKind]+TEXT(" · 선택됨"));
        if(!Locked||Locked->IsEnabled()){Stop(R,TEXT("Reserved type still available in selection UI."));return;}
        if(!Capture(TEXT("04-locked")))return;
        if(Click(TEXT("돌아가기")))Next();return;
    }
    case 11:{
        FString Error;
        for(int I=0;Lobby.Seats().Num()<QACount && I<Kinds.Num();++I){
            const int K=QACount==2?14:I;if(K==FirstKind)continue;
            const FString RegistrationToken=FEventLobby::NewToken();
            if(!Lobby.Reserve(RegistrationToken,K,Error)||!Lobby.Confirm(RegistrationToken,TestName(K),Error)){Stop(R,Error);return;}
        }
        if(Lobby.Seats().Num()!=QACount){Stop(R,TEXT("Could not fill actual room."));return;}
        Next();return;
    }
    case 12:if(Click(TEXT("운영진 관리")))Next();return;
    case 13:Fill(TEXT("682451"));if(Click(TEXT("인증")))Next();return;
    case 14:
        if(!Capture(TEXT("05-roster")))return;
        if(Click(TEXT("출전자 소개 시작")))Next();return;
    case 15:
        if(Page!=EEventPage::Intro||!Lobby.IsFrozen()||RaceKinds.Num()!=QACount||!bRaceSaved){
            Stop(R,TEXT("Grid did not freeze and enter mounted introductions. ")+Notice);return;}
        Append(R,TEXT("Validated actual Slate buttons, operator PIN, personal settings, custom name, disabled duplicate and frozen field."));
        Append(R,FString::Printf(TEXT("Recorded race seed %u; competition rules version %u."),Plan.seed,Plan.rulesVersion));
        Append(R,FString::Printf(TEXT("Course %.0f m, first finish %.3f s, last finish %.3f s."),Plan.RaceDistance(),Plan.WinnerTime(),Plan.Duration()));
        for(double Start=17.;Start<WinnerSeconds-10.;Start+=.25){
            const auto At=Plan.Ranking(Start);
            if(std::abs(Plan.Sample(At[0],Start).distance-derby::CourseLength)<95.)continue;
            const bool BusyShot=std::any_of(Plan.events.begin(),Plan.events.end(),[Start](const auto& Cue){
                return Cue.start<Start+3.3 && Cue.start+Cue.duration>Start-.6;
            });
            if(!BusyShot){R.ManualStart=Start;break;}
        }
        // A full field can fill every interlude. The main programme recording
        // remains uninterrupted. In the input rehearsal switch after the
        // first encore has been photographed and return for the corner.
        if(R.ManualStart==0.){
            for(const auto& Cue:Plan.events){
                if(Cue.kind==derby::event::CueKind::Encore){
                    R.ManualStart=Cue.start+.65*Cue.duration;
                    break;
                }
            }
        }
        R.Step=20;R.Changed=Now;return;
    default:break;
    }
    if(Page==EEventPage::Intro){
        const double BeatTime=FMath::Fmod(StageTime,2.8);
        if(LastShot==1 && BeatTime>1.25 && BeatTime<2.72){
            if(Capture(FString::Printf(TEXT("intro-%02d"),IntroSlot+1)) && R.bPortraits && BeatTime>1.69)
                Capture(FString::Printf(TEXT("portrait-%02d"),KindAt(IntroSlot)+1),false);
        }
        else if(LastShot==2){
            if(R.bPortraits && FParse::Param(FCommandLine::Get(),TEXT("FestivalPortraitSession"))){
                for(int K=0;K<derby::event::MaxEntrants;++K){
                    if(!QAFrames.Contains(FString::Printf(TEXT("portrait-%02d"),K+1))){
                        Stop(R,TEXT("Incomplete selection portrait session."));return;
                    }
                }
                Stop(R,TEXT("15 selection portraits from the packaged introductions."),true);return;
            }
            Capture(TEXT("grid"));
        }
        return;
    }
    if(Page==EEventPage::Race){
        const double LeaderDistance=Plan.RaceDistance()-Remaining;
        if(Clock>16. && Clock<WinnerSeconds-8. && !Order.IsEmpty()){
            if(R.CandidateLeader!=Order[0]){R.CandidateLeader=Order[0];R.CandidateSince=Clock;}
            if(Clock-R.CandidateSince>.7 && R.StableLeader!=R.CandidateLeader){
                if(R.StableLeader!=INDEX_NONE){
                    ++R.LeadChanges;
                    Append(R,FString::Printf(TEXT("Confirmed lead change %d at %.2f s / %.1f m: bib %02d -> %02d."),R.LeadChanges,Clock,LeaderDistance,R.StableLeader+1,R.CandidateLeader+1));
                }
                R.StableLeader=R.CandidateLeader;
            }
        }
        auto MeasureFeature=[&](const FString& Key){
            if(IncidentSlot==INDEX_NONE || QAFrames.Contains(Key) || !R.Pending.IsEmpty())return;
            const auto* Actor=Animals[KindAt(IncidentSlot)].Get();
            const FTransform Space=bActionMain?Lens->GetActorTransform():Strip->GetComponentTransform();
            const double FovDegrees=bActionMain?Lens->GetCameraComponent()->FieldOfView:Strip->FOVAngle;
            const double Width=bActionMain?Size.X:540.*FMath::Min(Size.X/1440.,Size.Y/810.);
            const double Focal=Width/(2.*FMath::Tan(FMath::DegreesToRadians(FovDegrees*.5)));
            auto Project=[&](const FVector& World){
                const FVector V=Space.InverseTransformPosition(World);
                return FVector2D(V.Y,-V.Z)*(Focal/FMath::Max(1.,V.X));
            };
            const FVector Foot=Actor->GetActorLocation();
            const FVector Eye=Actor->EyeLocation();
            const double Height=FMath::Abs(Project(Eye).Y-Project(FVector(Eye.X,Eye.Y,Foot.Z)).Y);
            const double Length=(Project(Actor->NoseWorld())-Project(Foot-Actor->GetActorForwardVector()*235.+FVector(0,0,110))).Size();
            const double ViewHeight=bActionMain?Size.Y:Width*9./16.;
            double Top=ViewHeight*.5+Project(Eye+FVector(0,0,14)).Y;
            TInlineComponentArray<USkinnedMeshComponent*> Skins(Actor);
            for(const auto* Skin:Skins){
                if(!Skin->IsRegistered() || !Skin->IsVisible() || !Skin->DoesSocketExist(TEXT("hand_L")))continue;
                for(FName Bone:{FName("hand_L"),FName("hand_R"),FName("head")})
                    if(Skin->DoesSocketExist(Bone))Top=FMath::Min(Top,ViewHeight*.5+Project(Skin->GetSocketLocation(Bone)+FVector(0,0,14.)).Y);
            }
            Append(R,FString::Printf(TEXT("Broadcast %s: bib %02d type %02d, %s; projected rider-eye to ground %.1f px, nose to rear reference %.1f px."),
                *Key,IncidentSlot+1,KindAt(IncidentSlot)+1,bActionMain?TEXT("main"):TEXT("inset"),Height,Length));
            Append(R,FString::Printf(TEXT("Protected upper margin %s: %.1f%% of programme image above rider eye, helmets and wrists."),*Key,100.*Top/ViewHeight));
            if(Top<ViewHeight*(bActionMain?.115:.035)){Stop(R,TEXT("Rider head or hands hidden by top edge: ")+Key);return;}
            if(FMath::Max(Height,Length)<(bActionMain?.14:.065)*Size.X){
                Stop(R,TEXT("Performing entrant too small in broadcast: ")+Key);return;
            }
            Capture(Key);
        };
        if(bSplit){
            if(ScanRank==0&&LeaderDistance>2.)Capture(TEXT("split-first"));
            else if(ScanRank==QACount-1)Capture(TEXT("split-last"));
            else if(QACount>2&&ScanRank==QACount/2)Capture(TEXT("split-middle"));
        }else if(LastShot==4&&LeaderDistance<202.)Capture(TEXT("overview"));
        else if(LastShot==5&&LeaderDistance<423.)Capture(TEXT("curve"));
        if(LastShot==13 && LeaderDistance>=derby::CourseLength)Capture(TEXT("lap-bell"));
        int EncoreIndex=0,RivalIndex=0,ResponseIndex=0;
        for(const auto& E:Plan.events){
            if(E.kind==derby::event::CueKind::Encore)++EncoreIndex;
            if(E.kind==derby::event::CueKind::Rival)++RivalIndex;
            if(E.kind==derby::event::CueKind::Response)++ResponseIndex;
            if(E.runningSplit && Clock>=E.start-.43 && Clock<E.TimeAtProgress(.06)){
                const FString Key=TEXT("tumble-approach");
                if(!QAFrames.Contains(Key) && R.Pending.IsEmpty()){
                    const auto SpeedAtTrip=Plan.Sample(E.slot,E.TimeAtProgress(.145)).speed;
                    const auto Planted=Plan.Sample(E.slot,E.TimeAtProgress(.46));
                    const auto Travel=Planted.distance-Plan.Sample(E.slot,E.TimeAtProgress(.145)).distance;
                    Append(R,FString::Printf(TEXT("Running split: bib %02d, approach %.2f m/s, trip %.2f m/s, planted %.2f m/s; %.3f m over %.3f s from trip to settled contact."),
                        E.slot+1,Plan.Sample(E.slot,Clock).speed,SpeedAtTrip,Planted.speed,Travel,E.TimeAtProgress(.46)-E.TimeAtProgress(.145)));
                    Capture(Key);
                }
            }
            if(IncidentSlot!=E.slot || Clock<E.start || Clock>=E.start+E.duration)continue;
            const double T=E.Progress(Clock);
            if(E.kind==derby::event::CueKind::Tumble && LastShot==6){
                if(E.runningSplit && T>=.275 && T<.385)Capture(TEXT("tumble-airborne"));
                else if(T>.075 && T<(E.runningSplit?.21:.17))Capture(TEXT("tumble-brace"));
                else if(T>(E.runningSplit?.421:.24) && T<(E.runningSplit?.465:.30))Capture(TEXT("tumble-hands"));
                else if(T>(E.runningSplit?.465:.31) && T<(E.runningSplit?.508:.37))Capture(TEXT("tumble-knees"));
                else if(T>(E.runningSplit?.508:.40) && T<(E.runningSplit?.552:.49))Capture(TEXT("tumble-split"));
                else if(T>(E.runningSplit?.552:.49) && T<.615)MeasureFeature(TEXT("tumble"));
                else if(T>.62 && T<.69)Capture(TEXT("tumble-rise"));
                else if(T>.755 && T<.835)Capture(TEXT("tumble-lift"));
                else if(T>.86 && T<.92)Capture(TEXT("tumble-rejoin"));
                else if(T>.94)Capture(TEXT("tumble-running"));
                break;
            }
            if(ExchangeSlot!=INDEX_NONE && LastShot==6 && T>.29 && T<.62){
                if(E.kind==derby::event::CueKind::Rival)Capture(FString::Printf(TEXT("rival-%d"),RivalIndex));
                if(E.kind==derby::event::CueKind::Response)Capture(FString::Printf(TEXT("response-%d"),ResponseIndex));
            }
            if(T<.39 || T>.71)continue;
            if(E.kind==derby::event::CueKind::Encore)MeasureFeature(FString::Printf(TEXT("broadcast-encore-%d"),EncoreIndex));
            else if(E.kind==derby::event::CueKind::Finale)MeasureFeature(TEXT("broadcast-finale"));
            else if(E.kind==derby::event::CueKind::Signature)MeasureFeature(bActionMain?TEXT("broadcast-main"):TEXT("broadcast-inset"));
        }
        if((R.bActs || R.bFilm) && IncidentSlot!=INDEX_NONE){
            static constexpr double Peaks[]={.50,.43,.36,.61,.48,.45,.56,.48,.52,.59,.56,.49,.48,.55,.48};
            for(const auto& Cue:Plan.events){
                if(Cue.slot!=IncidentSlot || Cue.kind!=derby::event::CueKind::Signature || Clock<Cue.start || Clock>=Cue.start+Cue.duration)continue;
                const int K=KindAt(Cue.slot);const double A=Cue.Progress(Clock);
                if(R.bFilm && K!=3 && K!=6 && K!=8 && K!=14)continue;
                if(K==3 || K==6 || K==7 || K==8 || K==11 || K>=12){
                    // Include the set-up, the first exchanged kick / hinge / latch,
                    // and the return. The numbered signature captures the payoff.
                    static constexpr double Marks[]={.055,.235,.92};
                    static const TCHAR* const Labels[]={TEXT("prep"),TEXT("first"),TEXT("return")};
                    for(int I=0;I<UE_ARRAY_COUNT(Marks);++I){
                        if(A<Marks[I] || A>Marks[I]+.068)continue;
                        const FString Stage=FString::Printf(TEXT("action-%02d-%s"),K+1,Labels[I]);
                        if(!QAFrames.Contains(Stage)){
                            Capture(Stage);
                            if(R.Pending==Stage)Append(R,FString::Printf(TEXT("Action %02d %s  bib %02d  race %.4f s  progress %.4f."),K+1,Labels[I],Cue.slot+1,Clock,A));
                        }
                    }
                }
                const auto Name=FString::Printf(TEXT("signature-%02d"),K+1);
                if(A<Peaks[K] || A>Peaks[K]+.21 || QAFrames.Contains(Name))break;
                MeasureFeature(Name);
                if(R.Pending==Name)Append(R,FString::Printf(TEXT("Signature %02d  bib %02d  race %.4f s  cue %.4f .. %.4f  progress %.4f."),
                    K+1,Cue.slot+1,Clock,Cue.start,Cue.start+Cue.duration,A));
                break;
            }
        }
        const double ManualTime=Clock-R.ManualStart;
        if(!R.bFilm && R.ManualStart>0. && ManualTime>0. && ManualTime<3.1){
            if(R.CameraStep==0){Do("Cam",1);Do("Target",1);R.CameraStep=1;}
            else if(R.CameraStep==1 && ManualTime>.8 && LastShot==8 && Capture(TEXT("chase"))){Do("Cam",2);R.CameraStep=2;}
            else if(R.CameraStep==2 && ManualTime>1.8 && LastShot==9 && Capture(TEXT("rider"))){Do("Cam",0);R.CameraStep=3;}
        }
        if(LastShot==5 && LeaderDistance>505. && Remaining>220.){
            const FString Key=LeaderDistance<derby::CourseLength?TEXT("midfield"):TEXT("midfield-late");
            if(!QAFrames.Contains(Key)){
                int Inside=0;TArray<double> Widths;
                for(int Slot:Order){
                    auto* Actor=Animals[KindAt(Slot)].Get();FVector2D Body,Nose,Rear;
                    if(!NumberPosition(Slot,Body)||!ProjectWorldLocationToScreen(Actor->NoseWorld(),Nose,false)||
                       !ProjectWorldLocationToScreen(Actor->GetActorLocation()-Actor->GetActorForwardVector()*235.+FVector(0,0,120),Rear,false))continue;
                    if(Body.X>0 && Body.Y>0 && Body.X<Size.X && Body.Y<Size.Y && Nose.X>=0 && Nose.X<Size.X){
                        ++Inside;Widths.Add((Nose-Rear).Size());
                    }
                }
                if(Inside==Order.Num()){
                    Widths.Sort();
                    if(R.Pending.IsEmpty())Append(R,FString::Printf(TEXT("Field %.1f m: %d/%d bibs and noses visible; median projected nose to 2.35 m rear reference %.1f px."),LeaderDistance,Inside,Order.Num(),Widths[Inside/2]));
                    Capture(Key);
                }
            }
        }
        if(LastShot==7 && Remaining<170. && !QAFrames.Contains(TEXT("drone"))){
            int InFrame=0;
            for(int I=0;I<QACount;++I){FVector2D P;if(NumberPosition(I,P)&&P.X>0&&P.Y>0&&P.X<Size.X&&P.Y<Size.Y)++InFrame;}
            if(InFrame==QACount)Capture(TEXT("drone"));
        }
        if(LastShot==7 && Remaining<60. && Remaining>30.)Capture(TEXT("sprint"));
        if(LastShot==7 && Clock>WinnerSeconds-.67 && Clock<WinnerSeconds-.33)Capture(TEXT("line-duel"));
        if(LastShot==14){
            for(;R.ObservedArrivals<Arrivals.Num();++R.ObservedArrivals){
                const int Slot=Arrivals[R.ObservedArrivals];
                const auto Pose=Plan.Sample(Slot,FinishAt(Slot));
                FVector2D Pixel;
                const FVector StripeNose(0.,Pose.y*100.,Animals[KindAt(Slot)]->NoseWorld().Z);
                if(Slot!=Order[R.ObservedArrivals] || Clock<FinishAt(Slot) ||
                   !ProjectWorldLocationToScreen(StripeNose,Pixel,false) || Pixel.X<Size.X*.03 || Pixel.X>Size.X*.97 ||
                   Pixel.Y<Size.Y*.07 || Pixel.Y>Size.Y*.71){
                    Stop(R,FString::Printf(TEXT("Live crossing outside clear field: rank %d bib %d at %.1f, %.1f."),R.ObservedArrivals+1,Slot+1,Pixel.X,Pixel.Y));return;
                }
                Append(R,FString::Printf(TEXT("Live crossing %02d / %02d: bib %02d, %s, %.6f s, stripe %.2f %.2f px."),
                    R.ObservedArrivals+1,QACount,Slot+1,*NameAt(Slot),FinishAt(Slot),Pixel.X,Pixel.Y));
            }
            if(Arrivals.IsEmpty())Capture(TEXT("live-stripe"));
            else if(Arrivals.Num()<QACount)Capture(TEXT("live-arrivals"));
            else if(FinishBoardTime>.35)Capture(TEXT("all-finishers"));
        }
        if(LastShot==7 && Remaining<18. && Remaining>10. && !QAFrames.Contains(TEXT("front-three"))){
            double Pixels=0.;
            const int Count=FMath::Min(3,Order.Num());
            for(int Rank=0;Rank<Count;++Rank){
                const int Slot=Order[Rank];FVector2D Bib,Nose;
                if(NumberPosition(Slot,Bib) && ProjectWorldLocationToScreen(Animals[KindAt(Slot)]->NoseWorld(),Nose,false))
                    Pixels+=(Nose-Bib).Size();
            }
            if(R.Pending.IsEmpty())Append(R,FString::Printf(TEXT("Home straight at %.2f m: leading %d mean projected bib-to-muzzle %.1f screen pixels."),LeaderDistance,Count,Pixels/Count));
            Capture(TEXT("front-three"));
        }
        return;
    }
    if(Page==EEventPage::Photo){
        if(R.ObservedArrivals!=QACount || FinishBoardTime<4.49){
            Stop(R,TEXT("Photo replay started before the last finisher was shown."));return;
        }
        if(Clock<WinnerSeconds-.4)Capture(TEXT("photo-approach"));
        if(bPhotoHold&&FreezeSeconds>0. && !QAFrames.Contains(TEXT("photo-line")) && R.Pending.IsEmpty()){
            const auto Finish=Plan.Ranking(Plan.Duration());
            const double WinX=Animals[KindAt(Finish[0])]->NoseWorld().X,NextX=Animals[KindAt(Finish[1])]->NoseWorld().X;
            Append(R,FString::Printf(TEXT("At shutter: winning muzzle %.2f cm from finish plane; second muzzle %.2f cm."),WinX,NextX));
            const int JumpSlot=KindAt(Finish[0])==6?Finish[0]:KindAt(Finish[1])==6?Finish[1]:INDEX_NONE;
            if(IncidentSlot!=JumpSlot){Stop(R,TEXT("Unexpected action inset subject at photo finish."));return;}
            if(JumpSlot!=INDEX_NONE){
                const FTransform View=Strip->GetComponentTransform();
                const double TanX=FMath::Tan(FMath::DegreesToRadians(Strip->FOVAngle*.5)),TanY=TanX*9./16.;
                double Upper=1.,Lower=0.,Edge=0.;
                auto CheckPoint=[&](const FVector& Point){
                    const FVector Local=View.InverseTransformPosition(Point);
                    const double Depth=FMath::Max(1.,Local.X);
                    const double Y=.5-Local.Z/(2.*Depth*TanY);
                    Upper=FMath::Min(Upper,Y);Lower=FMath::Max(Lower,Y);
                    Edge=FMath::Max(Edge,FMath::Abs(Local.Y)/(Depth*TanX));
                };
                const auto* JumpRunner=Animals[6].Get();
                CheckPoint(JumpRunner->GetActorLocation());CheckPoint(JumpRunner->NoseWorld());
                TInlineComponentArray<USkinnedMeshComponent*> Skins(JumpRunner);
                for(const auto* Skin:Skins){
                    if(!Skin->IsRegistered() || !Skin->IsVisible() || !Skin->DoesSocketExist(TEXT("hand_L")))continue;
                    for(FName Name:{FName("head"),FName("hand_L"),FName("hand_R")})CheckPoint(Skin->GetSocketLocation(Name)+FVector(0.,0.,14.));
                }
                Append(R,FString::Printf(TEXT("Photo jump inset: actual nose, ground, helmet and hands within %.1f..%.1f percent of picture height."),Upper*100.,Lower*100.));
                if(Upper<.035 || Lower>.99 || Edge>.99){Stop(R,TEXT("Jump clipped by supplementary finish lens."));return;}
            }
            Capture(TEXT("photo-line"));
        }
        if(LastShot==12 && Clock>WinnerSeconds+.45)Capture(TEXT("photo-reaction"));
        return;
    }
    if(Page!=EEventPage::Results){Stop(R,TEXT("Unexpected page during managed race."));return;}
    if(!Capture(TEXT("result")))return;
    if(R.Step==20){
        TArray<FString> Required={TEXT("01-personal"),TEXT("02-admin"),TEXT("03-choices"),TEXT("04-locked"),TEXT("05-roster"),
            TEXT("grid"),TEXT("split-first"),TEXT("split-last"),TEXT("overview"),TEXT("curve"),TEXT("tumble"),TEXT("drone"),TEXT("sprint"),
            TEXT("all-finishers"),TEXT("photo-approach"),TEXT("photo-line"),TEXT("result")};
        if(QACount>2)Required.Add(TEXT("split-middle"));
        if(Plan.rulesVersion>=7){Required.Add(TEXT("tumble-approach"));Required.Add(TEXT("tumble-airborne"));}
        for(const TCHAR* Key:{TEXT("broadcast-main"),TEXT("broadcast-encore-1"),TEXT("broadcast-encore-2"),TEXT("broadcast-finale"),
            TEXT("line-duel"),TEXT("photo-reaction")})Required.Add(Key);
        if(QACount>=4)Required.Add(TEXT("broadcast-inset"));
        for(const TCHAR* Key:{TEXT("lap-bell"),TEXT("broadcast-encore-3"),TEXT("broadcast-encore-4"),TEXT("rival-1"),TEXT("response-1"),TEXT("rival-2"),TEXT("response-2"),
            TEXT("tumble-brace"),TEXT("tumble-hands"),TEXT("tumble-knees"),TEXT("tumble-rise"),TEXT("tumble-lift")})Required.Add(Key);
        if(R.LeadChanges<2){Stop(R,TEXT("Fewer than two sustained mid-race changes of leader."));return;}
        for(const TCHAR* Key:{TEXT("midfield"),TEXT("midfield-late"),TEXT("tumble-split"),TEXT("tumble-rejoin"),TEXT("tumble-running")})Required.Add(Key);
        if(!R.bFilm){Required.Add(TEXT("chase"));Required.Add(TEXT("rider"));}
        for(int S=0;S<QACount;++S){
            Required.Add(FString::Printf(TEXT("intro-%02d"),S+1));
            if(R.bPortraits)Required.Add(FString::Printf(TEXT("portrait-%02d"),KindAt(S)+1));
            if(R.bActs)Required.Add(FString::Printf(TEXT("signature-%02d"),KindAt(S)+1));
        }
        for(const FString& Name:Required)if(!QAFrames.Contains(Name)){Stop(R,TEXT("Missing game shot: ")+Name);return;}
        if(R.SeenRanks.Num()!=QACount){Stop(R,TEXT("Opening ranking sweep did not cover every rank."));return;}
        std::vector<std::string> Names;std::string Error;derby::event::RacePlan Saved;double Resume=0.;
        if(!derby::event::LoadRecording(std::filesystem::path(*(RootPath/TEXT("last-race.odr"))),Saved,Names,Resume,Error) ||
           Saved.finish!=Plan.finish || Saved.types!=Plan.types || Resume<Plan.Duration()-.001 ||
           FinishGap<=0 || FinishGap>.016 || int(Names.size())!=QACount){Stop(R,TEXT("Race recording or photo order mismatch."));return;}
        for(int I=0;I<QACount;++I){
            if(NameAt(I)!=UTF8_TO_TCHAR(Names[I].c_str())||NameAt(I)!=TestName(KindAt(I))){Stop(R,TEXT("Restored race name mismatch."));return;}
            Append(R,FString::Printf(TEXT("Rank %02d  bib %02d  type %02d  %s  %.6f s"),I+1,Order[I]+1,
                KindAt(Order[I])+1,*NameAt(Order[I]),FinishAt(Order[I])));
        }
        Append(R,FString::Printf(TEXT("First two separated by %.3f ms. All %d opening scan ranks visited."),FinishGap*1000.,R.SeenRanks.Num()));
        if(R.bTimed)WriteTimings(R);
        Next();return;
    }
    if(Now-R.Changed<1.4)return;
    if(R.Step==21 && Click(TEXT("결승 장면 다시 보기"))){
        ++R.ReplayClicks;
        // A visible Windows rehearsal can lose pointer capture between press and release.
        // Retry the real Slate button if its live result page is still present.
        if(Page==EEventPage::Results && R.ReplayClicks<3){Append(R,TEXT("Result button release did not navigate; retrying the visible button."));return;}
        if(Page!=EEventPage::Photo || FMath::Abs(Clock-Plan.PhotoStart())>.001){Stop(R,TEXT("Result photo replay button failed."));return;}
        Stop(R,FString::Printf(TEXT("%d teams, %d checkpoints, %d native PNGs, podium, stable saved race and line replay."),
            QACount,QAFrames.Num(),R.Pictures),true);
    }
}
#else
void AEventControl::QA() {}
#endif
