#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Interfaces/IHttpRequest.h"
#include "Core/EventRoom.h"

// Only participant commands reach the same room used by local signups.
class FEventOnlineLobby {
public:
    explicit FEventOnlineLobby(derby::event::Room& InRoom) : Room(InRoom) {}
    ~FEventOnlineLobby();
    bool Start(FString& Error);
    void Stop();
    bool Tick();
    bool Active() const { return !RoomId.IsEmpty(); }
    const FString& Url() const { return PublicAddress; }
    const FString& Status() const { return Message; }
private:
    void Completed(FHttpRequestPtr Request,FHttpResponsePtr Response,bool Connected);
    void ApplyJob(const TSharedPtr<FJsonObject>& Job);
    TSharedPtr<FJsonObject> Snapshot() const;
    derby::event::Room& Room;
    FString Origin,RoomId,Key,PublicAddress,Message;
    TMap<FString,FString> OnlineOwners;
    TMap<FString,TSharedPtr<FJsonObject>> Seen;
    TArray<FString> SeenOrder,PendingIds,SentIds;
    FHttpRequestPtr InFlight;
    double NextRequest=0.;
    bool Registered=false,DisplayChanged=false;
};
