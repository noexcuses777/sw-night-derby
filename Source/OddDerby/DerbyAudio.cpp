#include "DerbyAudio.h"
#include "Components/AudioComponent.h"
#include "GameFramework/Actor.h"
#include "Sound/SoundWave.h"
#include "Sound/SoundAttenuation.h"

namespace
{
    constexpr int32 ScreenSlots = 4;
    constexpr int32 RaceCueSlots = 6;
    constexpr int32 MaxShots = 36;
    constexpr float ScoreLevel = .45f;
}

UDerbyAudio::UDerbyAudio()
{
    PrimaryComponentTick.bCanEverTick = false;
}

UAudioComponent* UDerbyAudio::MakeChannel(bool bSpatial)
{
    UAudioComponent* Channel = NewObject<UAudioComponent>(GetOwner());
    Channel->bAutoActivate = false;
    Channel->bAutoDestroy = false;
    Channel->bIsUISound = true; // Explicit SetPaused also covers custom pause menus.
    Channel->bAllowSpatialization = bSpatial;
    Channel->RegisterComponent();
    if (bSpatial)
    {
        FSoundAttenuationSettings Settings;
        Settings.bAttenuate = true;
        Settings.bSpatialize = true;
        Settings.AttenuationShape = EAttenuationShape::Sphere;
        Settings.AttenuationShapeExtents = FVector(130.f);
        Settings.FalloffDistance = 4200.f;
        Settings.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
        Channel->AdjustAttenuation(Settings);
    }
    return Channel;
}

void UDerbyAudio::BeginPlay()
{
    Super::BeginPlay();
    TArray<FString> Names = {TEXT("Menu"), TEXT("Parade"), TEXT("Countdown"),
        TEXT("Win"), TEXT("Loss"), TEXT("Crowd"), TEXT("Wind"), TEXT("Gate"), TEXT("Finish"),
        TEXT("Cheer"), TEXT("Breath"), TEXT("Neigh"), TEXT("Tack"), TEXT("Select"), TEXT("Confirm"), TEXT("Cancel"),
        TEXT("LapBell"),TEXT("ShellSeam"),TEXT("TurfBrace"),TEXT("ShellGround"),TEXT("ShellLatch"),TEXT("TwinJet")};
    for (int32 I=1; I<=8; ++I)
    {
        Names.Add(FString::Printf(TEXT("Gag%02d"), I));
        if (I<=6) Names.Add(FString::Printf(TEXT("Hoof%02d"), I));
    }
    for (const FString& Name : Names)
    {
        const FString Path = FString::Printf(TEXT("/Game/Audio/%s.%s"), *Name, *Name);
        if (USoundWave* Wave = LoadObject<USoundWave>(nullptr, *Path))
            Waves.Add(FName(*Name), Wave);
        else
            UE_LOG(LogTemp, Error, TEXT("Missing SW Night Derby sound wave %s"), *Path);
    }
    for (int32 I=0; I<BedCount; ++I) Beds.Add(MakeChannel(false));
    for (int32 I=0; I<MaxShots; ++I) Shots.Add(MakeChannel(I>=ScreenSlots));
    ShotGains.Init(0.f,MaxShots);
    Beds[Score]->OnAudioFinished.AddDynamic(this, &UDerbyAudio::ScoreFinished);
}

void UDerbyAudio::EndPlay(const EEndPlayReason::Type Reason)
{
    ResetPlayback();
    for (UAudioComponent* Channel : Beds) Channel->DestroyComponent();
    for (UAudioComponent* Channel : Shots) Channel->DestroyComponent();
    Beds.Reset();
    Shots.Reset();
    Super::EndPlay(Reason);
}

bool UDerbyAudio::IsRaceMode() const
{
    return Mode==EDerbyMusic::Race || Mode==EDerbyMusic::Final;
}

