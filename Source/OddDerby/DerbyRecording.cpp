#include "DerbyRecording.h"
#include "Async/Async.h"
#include "Audio.h"
#include "AudioDevice.h"
#include "Engine/GameEngine.h"
#include "Engine/World.h"
#include "FrameGrabber.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "ImageCore.h"
#include "IImageWrapperModule.h"
#include "ISubmixBufferListener.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "RenderingThread.h"
#include "Widgets/SViewport.h"

namespace
{
constexpr int32 RecordingFps=24;
constexpr double MaximumSeconds=270.;

struct FPresentationTime final : IFramePayload
{
    explicit FPresentationTime(double InTime) : Wall(InTime) {}
    double Wall;
};

// UE's output mix for this world. No microphone, desktop, or OS loopback.
class FGameMix final : public ISubmixBufferListener
{
    struct FBufferMark { int32 FirstFrame,Frames; double EndWall; };
public:
    virtual bool IsRenderingAudio() const override {return true;}
    virtual void OnNewSubmixBuffer(const USoundSubmix*,float* Data,int32 Count,int32 Channels,
        const int32 Rate,double) override
    {
        if(!Data || Channels<1 || Count<Channels || Rate<8000 || Rate>192000) return;
        const double EndWall=FPlatformTime::Seconds();
        FScopeLock Guard(&Lock);
        if(bClosed || (SampleRate && SampleRate!=Rate))return;
        const int32 Frames=Count/Channels;
        if(!SampleRate){
            SampleRate=Rate;
            FirstSampleWall=EndWall-double(Frames)/Rate;
        }
        if(PCM.Num()+2*Frames>2*Rate*(MaximumSeconds+2))return;
        const int32 Offset=PCM.AddUninitialized(Frames*2);
        Marks.Add({Offset/2,Frames,EndWall});
        for(int32 I=0;I<Frames;++I){
            const float* Frame=Data+I*Channels;
            float Left=Frame[0],Right=Channels>1?Frame[1]:Frame[0];
            if(Channels>=6){
                Left+=.7071f*(Frame[2]+Frame[4]);Right+=.7071f*(Frame[2]+Frame[5]);
                if(Channels>=8){Left+=.5f*Frame[6];Right+=.5f*Frame[7];}
                Left*=.5f;Right*=.5f;
            }
            PCM[Offset+2*I]=int16(FMath::RoundToInt(FMath::Clamp(Left,-1.f,1.f)*32767.f));
            PCM[Offset+2*I+1]=int16(FMath::RoundToInt(FMath::Clamp(Right,-1.f,1.f)*32767.f));
        }
    }

