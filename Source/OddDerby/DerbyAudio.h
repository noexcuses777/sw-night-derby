#pragma once

#include "CoreMinimal.h"
#include "Core/EventFieldSize.h"
#include "Components/ActorComponent.h"
#include "DerbyAudio.generated.h"

class UAudioComponent;
class USoundWave;

UENUM(BlueprintType)
enum class EDerbyMusic : uint8 { None, Menu, Countdown, Race, Final, Win, Loss, Parade };

// Owned by the race director. Gameplay owns the clock and contact events.
UCLASS(ClassGroup=(OddDerby), meta=(BlueprintSpawnableComponent))
class ODDDERBY_API UDerbyAudio : public UActorComponent
{
    GENERATED_BODY()

public:
    UDerbyAudio();
    void SetMusic(EDerbyMusic NewMode, float RaceSeconds=0.f);
    void FadeParade(float RemainingSeconds);
    void SetMix(float Master, float Music, float Effects, bool bMute);
    void SetAudioPaused(bool bPause);
    void SetRaceAmbience(float SpeedMps, bool bFirstPerson);
    void SetActionMix(float Reaction);
    void PlayActionCue(FName Name, const FVector& WorldLocation, bool bBroadcast, float Level=.48f);
    void PlayCue(FName Name, const FVector& WorldLocation, bool bSpatial=true);
    void HoofContact(int32 Entrant, int32 Hoof, const FVector& WorldLocation, float Strength=1.f);
    void ResetPlayback();

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    enum EBed : int32 { Score=0, Crowd, Wind, BedCount };
    UPROPERTY(Transient) TArray<TObjectPtr<UAudioComponent>> Beds;
    UPROPERTY(Transient) TArray<TObjectPtr<UAudioComponent>> Shots;
    UPROPERTY(Transient) TMap<FName,TObjectPtr<USoundWave>> Waves;

    UFUNCTION() void ScoreFinished();
    UAudioComponent* MakeChannel(bool bSpatial);
    void StartBed(int32 Slot, FName Name, float Offset=0.f);
    void Trigger(FName Name, const FVector& Location, bool bSpatial, float Gain, float Pitch, bool bHoof=false);
    void ApplyMix();
    bool IsRaceMode() const;

    TArray<float> ShotGains;
    int32 HoofSerial[derby::event::MaxEntrants] = {};
    float BedGains[BedCount] = {};
    float CrowdLift=0.f;
    float MusicGain=.8f, EffectsGain=.8f, MasterGain=.8f;
    bool bMuted=false, bAudioPaused=false;
    EDerbyMusic Mode=EDerbyMusic::None;
};