void UDerbyAudio::StartBed(int32 Slot, FName Name, float Offset)
{
    auto Wave = Waves.FindRef(Name);
    if (!Wave || !Beds.IsValidIndex(Slot)) return;
    Beds[Slot]->SetSound(Wave.Get());
    Beds[Slot]->FadeIn(.025f, 1.f, Offset);
    if (bAudioPaused) Beds[Slot]->SetPaused(true);
}

void UDerbyAudio::ScoreFinished()
{
    if ((Mode==EDerbyMusic::Win || Mode==EDerbyMusic::Loss) && !Beds[Score]->IsPlaying())
    {
        // Keep result-screen music alive until the next screen takes ownership.
        StartBed(Score,TEXT("Menu"));
    }
}

void UDerbyAudio::SetMusic(EDerbyMusic NewMode, float RaceSeconds)
{
    if (NewMode==Mode || Beds.Num()!=BedCount) return;
    const bool bWasRace = IsRaceMode();
    const bool bKeepAmbience = bWasRace && (NewMode==EDerbyMusic::Race || NewMode==EDerbyMusic::Final);
    if (bKeepAmbience)
    {
        Mode=NewMode;
        return;
    }
    // Clear mode before Stop, which is also allowed to deliver OnAudioFinished.
    Mode=EDerbyMusic::None;
    for (UAudioComponent* Channel : Beds) Channel->Stop();
    if (bWasRace)
        for (UAudioComponent* Channel : Shots) Channel->Stop();
    Mode=NewMode;
    CrowdLift=0.f;
    BedGains[Score]=ScoreLevel;
    BedGains[Crowd]=IsRaceMode() ? .14f : 0.f;
    BedGains[Wind]=IsRaceMode() ? .05f : 0.f;
    ApplyMix();
    if (IsRaceMode())
    {
        const float Offset=FMath::Fmod(FMath::Max(RaceSeconds,0.f),12.f);
        StartBed(Crowd,TEXT("Crowd"),Offset);
        StartBed(Wind,TEXT("Wind"),Offset);
        return;
    }
    switch (Mode)
    {
        case EDerbyMusic::Menu: StartBed(Score,TEXT("Menu")); break;
        case EDerbyMusic::Parade: StartBed(Score,TEXT("Parade")); break;
        case EDerbyMusic::Countdown: StartBed(Score,TEXT("Countdown")); break;
        case EDerbyMusic::Win: StartBed(Score,TEXT("Win")); break;
        case EDerbyMusic::Loss: StartBed(Score,TEXT("Loss")); break;
        default: break;
    }
}

void UDerbyAudio::FadeParade(float RemainingSeconds)
{
    if (Mode==EDerbyMusic::Parade && RemainingSeconds>0.f)
        Beds[Score]->FadeOut(RemainingSeconds,0.f);
}

void UDerbyAudio::SetActionMix(float Reaction)
{
    CrowdLift=FMath::Clamp(Reaction,0.f,1.f);
}

void UDerbyAudio::SetMix(float Master, float Music, float Effects, bool bMute)
{
    MasterGain=FMath::Clamp(Master,0.f,1.f);
    MusicGain=FMath::Clamp(Music,0.f,1.f);
    EffectsGain=FMath::Clamp(Effects,0.f,1.f);
    bMuted=bMute;
    ApplyMix();
}

void UDerbyAudio::ApplyMix()
{
    const float Master = bMuted ? 0.f : MasterGain;

    for (int32 I=0; I<Beds.Num(); ++I)
        Beds[I]->SetVolumeMultiplier(Master * (I==Score ? MusicGain : EffectsGain) * BedGains[I]);
    for (int32 I=0; I<Shots.Num(); ++I)
        Shots[I]->SetVolumeMultiplier(Master * EffectsGain * ShotGains[I]);
}