    bool Save(const FString& Directory,double StartWall)
    {
        TArray<int16> Samples;
        TArray<FBufferMark> CapturedMarks;
        {
            FScopeLock Guard(&Lock);
            bClosed=true;
            Samples=MoveTemp(PCM);
            CapturedMarks=MoveTemp(Marks);
        }
        if(Samples.IsEmpty())return false;
        TArray<uint8> Wav;
        SerializeWaveFile(Wav,reinterpret_cast<const uint8*>(Samples.GetData()),Samples.Num()*2,2,SampleRate);
        FString Timing=TEXT("first_frame,frames,wall_end_seconds\n");
        Timing.Reserve(46*CapturedMarks.Num());
        for(const auto& Mark:CapturedMarks)
            Timing+=FString::Printf(TEXT("%d,%d,%.8f\n"),Mark.FirstFrame,Mark.Frames,Mark.EndWall-StartWall);
        return FFileHelper::SaveArrayToFile(Wav,*(Directory/TEXT("GameMix.wav"))) &&
            FFileHelper::SaveStringToFile(Timing,*(Directory/TEXT("audio-buffers.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    }
    double FirstSampleWall=0;
private:
    FCriticalSection Lock;
    TArray<int16> PCM;
    TArray<FBufferMark> Marks;
    int32 SampleRate=0;
    bool bClosed=false;
};

struct FFileJob
{
    int32 Id;
    double Time;
    TFuture<bool> Saved;
};
}

struct FDerbyRecordingState
{
    TUniquePtr<FFrameGrabber> Grabber;
    TSharedPtr<FGameMix,ESPMode::ThreadSafe> Mix;
    FAudioDevice* Device=nullptr;
    FString Directory,CSV=TEXT("file,wall_seconds\n");
    TArray<FFileJob> Writers;
    IImageWrapperModule* Images=nullptr;
    FIntPoint Size=FIntPoint::ZeroValue;
    int32 NextId=0,Written=0,WriteErrors=0,PendingReadbacks=0;
    double Started=0,Next=0,Limit=MaximumSeconds;

    void Collect(bool Wait)
    {
        for(int32 I=Writers.Num()-1;I>=0;--I){
            FFileJob& Job=Writers[I];
            if(!Wait && !Job.Saved.IsReady())continue;
            if(Job.Saved.Get()){
                CSV+=FString::Printf(TEXT("%05d.jpg,%.8f\n"),Job.Id,Job.Time);
                ++Written;
            }else{++WriteErrors;}
            Writers.RemoveAtSwap(I);
        }
        for(FCapturedFrameData& Frame:Grabber->GetCapturedFrames()){
            PendingReadbacks=FMath::Max(0,PendingReadbacks-1);
            const auto* Stamp=Frame.GetPayload<FPresentationTime>();
            if(!Stamp || Frame.BufferSize!=Size || Frame.ColorBuffer.Num()!=Size.X*Size.Y){++WriteErrors;continue;}
            const int32 Id=NextId++;
            const FString Out=Directory/FString::Printf(TEXT("%05d.jpg"),Id);
            auto Work=Async(EAsyncExecution::ThreadPool,
                [Module=Images,Pixels=MoveTemp(Frame.ColorBuffer),Dim=Size,Out]() mutable {
                    TArray64<uint8> JPEG;
                    const FImageView Image(Pixels.GetData(),Dim.X,Dim.Y);
                    return Module->CompressImage(JPEG,EImageFormat::JPEG,Image,86) && FFileHelper::SaveArrayToFile(JPEG,*Out);
                });
            Writers.Add(FFileJob{Id,Stamp->Wall,MoveTemp(Work)});
        }
    }
};

bool UDerbyRecording::ShouldCreateSubsystem(UObject* Outer) const
{
#if UE_BUILD_DEVELOPMENT && !WITH_EDITOR
    const UWorld* World=Cast<UWorld>(Outer);
    return World && World->WorldType==EWorldType::Game && Super::ShouldCreateSubsystem(Outer)
        && FParse::Param(FCommandLine::Get(),TEXT("DerbyRecord"));
#else
    return false;
#endif
}

void UDerbyRecording::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    BeforeExit=FCoreDelegates::OnEnginePreExit.AddUObject(this,&UDerbyRecording::Finish);
}

TStatId UDerbyRecording::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UDerbyRecording,STATGROUP_Tickables);
}

void UDerbyRecording::Tick(float)
{
    if(bDone || !GetWorld()->HasBegunPlay())return;
    auto* Game=Cast<UGameEngine>(GEngine);
    if(!Game || !Game->SceneViewport || !FSlateApplication::IsInitialized())return;
    const auto View=Game->SceneViewport;
    const FIntPoint Size=View->GetSizeXY();
    if(!Recording){
        const auto Widget=View->GetViewportWidget().Pin();
        if(Size.X<32 || Size.Y<32 || !Widget || !FSlateApplication::Get().FindWidgetWindow(Widget.ToSharedRef()))return;
        Recording=MakeShared<FDerbyRecordingState>();
        auto& R=*Recording;
        R.Size=Size;
        R.Directory=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Workshop/Recordings")/FGuid::NewGuid().ToString(EGuidFormats::Digits));
        if(!IFileManager::Get().MakeDirectory(*R.Directory,true)){
            UE_LOG(LogTemp,Error,TEXT("DerbyRecord cannot create %s"),*R.Directory);bDone=true;Recording.Reset();return;
        }
        FParse::Value(FCommandLine::Get(),TEXT("DerbyRecordSeconds="),R.Limit);
        R.Limit=FMath::Clamp(R.Limit,1.,MaximumSeconds);
        R.Images=&FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
        // Same-size readback retains the entire game's client area and overlay.
        R.Grabber=MakeUnique<FFrameGrabber>(View.ToSharedRef(),Size,PF_B8G8R8A8,1);
        R.Grabber->StartCapturingFrames();
        R.Started=FPlatformTime::Seconds();R.Next=R.Started;
        R.Device=GetWorld()->GetAudioDeviceRaw();
        if(R.Device){
            R.Mix=MakeShared<FGameMix,ESPMode::ThreadSafe>();
            R.Device->RegisterSubmixBufferListener(R.Mix.ToSharedRef(),R.Device->GetMainSubmixObject());
        }
        UE_LOG(LogTemp,Display,TEXT("DerbyRecord recording %dx%d to %s"),Size.X,Size.Y,*R.Directory);
    }
    auto& R=*Recording;
    R.Collect(false);
    const double Now=FPlatformTime::Seconds();
    if(Now-R.Started>=R.Limit || Size!=R.Size){Finish();return;}
    if(Now>=R.Next && R.Writers.Num()+R.PendingReadbacks<3){
        R.Grabber->CaptureThisFrame(MakeShared<FPresentationTime,ESPMode::ThreadSafe>(Now-R.Started));
        ++R.PendingReadbacks;
        R.Next=R.Started+(FMath::FloorToInt((Now-R.Started)*RecordingFps)+1)/double(RecordingFps);
    }
}

void UDerbyRecording::Finish()
{
    if(bDone || !Recording)return;
    bDone=true;
    auto& R=*Recording;
    const double Duration=FPlatformTime::Seconds()-R.Started;
    bool Audio=false;
    if(R.Mix){
        // EndPlay may run after engine audio teardown. The listener reference
        // remains valid until the audio device releases its own shared ref.
        if(GetWorld() && GetWorld()->GetAudioDeviceRaw()==R.Device)
            R.Device->UnregisterSubmixBufferListener(R.Mix.ToSharedRef(),R.Device->GetMainSubmixObject());
        Audio=R.Mix->Save(R.Directory,R.Started);
    }
    R.Grabber->StopCapturingFrames();
    FlushRenderingCommands();
    R.Collect(true);
    R.Grabber->Shutdown();
    R.Collect(true);
    const auto Encoding=FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM;
    const bool Index=FFileHelper::SaveStringToFile(R.CSV,*(R.Directory/TEXT("frames.csv")),Encoding);
    const double FirstAudio=Audio?R.Mix->FirstSampleWall-R.Started:0.;
    const FString Info=FString::Printf(TEXT("{\"fps\":%d,\"width\":%d,\"height\":%d,\"seconds\":%.8f,\"images\":%d,\"image_errors\":%d,\"audio\":%s,\"audio_begin_seconds\":%.8f,\"native_start_seconds\":%.8f}"),
        RecordingFps,R.Size.X,R.Size.Y,Duration,R.Written,R.WriteErrors,Audio?TEXT("true"):TEXT("false"),FirstAudio,R.Started);
    if(!Index || !FFileHelper::SaveStringToFile(Info,*(R.Directory/TEXT("recording.json")),Encoding))
        UE_LOG(LogTemp,Error,TEXT("DerbyRecord could not save index in %s"),*R.Directory);
    UE_LOG(LogTemp,Display,TEXT("DerbyRecord finish, %d images, audio %d, %s"),R.Written,int(Audio),*R.Directory);
    Recording.Reset();
}

void UDerbyRecording::Deinitialize()
{
    FCoreDelegates::OnEnginePreExit.Remove(BeforeExit);
    Finish();
    Super::Deinitialize();
}
