#pragma once

#include "CoreMinimal.h"
#include <memory>

namespace derby::event { class Room; class Listener; }
class FEventOnlineLobby;

struct FEventSeat {
    int32 Kind = INDEX_NONE;
    FString HorseName;
    bool bConfirmed = false;
};

// UI-facing class. The same room arbitrates phone and operator-PC selections.
class FEventLobby {
public:
    FEventLobby();
    ~FEventLobby();
    FEventLobby(const FEventLobby&) = delete;
    FEventLobby& operator=(const FEventLobby&) = delete;
    void SetCatalog(const TArray<FString>& Types, const TArray<FString>& Bios, const TArray<FString>& Moves = {});
    void Open(int32 Capacity);
    void Close();
    bool SetCapacity(int32 Capacity, FString& Error);
    int32 Capacity() const;
    uint64 Revision() const;
    bool IsFrozen() const;
    TArray<FEventSeat> Seats() const;
    bool Freeze(FString& Error);
    void Reopen();

    static FString NewToken();
    bool Reserve(const FString& Token, int32 Kind, FString& Error);
    bool Confirm(const FString& Token, const FString& HorseName, FString& Error);
    bool ReleaseOwn(const FString& Token, FString& Error);
    bool ClaimLocal(int32 Kind, const FString& HorseName, FString& Error);
    bool RenameLocal(int32 Kind, const FString& HorseName, FString& Error);
    bool ReleaseLocal(int32 Kind, FString& Error);

    bool StartLan(FString& Error);
    bool StartLoopback(FString& Error);
    void StopLan();
    bool StartOnline(FString& Error);
    bool TickOnline();
    bool IsOnline() const;
    FString OnlineStatus() const;
    void StopHosting();
    FString JoinUrl() const;
    FString RoomCode() const;
    bool SaveRegistration(const FString& Path, FString& Error) const;
    bool RestoreRegistration(const FString& Path, FString& Error);
private:
    std::unique_ptr<derby::event::Room> Data;
    std::unique_ptr<derby::event::Listener> Server;
    std::unique_ptr<FEventOnlineLobby> Online;
};