void UDerbyAudio::SetRaceAmbience(float SpeedMps, bool bFirstPerson)
{
    if (!IsRaceMode()) return;
    const float Speed = FMath::Clamp(SpeedMps/20.f,0.f,1.25f);
    const float WindLevel = (.025f+Speed*.13f)*(bFirstPerson?1.32f:.78f);
    const float CrowdLevel = ((Mode==EDerbyMusic::Final ? .24f : .16f)+CrowdLift*.18f)*(bFirstPerson?.67f:1.f);
    const float Gain = bMuted ? 0.f : MasterGain*EffectsGain;
    if (!FMath::IsNearlyEqual(BedGains[Wind],WindLevel,.0008f))
    {
        Beds[Wind]->SetVolumeMultiplier(Gain*WindLevel);
        BedGains[Wind]=WindLevel;
    }
    if (!FMath::IsNearlyEqual(BedGains[Crowd],CrowdLevel,.0008f))
    {
        Beds[Crowd]->SetVolumeMultiplier(Gain*CrowdLevel);
        BedGains[Crowd]=CrowdLevel;
    }
}

void UDerbyAudio::SetAudioPaused(bool bPause)
{
    if (bAudioPaused==bPause) return;
    bAudioPaused=bPause;

    for (UAudioComponent* Channel : Beds) Channel->SetPaused(bPause);
    for (UAudioComponent* Channel : Shots) Channel->SetPaused(bPause);
}

void UDerbyAudio::ResetPlayback()
{
    Mode=EDerbyMusic::None;
    CrowdLift=0.f;
    bAudioPaused=false;

    for (UAudioComponent* Channel : Beds) { Channel->SetPaused(false); Channel->Stop(); }
    for (UAudioComponent* Channel : Shots) { Channel->SetPaused(false); Channel->Stop(); }
    FMemory::Memzero(HoofSerial,sizeof(HoofSerial));
}

void UDerbyAudio::Trigger(FName Name, const FVector& Location, bool bSpatial, float Gain, float Pitch, bool bHoof)
{
    auto Wave = Waves.FindRef(Name);
    if (!Wave || bAudioPaused || bMuted || Shots.Num()!=MaxShots) return;
    // Keep the racket of a full field from using the channels for a prop hit.
    const int32 FirstHoof = ScreenSlots + RaceCueSlots;
    const int32 Begin = bHoof ? FirstHoof : (bSpatial ? ScreenSlots : 0);
    const int32 End = bHoof ? MaxShots : (bSpatial ? FirstHoof : ScreenSlots);
    for (int32 I=Begin; I<End; ++I)
    {
        UAudioComponent* Shot = Shots[I];
        if (Shot->IsPlaying()) continue;
        if (bSpatial) Shot->SetWorldLocation(Location);
        Shot->SetSound(Wave.Get());
        ShotGains[I]=Gain;
        Shot->SetVolumeMultiplier(MasterGain*EffectsGain*Gain);
        Shot->SetPitchMultiplier(Pitch);
        Shot->Play();
        break;
    }
}

void UDerbyAudio::PlayCue(FName Name, const FVector& Location, bool bSpatial)
{
    const float Gain = Name==TEXT("Breath") ? .27f : Name==TEXT("Tack") ? .14f : .48f;
    Trigger(Name, Location, bSpatial, Gain, 1.f);
}

void UDerbyAudio::PlayActionCue(FName Name,const FVector& Location,bool bBroadcast,float Level)
{
    Trigger(Name,Location,!bBroadcast,Level,1.f);
}

void UDerbyAudio::HoofContact(int32 Entrant, int32 Hoof, const FVector& Location, float Strength)
{
    const int32 Id = FMath::Clamp(Entrant,0,UE_ARRAY_COUNT(HoofSerial)-1);
    const int32 N = ++HoofSerial[Id];
    const int32 Variant = (Id*3 + FMath::Clamp(Hoof,0,3)*2 + N/3) % 6;
    const float Pitch = .94f + ((N*3+Id)%9)*.014f;
    if(Id==7 || Id==11)
    {
        Trigger(TEXT("TurfBrace"),Location,true,.16f*FMath::Clamp(Strength,.15f,1.5f),Pitch*1.08f,true);
        return;
    }
    Trigger(FName(*FString::Printf(TEXT("Hoof%02d"),Variant+1)), Location, true,
        .24f*FMath::Clamp(Strength,.15f,1.5f), Pitch, true);
}
