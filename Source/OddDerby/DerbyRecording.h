#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "DerbyRecording.generated.h"

struct FDerbyRecordingState;

// Only instantiated in explicitly flagged, packaged Development play.
UCLASS()
class UDerbyRecording : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
private:
    void Finish();
    TSharedPtr<FDerbyRecordingState> Recording;
    FDelegateHandle BeforeExit;
    bool bDone=false;
};
