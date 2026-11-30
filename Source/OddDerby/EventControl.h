#pragma once

#include "CoreMinimal.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "Core/EventRace.h"
#include "EventLobby.h"
#include "EventControl.generated.h"

class ADerbyRunner;
class ADerbyGates;
class ACameraActor;
class UDerbyAudio;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;
class SEventBoard;

UCLASS()
class ODDDERBY_API UEventViewport : public UGameViewportClient
{
    GENERATED_BODY()
public:
    virtual void LayoutPlayers() override;
    void OpeningSplit(bool Enabled);
private:
    bool bOpeningSplit=false;
};

UCLASS()
class ODDDERBY_API AEventGameMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    AEventGameMode();
};

enum class EEventPage : uint8 { Home, Pin, Admin, Reset, Join, Name, Personal, Intro, Race, Photo, Results };

UCLASS()
class ODDDERBY_API AEventControl : public APlayerController
{
    GENERATED_BODY()
public:
    AEventControl();
    void Do(FName Command,int32 Value=0);
    void Submit(const FString& Text);
    void Go(EEventPage Page);
    FEventLobby Lobby;
    TArray<FString> Kinds,Bios,RegisteredNames;
    TArray<int32> RaceKinds,Order;
    EEventPage Page=EEventPage::Home;
    int32 Preview=0,Target=0,CameraMode=0,IntroSlot=0,ScanRank=0;
    int32 DesiredPlayers=8,IncidentSlot=INDEX_NONE,ExchangeSlot=INDEX_NONE;
    double RaceLength() const {return Plan.RaceDistance();}
    FVector2D ActionInsetOrigin=FVector2D(18.,451.);
    double Clock=0.,StageTime=0.,Remaining=1200.,WinnerSeconds=0.,FinishGap=0.;
    TArray<int32> Arrivals;
    double FinishBoardTime=0.;
    float MusicGain=.78f,EffectsGain=.85f,Fov=57.f,CameraShake=1.f;
    bool bBlur=false,bActionMain=false,bRearReaction=false;
    bool bAdmin=false,bPaused=false,bMuted=false,bReady=false,bSplit=false,bRaceSaved=false,bRoomOpen=false;
    FString Notice,ShotName;
    FString NameAt(int32 Slot) const;
    int32 KindAt(int32 Slot) const;
    double FinishAt(int32 Slot) const;
    bool HasPin() const;
    bool Busy(int32 Kind) const;
    bool OnTrack() const;
    bool NumberPosition(int32 Slot,FVector2D& Screen) const;
    bool FinishMarker(int32 Place,int32& Slot,FVector2D& Screen) const;
    bool LockedFinishLens() const;
    UTextureRenderTarget2D* DetailTexture() const { return bActionMain?SmallFieldTarget.Get():DetailTarget.Get(); }
    UTextureRenderTarget2D* StripTexture() const { return StripTarget; }
protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void PlayerTick(float Dt) override;
    virtual void SetupInputComponent() override;
private:
    UPROPERTY() TObjectPtr<ACameraActor> Lens;
    UPROPERTY() TObjectPtr<USceneCaptureComponent2D> Strip;
    UPROPERTY() TObjectPtr<UTextureRenderTarget2D> StripTarget;
    UPROPERTY() TObjectPtr<UTextureRenderTarget2D> DetailTarget;
    UPROPERTY() TObjectPtr<UTextureRenderTarget2D> SmallFieldTarget;
    UPROPERTY() TObjectPtr<ADerbyGates> Gates;
    UPROPERTY() TObjectPtr<UDerbyAudio> Audio;
    UPROPERTY() TArray<TObjectPtr<ADerbyRunner>> Animals;
    TSharedPtr<SEventBoard> Board;
    derby::event::RacePlan Plan;
    FString LocalOwner,RootPath,QAPath,PinSalt,PinHash;
    double ViewClock=0.,RenderStart=0.,LastStrip=-1.,NextSave=0.,LockUntil=0.,LastQA=-1.;
    int32 ReadyFrames=0,WrongPins=0,ReadyModels=0,LastShot=-1,QACount=0;
    int32 LastMenuKind=INDEX_NONE;
    bool bFinalScore=false,bArrival=false,bPhotoHold=false,bRestoring=false;
    double FreezeSeconds=0.,PersonalTime=0.;
    FVector LastDroneBoom=FVector::ZeroVector;
    FVector FinishAimOffset=FVector::ZeroVector;
    FVector ActionAxis=FVector(.18,1.,.36);
    double HeldActionRange=0.;
    uint64 SeenRevision=0;
    TSet<FString> QAFrames;
    EEventPage PersonalBack=EEventPage::Home;
    void SetSplit(bool Enabled);
    void SizeBroadcastTargets();
    FIntPoint CaptureWindow=FIntPoint::ZeroValue;
    void StartHeat();
    void StageRunners();
    void PoseAndFilm(float Dt);
    void Film(float Dt,int32 Leader);
    void ActionView(const derby::event::Cue& Cue,bool ChooseAngle,double Aspect,FVector& Eye,FVector& Look,
                    const derby::event::Cue* Responder=nullptr);
    void Advance(float Dt);
    void PresentPhoto();
    void UpdateOrder();
    void SetMix();
    void SavePreferences();
    bool SaveHeat();
    bool RestoreHeat();
    void Refresh();
    void QA();
#if UE_BUILD_DEVELOPMENT
    void PhoneQA();
#endif
};
