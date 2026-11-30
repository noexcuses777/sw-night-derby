#include "EventLobby.h"
#include "EventOnlineLobby.h"
#include "Core/EventRoom.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace {
FString UEText(const std::string& value) { return FString(UTF8_TO_TCHAR(value.c_str())); }
std::string Utf8(const FString& value) { return std::string(TCHAR_TO_UTF8(*value)); }
bool Result(std::string message, FString& error) { error=UEText(message); return message.empty(); }
std::filesystem::path PortraitPath(){return std::filesystem::path(*FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir()/TEXT("Data/FestivalPortraits")));}
}
FEventLobby::FEventLobby():Data(std::make_unique<derby::event::Room>()),Server(std::make_unique<derby::event::Listener>(*Data)),Online(std::make_unique<FEventOnlineLobby>(*Data)) {}
FEventLobby::~FEventLobby()=default;
void FEventLobby::SetCatalog(const TArray<FString>& types, const TArray<FString>& bios,const TArray<FString>& moves) {
    std::array<std::string,derby::event::TypeCount> names,profiles,signatures;
    TArray<TSharedPtr<FJsonValue>> rows;
    FString manifest;
    if(moves.IsEmpty()&&FFileHelper::LoadFileToString(manifest,*(FPaths::ProjectContentDir()/TEXT("Data/entrants.json"))))
        FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(manifest),rows);
    for(int i=0;i<derby::event::TypeCount;++i){
        names[i]=types.IsValidIndex(i)?Utf8(types[i]):Utf8(FString::Printf(TEXT("%d번 출전마"),i+1));
        if(bios.IsValidIndex(i))profiles[i]=Utf8(bios[i]);
        if(moves.IsValidIndex(i))signatures[i]=Utf8(moves[i]);
        else if(rows.IsValidIndex(i)&&rows[i].IsValid()&&rows[i]->Type==EJson::Object){
            FString move;
            if(rows[i]->AsObject()->TryGetStringField(TEXT("gag"),move))signatures[i]=Utf8(move);
        }
    }
    Data->catalog(names,profiles,signatures);
}
void FEventLobby::Open(int32 capacity) { StopHosting();Data->open(capacity); }
void FEventLobby::Close() { StopHosting();Data->close(); }
bool FEventLobby::SetCapacity(int32 capacity,FString& error) {return Result(Data->capacity(capacity),error);}
int32 FEventLobby::Capacity() const {return Data->snapshot().capacity;}
uint64 FEventLobby::Revision() const {return Data->revision();}
bool FEventLobby::IsFrozen() const {return Data->snapshot().frozen;}
TArray<FEventSeat> FEventLobby::Seats() const {
    const auto s=Data->snapshot();
    TArray<FEventSeat> seats;
    for(int i=0;i<derby::event::TypeCount;++i){
        const auto& e=s.entries[i];
        if(!e.owner.empty())seats.Add(FEventSeat{i,UEText(e.name),e.ready()});
    }
    return seats;
}
bool FEventLobby::Freeze(FString& error){return Result(Data->freeze(),error);}
void FEventLobby::Reopen(){Data->reopen();}
FString FEventLobby::NewToken(){return UEText(derby::event::NewToken());}
bool FEventLobby::Reserve(const FString& token,int32 kind,FString& error){return Result(Data->reserve(Utf8(token),kind),error);}
bool FEventLobby::Confirm(const FString& token,const FString& name,FString& error){return Result(Data->confirm(Utf8(token),Utf8(name)),error);}
bool FEventLobby::ReleaseOwn(const FString& token,FString& error){return Result(Data->release(Utf8(token)),error);}
bool FEventLobby::ClaimLocal(int32 kind,const FString& name,FString& error){return Result(Data->claimLocal(kind,Utf8(name)),error);}
bool FEventLobby::RenameLocal(int32 kind,const FString& name,FString& error){return Result(Data->renameLocal(kind,Utf8(name)),error);}
bool FEventLobby::ReleaseLocal(int32 kind,FString& error){return Result(Data->releaseLocal(kind),error);}
bool FEventLobby::StartLan(FString& error){std::string detail;const bool ok=Server->start(false,detail,PortraitPath());error=UEText(detail);return ok;}
bool FEventLobby::StartLoopback(FString& error){std::string detail;const bool ok=Server->start(true,detail,PortraitPath());error=UEText(detail);return ok;}
void FEventLobby::StopLan(){Server->stop();}
bool FEventLobby::StartOnline(FString& error){
    if(!Online->Start(error))return false;
    std::array<bool,derby::event::TypeCount> present{};
    const auto folder=PortraitPath();
    for(int i=0;i<derby::event::TypeCount;++i)present[i]=std::filesystem::is_regular_file(folder/(std::to_string(i)+".jpg"));
    Data->portraits(present);return true;
}
void FEventLobby::StopHosting(){Online->Stop();StopLan();}
bool FEventLobby::TickOnline(){return Online->Tick();}
bool FEventLobby::IsOnline()const{return Online->Active();}
FString FEventLobby::OnlineStatus()const{return Online->Status();}
FString FEventLobby::JoinUrl() const{return Online->Active()?Online->Url():UEText(Server->url());}
FString FEventLobby::RoomCode() const{return UEText(Data->snapshot().code);}
bool FEventLobby::SaveRegistration(const FString& path,FString& error) const{
    return Result(derby::event::SaveRegistration(*Data,std::filesystem::path(*path)),error);
}
bool FEventLobby::RestoreRegistration(const FString& path,FString& error){
    StopHosting();
    bool backup=false;
    const bool ok=Result(derby::event::LoadRegistration(*Data,std::filesystem::path(*path),backup),error);
    if(ok&&backup)error=TEXT("이전 정상 접수 기록에서 복원했습니다.");
    return ok;
}
