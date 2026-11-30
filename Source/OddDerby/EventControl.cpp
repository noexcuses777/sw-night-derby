#include "EventControl.h"
#include "EventBoard.h"
#include "DerbyAudio.h"
#include "DerbyGates.h"
#include "DerbyRunner.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GameFramework/GameUserSettings.h"
#include "GenericPlatform/GenericApplication.h"
#include "Widgets/SWindow.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Hash/Blake3.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/EngineVersion.h"
#include "Serialization/JsonSerializer.h"
#include "ShaderPipelineCache.h"
#include "UnrealClient.h"
#include "Algo/AllOf.h"

namespace {
constexpr double IntroSeconds=2.8;
const TCHAR* Prefs=TEXT("OddDerby.StudentFestival");
FString Digest(const FString& Salt,const FString& Pin){
    FTCHARToUTF8 Bytes(*(Salt+TEXT("|")+Pin));
    auto Hash=FBlake3::HashBuffer(Bytes.Get(),Bytes.Length());
    for(int I=0;I<32768;++I)Hash=FBlake3::HashBuffer(Hash.GetBytes(),32);
    return LexToString(Hash);
}
FString Utf(const std::string& S){return FString(UTF8_TO_TCHAR(S.c_str()));}
}
void UEventViewport::OpeningSplit(bool Enabled){if(bOpeningSplit!=Enabled){bOpeningSplit=Enabled;LayoutPlayers();}}
void UEventViewport::LayoutPlayers(){
    Super::LayoutPlayers();
    if(bOpeningSplit && GameInstance && GameInstance->GetFirstGamePlayer()){
        auto* Player=GameInstance->GetFirstGamePlayer();Player->Origin=FVector2D(0,.30);Player->Size=FVector2D(1,.70);
    }
}
AEventGameMode::AEventGameMode(){PlayerControllerClass=AEventControl::StaticClass();DefaultPawnClass=nullptr;HUDClass=nullptr;}
AEventControl::AEventControl(){
    bAutoManageActiveCameraTarget=false;bShowMouseCursor=true;Audio=CreateDefaultSubobject<UDerbyAudio>("FestivalAudio");
}
void AEventControl::BeginPlay(){
    Super::BeginPlay();
    const auto Local=FPlatformMisc::GetEnvironmentVariable(TEXT("LOCALAPPDATA"));
    const FString SaveBase=Local.IsEmpty()?FPaths::ProjectSavedDir():Local/TEXT("OddDerby/Saved");
    RootPath=SaveBase/TEXT("Festival/HorseCup");
#if UE_BUILD_DEVELOPMENT
    if(FParse::Value(FCommandLine::Get(),TEXT("FestivalCheck="),QACount)){
        QACount=FMath::Clamp(QACount,2,derby::event::MaxEntrants);
        QAPath=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Workshop/Festival")/FGuid::NewGuid().ToString(EGuidFormats::Digits));
        RootPath=QAPath;
    }
#endif
    IFileManager::Get().MakeDirectory(*RootPath,true);
    FString Credentials;
    if(FFileHelper::LoadFileToString(Credentials,*(RootPath/TEXT("operator.key"))))Credentials.TrimStartAndEnd().Split(TEXT("."),&PinSalt,&PinHash);
    bRaceSaved=IFileManager::Get().FileExists(*(RootPath/TEXT("last-race.odr")));
    FString Data;TArray<TSharedPtr<FJsonValue>> Entries;
    if(FFileHelper::LoadFileToString(Data,*(FPaths::ProjectContentDir()/TEXT("Data/entrants.json"))) &&
        FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Data),Entries)){
        for(const auto& Value:Entries){auto O=Value->AsObject();if(O){Kinds.Add(O->GetStringField(TEXT("name")));Bios.Add(O->GetStringField(TEXT("profile")));}}
    }
    Lobby.SetCatalog(Kinds,Bios);
    if(HasPin()&&IFileManager::Get().FileExists(*(RootPath/TEXT("registration.bin")))){
        bRoomOpen=Lobby.RestoreRegistration(RootPath/TEXT("registration.bin"),Notice);
        if(bRoomOpen)DesiredPlayers=Lobby.Capacity();
    }
    Lens=GetWorld()->SpawnActor<ACameraActor>();SetViewTarget(Lens);Lens->GetCameraComponent()->bConstrainAspectRatio=false;
    Lens->GetCameraComponent()->bOverrideAspectRatioAxisConstraint=true;
    Lens->GetCameraComponent()->AspectRatioAxisConstraint=AspectRatio_MaintainXFOV;
    Gates=GetWorld()->SpawnActor<ADerbyGates>();
    StripTarget=NewObject<UTextureRenderTarget2D>(this);
    StripTarget->RenderTargetFormat=RTF_RGBA8_SRGB;StripTarget->ClearColor=FLinearColor::Black;
    DetailTarget=NewObject<UTextureRenderTarget2D>(this);
    DetailTarget->RenderTargetFormat=RTF_RGBA8_SRGB;
    SmallFieldTarget=NewObject<UTextureRenderTarget2D>(this);
    SmallFieldTarget->RenderTargetFormat=RTF_RGBA8_SRGB;
    SizeBroadcastTargets();
    Strip=NewObject<USceneCaptureComponent2D>(Lens);Lens->AddInstanceComponent(Strip);Strip->RegisterComponent();
    Strip->TextureTarget=StripTarget;Strip->bCaptureEveryFrame=false;Strip->bCaptureOnMovement=false;Strip->bAlwaysPersistRenderingState=true;
    Strip->CaptureSource=ESceneCaptureSource::SCS_FinalColorLDR;Strip->ShowFlags.SetMotionBlur(false);Strip->ShowFlags.SetScreenSpaceReflections(false);
    Strip->PostProcessSettings.bOverride_AutoExposureMethod=true;Strip->PostProcessSettings.AutoExposureMethod=AEM_Manual;
    Strip->PostProcessSettings.bOverride_AutoExposureApplyPhysicalCameraExposure=true;Strip->PostProcessSettings.AutoExposureApplyPhysicalCameraExposure=false;
    TArray<FDerbyRig> Rigs;FString Why;
    if(FDerbyRig::Load(Rigs,Why)&&Rigs.Num()==derby::event::MaxEntrants&&Kinds.Num()==Rigs.Num()){
        for(int I=0;I<Rigs.Num();++I){auto* R=GetWorld()->SpawnActor<ADerbyRunner>();Animals.Add(R);
            if(R&&R->Bind(Rigs[I],I)){++ReadyModels;R->SetBib(I+1);}
            if(R)R->SetActorHiddenInGame(I!=0);
        }
    }
    if(ReadyModels!=derby::event::MaxEntrants)Notice=TEXT("출전자 자산을 열 수 없습니다. 전체 Windows 폴더를 확인하세요.");
    if(QAPath.IsEmpty()){
        GConfig->GetFloat(Prefs,TEXT("Music"),MusicGain,GGameUserSettingsIni);GConfig->GetFloat(Prefs,TEXT("Effects"),EffectsGain,GGameUserSettingsIni);
        GConfig->GetFloat(Prefs,TEXT("Fov"),Fov,GGameUserSettingsIni);GConfig->GetBool(Prefs,TEXT("Mute"),bMuted,GGameUserSettingsIni);
        GConfig->GetFloat(Prefs,TEXT("Shake"),CameraShake,GGameUserSettingsIni);GConfig->GetBool(Prefs,TEXT("Blur"),bBlur,GGameUserSettingsIni);
    }
    FInputModeGameAndUI Input;Input.SetHideCursorDuringCapture(false);SetInputMode(Input);
    if(GEngine&&GEngine->GameViewport){Board=SNew(SEventBoard).Host(this);GEngine->GameViewport->AddViewportWidgetContent(Board.ToSharedRef(),10);}
    RenderStart=FPlatformTime::Seconds();SetMix();Audio->SetMusic(EDerbyMusic::Menu);PoseAndFilm(0);
}
void AEventControl::EndPlay(const EEndPlayReason::Type Why){
    if(OnTrack()&&Page!=EEventPage::Photo&&!bRestoring)SaveHeat();
    SetSplit(false);Lobby.Close();
    if(Board&&GEngine&&GEngine->GameViewport)GEngine->GameViewport->RemoveViewportWidgetContent(Board.ToSharedRef());
    Board.Reset();Super::EndPlay(Why);
}
bool AEventControl::Busy(int32 Kind)const{for(const auto& S:Lobby.Seats())if(S.Kind==Kind)return true;return false;}
bool AEventControl::HasPin()const{return !PinSalt.IsEmpty()&&PinHash.Len()==64;}
bool AEventControl::OnTrack()const{return Page==EEventPage::Intro||Page==EEventPage::Race||Page==EEventPage::Photo;}
int32 AEventControl::KindAt(int32 Slot)const{return RaceKinds.IsValidIndex(Slot)?RaceKinds[Slot]:0;}
FString AEventControl::NameAt(int32 Slot)const{return RegisteredNames.IsValidIndex(Slot)?RegisteredNames[Slot]:FString();}
double AEventControl::FinishAt(int32 Slot)const{return Slot>=0&&Slot<int(Plan.finish.size())?Plan.finish[Slot]:0.;}
void AEventControl::Refresh(){if(Board)Board->Refresh();}
void AEventControl::Go(EEventPage To){Page=To;StageTime=0;LastShot=-1;IncidentSlot=INDEX_NONE;bActionMain=false;SetSplit(false);Refresh();}
void AEventControl::SetSplit(bool Enabled){
    if(bSplit==Enabled)return;bSplit=Enabled;LastStrip=-1.;
    if(GEngine)if(auto* View=Cast<UEventViewport>(GEngine->GameViewport))View->OpeningSplit(Enabled);
    Refresh();
}
void AEventControl::SetMix(){Audio->SetMix(1.f,MusicGain,EffectsGain,bMuted);}
void AEventControl::SizeBroadcastTargets(){
    int W=0,H=0;GetViewportSize(W,H);
    if(W<16 || H<16){W=1920;H=1080;}
    if(CaptureWindow==FIntPoint(W,H))return;
    CaptureWindow=FIntPoint(W,H);
    auto Fit=[](UTextureRenderTarget2D* Image,int Width,int Height){
        if(!Image->GetResource())Image->InitAutoFormat(Width,Height);
        else if(Image->SizeX!=Width || Image->SizeY!=Height)Image->ResizeTarget(Width,Height);
    };
    const float Scale=FMath::Min(W/1440.f,H/810.f);
    const int Wide=FMath::Min(W,2560);
    Fit(StripTarget,Wide,FMath::Max(1,FMath::RoundToInt(.30*H*Wide/W)));
    const int DetailWidth=FMath::Clamp(FMath::CeilToInt(540.f*Scale/16.f)*16,512,1280);
    const int FieldWidth=FMath::Clamp(FMath::CeilToInt(315.f*Scale/16.f)*16,320,768);
    Fit(DetailTarget,DetailWidth,DetailWidth*9/16);
    Fit(SmallFieldTarget,FieldWidth,FieldWidth*9/16);
    LastStrip=-1.;
}
void AEventControl::SavePreferences(){
    SetMix();if(!QAPath.IsEmpty())return;
    GConfig->SetFloat(Prefs,TEXT("Music"),MusicGain,GGameUserSettingsIni);GConfig->SetFloat(Prefs,TEXT("Effects"),EffectsGain,GGameUserSettingsIni);
    GConfig->SetFloat(Prefs,TEXT("Fov"),Fov,GGameUserSettingsIni);GConfig->SetBool(Prefs,TEXT("Mute"),bMuted,GGameUserSettingsIni);
    GConfig->SetFloat(Prefs,TEXT("Shake"),CameraShake,GGameUserSettingsIni);GConfig->SetBool(Prefs,TEXT("Blur"),bBlur,GGameUserSettingsIni);GConfig->Flush(false,GGameUserSettingsIni);
}
void AEventControl::Submit(const FString& Text){
    if(Page==EEventPage::Pin){
        if(FPlatformTime::Seconds()<LockUntil){Notice=TEXT("잠시 후 다시 시도하세요.");return;}
        const FString Pin=Text.TrimStartAndEnd();
        if(Pin.Len()!=6||!Pin.IsNumeric()||!Algo::AllOf(Pin,[](TCHAR C){return C>='0'&&C<='9';})){Notice=TEXT("0부터 9까지 숫자 6자리를 입력하세요.");return;}
        if(!HasPin()){
            const FString Salt=FGuid::NewGuid().ToString(EGuidFormats::Digits),Hash=Digest(Salt,Pin);
            if(!FFileHelper::SaveStringToFile(Salt+TEXT(".")+Hash,*(RootPath/TEXT("operator.key")))){Notice=TEXT("운영 PIN을 저장할 수 없습니다.");return;}
            PinSalt=Salt;PinHash=Hash;
        }else if(Digest(PinSalt,Pin)!=PinHash){
            if(++WrongPins>=5){LockUntil=FPlatformTime::Seconds()+24.;WrongPins=0;}
            Notice=TEXT("운영 PIN을 확인하세요.");return;
        }
        WrongPins=0;bAdmin=true;Notice.Empty();
        if(bRoomOpen&&Lobby.IsFrozen())Lobby.Reopen();
        Go(EEventPage::Admin);return;
    }
    if(Page==EEventPage::Name){
        FString Error;if(!Lobby.Confirm(LocalOwner,Text,Error)){Notice=Error;return;}
        Notice=Text.TrimStartAndEnd()+TEXT(" 등록 완료");LocalOwner.Empty();Go(EEventPage::Home);
    }
}
void AEventControl::Do(FName Cmd,int32 I){
    if(!bReady&&Cmd!="Quit")return;
    if(Cmd=="Cycle")Cmd="Cam";
    if(Cmd=="Quit"){UKismetSystemLibrary::QuitGame(this,this,EQuitPreference::Quit,false);return;}
    if(Cmd=="Mute"){bMuted=!bMuted;SavePreferences();Refresh();return;}
    if(Cmd=="Back"){
        Notice.Empty();
        if(Page==EEventPage::Name){FString Error;Lobby.ReleaseOwn(LocalOwner,Error);Go(EEventPage::Join);}
        else if(Page==EEventPage::Reset&&bAdmin)Go(EEventPage::Admin);
        else if(Page==EEventPage::Personal){Go(PersonalBack);StageTime=PersonalTime;}
        else if(OnTrack())Do("Pause");
        else Do("Home");return;
    }
    Notice.Empty();
    if(Cmd=="Home"){
        if(!LocalOwner.IsEmpty()){FString E;Lobby.ReleaseOwn(LocalOwner,E);LocalOwner.Empty();}
        bAdmin=false;bPaused=false;Preview=0;Audio->SetAudioPaused(false);Audio->SetMusic(EDerbyMusic::Menu);Go(EEventPage::Home);return;
    }
    if(Cmd=="Admin"){Go(bAdmin?EEventPage::Admin:EEventPage::Pin);return;}
    if(Cmd=="Join"&&bRoomOpen&&!Lobby.IsFrozen()){bAdmin=false;LocalOwner=FEventLobby::NewToken();Go(EEventPage::Join);return;}
    if(Cmd=="Choose"&&Page==EEventPage::Join&&Kinds.IsValidIndex(I)){
        if(Lobby.Reserve(LocalOwner,I,Notice)){Preview=I;Go(EEventPage::Name);}else Refresh();return;
    }
    if(Cmd=="Personal"){PersonalBack=Page;PersonalTime=StageTime;Go(EEventPage::Personal);return;}
    if(Page==EEventPage::Personal){
        if(Cmd=="Music")MusicGain=FMath::Clamp(MusicGain+I*.1f,0.f,1.f);
        if(Cmd=="Fx")EffectsGain=FMath::Clamp(EffectsGain+I*.1f,0.f,1.f);
        if(Cmd=="Fov")Fov=FMath::Clamp(Fov+5*I,40.f,90.f);
        if(Cmd=="Blur")bBlur=!bBlur;
        if(Cmd=="Shake")CameraShake=CameraShake>.5f?0.f:1.f;
        auto* Settings=GEngine?GEngine->GetGameUserSettings():nullptr;
        if(Settings){
            if(Cmd=="ScreenRes"){
                const auto Current=Settings->GetScreenResolution();
                const FIntPoint Sizes[]={{1024,768},{1280,720},{1280,800},{1920,1080},{1920,1200},{2560,1440}};
                int Next=0;
                for(int N=0;N<UE_ARRAY_COUNT(Sizes);++N)if(Current==Sizes[N]){Next=(N+1)%UE_ARRAY_COUNT(Sizes);break;}
                Settings->SetScreenResolution(Sizes[Next]);
                Settings->ApplyResolutionSettings(false);Settings->ConfirmVideoMode();
            }else if(Cmd=="FitDisplay" && GEngine->GameViewport && GEngine->GameViewport->GetWindow().IsValid()){
                auto Window=GEngine->GameViewport->GetWindow();
                const FVector2D Position=Window->GetPositionInScreen(),Size=Window->GetSizeInScreen();
                FDisplayMetrics Displays;FDisplayMetrics::RebuildDisplayMetrics(Displays);
                const FMonitorInfo* Monitor=nullptr;
                double Best=0.;
                for(const auto& Candidate:Displays.MonitorInfo){
                    const auto& Rect=Candidate.DisplayRect;
                    const double W=FMath::Min(Position.X+Size.X,double(Rect.Right))-FMath::Max(Position.X,double(Rect.Left));
                    const double H=FMath::Min(Position.Y+Size.Y,double(Rect.Bottom))-FMath::Max(Position.Y,double(Rect.Top));
                    if(W>0. && H>0. && W*H>Best){Best=W*H;Monitor=&Candidate;}
                }
                if(Monitor){
                    const auto Rect=Monitor->DisplayRect;
                    Settings->SetFullscreenMode(EWindowMode::WindowedFullscreen);
                    Settings->SetScreenResolution(FIntPoint(Rect.Right-Rect.Left,Rect.Bottom-Rect.Top));
                    Settings->ApplyResolutionSettings(false);Settings->ConfirmVideoMode();
                    Window->MoveWindowTo(FVector2D(Rect.Left,Rect.Top));
                }
            }else if(Cmd=="FullScreen"){
                Settings->SetFullscreenMode(Settings->GetFullscreenMode()==EWindowMode::Windowed?EWindowMode::WindowedFullscreen:EWindowMode::Windowed);
                Settings->ApplyResolutionSettings(false);Settings->ConfirmVideoMode();
            }else if(Cmd=="Quality"){
                const int Old=Settings->GetOverallScalabilityLevel();
                const int Level=(Old+1)%4;
                const float Scales[]={74.f,85.f,100.f,100.f};
                Settings->SetOverallScalabilityLevel(Level);Settings->SetResolutionScaleValueEx(Scales[Level]);Settings->ApplyNonResolutionSettings();
            }else if(Cmd=="VSync"){Settings->SetVSyncEnabled(!Settings->IsVSyncEnabled());Settings->ApplyNonResolutionSettings();}
            if(QAPath.IsEmpty())Settings->SaveSettings();
        }
        SavePreferences();Refresh();return;
    }
    if(bAdmin && (Page==EEventPage::Admin||Page==EEventPage::Reset)){
        if(Cmd=="Capacity"){
            const int N=FMath::Clamp(DesiredPlayers+I,2,derby::event::MaxEntrants);if(!bRoomOpen||Lobby.SetCapacity(N,Notice))DesiredPlayers=N;
        }else if(Cmd=="Open"||Cmd=="Clear"){
            if(Cmd=="Clear"){if(Page!=EEventPage::Reset)return;Lobby.Close();}
            Lobby.Open(DesiredPlayers);bRoomOpen=true;Go(EEventPage::Admin);
        }else if(Cmd=="Release")Lobby.ReleaseLocal(I,Notice);
        else if(Cmd=="Lan"){Lobby.StartLan(Notice);}
        else if(Cmd=="Internet"){Lobby.StartOnline(Notice);}
        else if(Cmd=="LanOff"){Lobby.StopHosting();Notice.Empty();}
        else if(Cmd=="Copy"){FPlatformApplicationMisc::ClipboardCopy(*Lobby.JoinUrl());Notice=TEXT("접속 주소를 복사했습니다.");}
        else if(Cmd=="Reset"){Go(EEventPage::Reset);}
        else if(Cmd=="Start"){StartHeat();}
        else if(Cmd=="Restore"){RestoreHeat();}
        Refresh();return;
    }
    if(OnTrack() && Cmd=="Pause"){bPaused=!bPaused;Audio->SetAudioPaused(bPaused);Refresh();return;}
    if(OnTrack() && bPaused && Cmd=="Leave"){if(!SaveHeat())return;Do("Home");return;}
    if(Page==EEventPage::Race){
        if(Cmd=="Cam"){CameraMode=FMath::Clamp(I,0,2);LastShot=-1;SetSplit(false);Refresh();}
        if(Cmd=="Target"&&RaceKinds.Num()){Target=(Target+I+RaceKinds.Num())%RaceKinds.Num();LastShot=-1;}
        if(Cmd=="Return"){Target=Order.IsEmpty()?0:Order[0];LastShot=-1;}
    }
    if(Page==EEventPage::Results && Cmd=="Replay"){Clock=0;StageRunners();bRestoring=true;Go(EEventPage::Intro);Audio->SetMusic(EDerbyMusic::Parade);}
    else if(Page==EEventPage::Results && Cmd=="Photo")PresentPhoto();
    else if(Page==EEventPage::Photo && Cmd=="Results"){Clock=Plan.Duration();UpdateOrder();Audio->SetAudioPaused(false);Audio->SetMusic(EDerbyMusic::Win);Go(EEventPage::Results);}
}
void AEventControl::SetupInputComponent(){
    Super::SetupInputComponent();auto Bind=[this](FKey K,FName Cmd,int I=0){
        FInputKeyBinding B(FInputChord(K),IE_Pressed);
        B.KeyDelegate.GetDelegateForManualSet().BindLambda([this,Cmd,I]{Do(Cmd,Cmd=="Cycle"?(CameraMode+1)%3:I);});
        InputComponent->KeyBindings.Add(MoveTemp(B));};
    Bind(EKeys::One,"Cam",0);Bind(EKeys::Two,"Cam",1);Bind(EKeys::Three,"Cam",2);
    Bind(EKeys::E,"Target",1);Bind(EKeys::Q,"Target",-1);Bind(EKeys::F,"Return");Bind(EKeys::M,"Mute");
    Bind(EKeys::SpaceBar,"Pause");Bind(EKeys::Escape,"Back");Bind(EKeys::C,"Cycle");
}
void AEventControl::StageRunners(){
    Arrivals.Reset();FinishBoardTime=0.;
    TArray<double> Lanes,HalfWidths;
    for(int S=0;S<RaceKinds.Num();++S){Animals[KindAt(S)]->SetBib(S+1);Lanes.Add(Plan.Sample(S,0).y);HalfWidths.Add(derby::event::RunnerHalfWidth(KindAt(S)));}
    Gates->PrepareLanes(Lanes,HalfWidths);Target=0;CameraMode=0;IntroSlot=0;bPaused=false;bFinalScore=false;bArrival=false;bPhotoHold=false;LastShot=-1;
    UpdateOrder();Audio->ResetPlayback();SetMix();Audio->SetAudioPaused(false);
}
void AEventControl::StartHeat(){
    if(ReadyModels!=derby::event::MaxEntrants||!Lobby.Freeze(Notice))return;
    RegisteredNames.Reset();RaceKinds.Reset();std::vector<int> Types;
    for(const auto& Seat:Lobby.Seats()){RegisteredNames.Add(Seat.HorseName);RaceKinds.Add(Seat.Kind);Types.push_back(Seat.Kind);}
    uint32 Seed=FGuid::NewGuid().A;
#if UE_BUILD_DEVELOPMENT
    if(!QAPath.IsEmpty()){
        Seed=20261218u;
        FParse::Value(FCommandLine::Get(),TEXT("FestivalSeed="),Seed);
    }
#endif
    Plan=derby::event::MakePlan(Types,Seed);
    Plan.engine=TCHAR_TO_UTF8(*FEngineVersion::Current().ToString());Clock=0;bRestoring=false;
    if(Plan.types.size()!=Types.size()){Notice=TEXT("경주를 준비할 수 없습니다.");Lobby.Reopen();return;}
    if(!SaveHeat()){Lobby.Reopen();return;}
    bAdmin=false;StageRunners();Go(EEventPage::Intro);Audio->SetMusic(EDerbyMusic::Parade);
}
bool AEventControl::SaveHeat(){
    if(Plan.types.empty())return true;
    std::vector<std::string> Names;for(const auto& N:RegisteredNames)Names.emplace_back(TCHAR_TO_UTF8(*N));
    std::string Why;double T=Page==EEventPage::Photo?Plan.Duration():Clock;
    if(!derby::event::SaveRecording(std::filesystem::path(*(RootPath/TEXT("last-race.odr"))),Plan,Names,T,Why)){Notice=TEXT("경기를 저장하지 못했습니다. ")+Utf(Why);return false;}
    bRaceSaved=true;NextSave=Clock+12;return true;
}
bool AEventControl::RestoreHeat(){
    std::vector<std::string> Names;std::string Why;derby::event::RacePlan Stored;double T=0;
    if(!derby::event::LoadRecording(std::filesystem::path(*(RootPath/TEXT("last-race.odr"))),Stored,Names,T,Why)){Notice=TEXT("저장된 경기 열기 실패. ")+Utf(Why);return false;}
    Plan=std::move(Stored);RegisteredNames.Reset();RaceKinds.Reset();
    for(const auto& N:Names)RegisteredNames.Add(Utf(N));for(auto K:Plan.types)RaceKinds.Add(K);
    if(bRoomOpen && !Lobby.IsFrozen()){
        FString FreezeError;if(!Lobby.Freeze(FreezeError))Lobby.StopHosting();
    }
    Clock=T;bRestoring=false;bAdmin=false;StageRunners();
    const bool End=T>=Plan.Duration()-.001;
    bArrival=Clock>=WinnerSeconds;
    for(int Slot:Order)if(FinishAt(Slot)<=Clock)Arrivals.Add(Slot);
    bFinalScore=Remaining<=240.;
    Go(End?EEventPage::Results:EEventPage::Race);
    Audio->SetMusic(End?EDerbyMusic::Win:bFinalScore?EDerbyMusic::Final:EDerbyMusic::Race,Clock);
    return true;
}
void AEventControl::UpdateOrder(){
    Order.Reset();if(Plan.types.empty())return;
    for(int Slot:Plan.Ranking(Clock))Order.Add(Slot);
    Remaining=FMath::Max(0.,Plan.RaceDistance()-Plan.Sample(Order[0],Clock).distance);WinnerSeconds=Plan.WinnerTime();
    const auto Final=Plan.Ranking(Plan.Duration());FinishGap=Plan.finish[Final[1]]-Plan.finish[Final[0]];
}
void AEventControl::PresentPhoto(){
    Clock=Plan.PhotoStart();FreezeSeconds=0;bPhotoHold=false;bPaused=false;CameraMode=0;UpdateOrder();Go(EEventPage::Photo);
    Audio->ResetPlayback();SetMix();Audio->SetMusic(EDerbyMusic::Final,Clock);Audio->SetRaceAmbience(0,false);
}
void AEventControl::Advance(float Dt){
    StageTime+=Dt;
    if(Page==EEventPage::Intro){
        IntroSlot=FMath::Min(RaceKinds.Num()-1,FMath::FloorToInt(StageTime/IntroSeconds));
        const double EndOfParade=RaceKinds.Num()*IntroSeconds;
        if(StageTime-Dt<EndOfParade-.22 && StageTime>=EndOfParade-.22)Audio->FadeParade(EndOfParade-StageTime);
        if(StageTime>=EndOfParade && !bArrival){bArrival=true;Audio->SetMusic(EDerbyMusic::Countdown);}
        if(StageTime>=EndOfParade+2.2){bArrival=false;Clock=0;Go(EEventPage::Race);Audio->SetMusic(EDerbyMusic::Race);Audio->PlayCue("Gate",FVector::ZeroVector,false);}
        return;
    }
    if(Page==EEventPage::Photo){
        if(!bPhotoHold && Clock+Dt*.18>=WinnerSeconds){bPhotoHold=true;FreezeSeconds=.8;Clock=WinnerSeconds;}
        else if(FreezeSeconds>0)FreezeSeconds=FMath::Max(0.,FreezeSeconds-Dt);
        else Clock+=Dt*.18;
        UpdateOrder();if(Clock>=Plan.PhotoEnd())Do("Results");return;
    }
    if(Page!=EEventPage::Race)return;
    if(Arrivals.Num()==RaceKinds.Num()){
        FinishBoardTime+=Dt;
        if(FinishBoardTime>=4.5)PresentPhoto();
        return;
    }
    const double Before=Clock, OldRemaining=Remaining;
    Clock=FMath::Min(Plan.Duration(),Clock+Dt);UpdateOrder();
    const bool TwoLaps=Plan.rulesVersion>=6;
    if(TwoLaps && OldRemaining>derby::CourseLength && Remaining<=derby::CourseLength){
        Audio->PlayCue("LapBell",FVector::ZeroVector,false);
    }
    float Reaction=0.f;
    if(Remaining<=240&&!bFinalScore){bFinalScore=true;Audio->SetMusic(EDerbyMusic::Final,Clock);}
    for(const auto& E:Plan.events){
        const int K=KindAt(E.slot);
        const bool SplitShell=K==7 && E.kind==derby::event::CueKind::Tumble;
        auto CueAt=[&](double Fraction,FName Sound,float Level=.48f){
            const double At=E.TimeAtProgress(Fraction);
            if(Before<At && Clock>=At)Audio->PlayActionCue(Sound,Animals[K]->GetActorLocation(),TwoLaps && CameraMode==0,Level);
        };
        if(E.kind==derby::event::CueKind::LineBeat)continue; // The shared finish bell marks the judged crossing.
        if(TwoLaps && Clock>=E.start && Clock<E.start+E.duration){
            const double T=E.Progress(Clock);
            auto Swell=[T](double A,double B,double C,double D){
                return static_cast<float>(FMath::SmoothStep(A,B,T)*(1.-FMath::SmoothStep(C,D,T)));
            };
            Reaction=FMath::Max(Reaction,Swell(.35,.56,.71,1.));
        }
        if(E.kind==derby::event::CueKind::Rival){CueAt(.38,"Cheer",.36f);continue;}
        if(E.kind==derby::event::CueKind::Response){CueAt(.41,"Tack",.36f);CueAt(.63,"Cheer",.31f);continue;}
        if(K==8 && (E.kind==derby::event::CueKind::Signature || E.kind==derby::event::CueKind::Encore)){
            CueAt(.13,"Tack",.32f);
            CueAt(.15,"TwinJet",.72f);
            continue;
        }
        if(E.kind==derby::event::CueKind::Encore){
            switch(K){
                case 1: CueAt(.53,"Gag04"); break;
                case 3: CueAt(.31,"Gag04"); CueAt(.69,"Tack"); break;
                case 4: CueAt(.56,"Gag07"); break;
                case 5: CueAt(.33,"Tack"); CueAt(.64,"Tack"); break;
                case 6: CueAt(.47,"Tack"); CueAt(.82,"Tack"); break;
                case 7: CueAt(.39,"Gag02"); CueAt(.66,"Tack"); break;
                case 11: CueAt(.47,"Gag06"); CueAt(.80,"Tack"); break;
                case 12: CueAt(.46,"Gag06"); break;
                case 13: CueAt(.51,"Tack"); break;
                case 14: CueAt(.52,"Tack"); CueAt(.84,"Tack"); break;
                default: CueAt(.51,"Gag04"); break;
            }
            continue;
        }
        if(SplitShell){
            if(TwoLaps){
                CueAt(.16,"ShellSeam",.52f);
                CueAt(.24,"TurfBrace",.38f);CueAt(.31,"TurfBrace",.49f);
                CueAt(.325,"ShellGround",.44f);CueAt(.405,"ShellGround",.55f);
                CueAt(.89,"ShellLatch",.59f);
                continue;
            }
            CueAt(.19,FName("Gag02")); // The paper seam parts before either frame lands.
            CueAt(.36,FName("Hoof02"));
            CueAt(.41,FName("Hoof04"));
        }else{
            static const FName EncoreCues[]={FName("Gag06"),FName("Tack"),FName("Gag04")};
            const FName Sound=K>=12?EncoreCues[K-12]:FName(*FString::Printf(TEXT("Gag%02d"),1+K%8));
            CueAt(.42,Sound);
        }
        // The loose panel clicks home and the folding lid snaps shut after the
        // first cue. Use the race clock so pause/seeking cannot pile up hits.
        if((E.kind==derby::event::CueKind::Signature && (K==7 || K==8 || K>=12)) || (K==7 && E.kind==derby::event::CueKind::Tumble)){
            CueAt(K==7?.90:.89,FName("Tack"));
        }
    }
    Audio->SetActionMix(Reaction);
    if(!bArrival && Clock>=WinnerSeconds){bArrival=true;Audio->PlayCue("Finish",FVector::ZeroVector,false);Audio->PlayCue("Cheer",FVector::ZeroVector,false);}
    if(FMath::FloorToInt(Clock/3.)!=FMath::FloorToInt(Before/3.))Audio->PlayCue("Breath",Animals[KindAt(Target)]->GetActorLocation());
    if(!bRestoring&&Clock>=NextSave)SaveHeat();
    const int32 PreviouslyIn=Arrivals.Num();
    for(int32 Rank=PreviouslyIn;Rank<Order.Num();++Rank){
        const int32 Slot=Order[Rank];
        if(FinishAt(Slot)>Clock)break;
        Arrivals.Add(Slot);
    }
    if(PreviouslyIn!=Arrivals.Num()){
        Refresh();
        if(Arrivals.Num()==RaceKinds.Num()){
            if(!bRestoring)SaveHeat();
        }
    }
}
void AEventControl::PlayerTick(float Dt){
    Super::PlayerTick(Dt);if(!Lens)return;
    SizeBroadcastTargets();
    if(!bReady){
        ReadyFrames=FShaderPipelineCache::NumPrecompilesRemaining()==0?ReadyFrames+1:0;
        if(ReadyFrames<4 && FPlatformTime::Seconds()-RenderStart<40.)return;
        bReady=true;
    }
    if(Page!=EEventPage::Personal&&!bPaused){ViewClock+=Dt;if(OnTrack())Advance(Dt);else StageTime+=Dt;PoseAndFilm(Dt);}
    const uint64 Revision=Lobby.Revision();
    if(Lobby.TickOnline() && (Page==EEventPage::Admin || Page==EEventPage::Home))Refresh();
    if(Revision!=SeenRevision){
        SeenRevision=Revision;
        if(bRoomOpen && !Lobby.IsFrozen()){
            FString Error;if(!Lobby.SaveRegistration(RootPath/TEXT("registration.bin"),Error))Notice=Error;
        }
        if(Page==EEventPage::Join||Page==EEventPage::Admin||Page==EEventPage::Home)Refresh();
    }
#if UE_BUILD_DEVELOPMENT
    if(QACount)QA();
#endif
}
