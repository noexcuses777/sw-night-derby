#include "EventOnlineLobby.h"
#include "Hash/Blake3.h"
#include "HttpModule.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/Parse.h"
#include "Serialization/JsonSerializer.h"

namespace {
bool IsLowerHex(const FString& Value,int Length) {
    if(Value.Len()!=Length)return false;
    for(const TCHAR C:Value)if(!(C>='0' && C<='9') && !(C>='a' && C<='f'))return false;
    return true;
}
bool ValidOrigin(FString& Value,bool AllowLoopback) {
    Value.TrimStartAndEndInline();
    while(Value.EndsWith(TEXT("/")))Value.LeftChopInline(1);
    if(AllowLoopback && Value.StartsWith(TEXT("http://127.0.0.1:"))){
        const FString Port=Value.RightChop(17);
        return Port.IsNumeric() && Port.Len()<=5 && FCString::Atoi(*Port)>0 && FCString::Atoi(*Port)<=65535;
    }
    if(!Value.StartsWith(TEXT("https://")) || Value.Len()>160)return false;
    FString Host=Value.RightChop(8);
    Host.RemoveFromEnd(TEXT(":443"));
    if(!Host.Contains(TEXT(".")) || Host.StartsWith(TEXT(".")) || Host.EndsWith(TEXT(".")))return false;
    for(const TCHAR C:Host)if(!FChar::IsAlnum(C) && C!='.' && C!='-')return false;
    return true;
}
FHttpRequestRef PostJson(const FString& Url,const FString& Key,const TSharedPtr<FJsonObject>& Payload) {
    const auto Request=FHttpModule::Get().CreateRequest();
    FString Text;
    FJsonSerializer::Serialize(Payload.ToSharedRef(),TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text));
    Request->SetURL(Url);
    Request->SetVerb(TEXT("POST"));
    Request->SetHeader(TEXT("Content-Type"),TEXT("application/json"));
    if(!Key.IsEmpty())Request->SetHeader(TEXT("Authorization"),TEXT("Bearer ")+Key);
    Request->SetContentAsString(Text);
    Request->SetTimeout(8.f);
    return Request;
}
TSharedPtr<FJsonObject> Parse(const FString& Text){
    TSharedPtr<FJsonObject> Result;
    FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Result);
    return Result;
}
FString Id(){return FGuid::NewGuid().ToString(EGuidFormats::Digits).ToLower();}
}

FEventOnlineLobby::~FEventOnlineLobby(){Stop();}
bool FEventOnlineLobby::Start(FString& Error){
    if(Active())return true;
    if(!Room.snapshot().open){Error=TEXT("먼저 참가 접수를 열어 주세요.");return false;}
    GConfig->GetString(TEXT("/Script/OddDerby.Registration"),TEXT("RelayOrigin"),Origin,GGameIni);
    if(!ValidOrigin(Origin,false)){
        // Custom ini sections can be filtered by cooking. The portable build
        // already stages Content/Data as loose files for the entrant catalog.
        FString ServiceFile;
        if(FFileHelper::LoadFileToString(ServiceFile,*(FPaths::ProjectContentDir()/TEXT("Data/registration_service.json")))){
            if(const auto Settings=Parse(ServiceFile))Settings->TryGetStringField(TEXT("origin"),Origin);
        }
    }
    bool AllowLoopback=false;
#if UE_BUILD_DEVELOPMENT
    if(FParse::Param(FCommandLine::Get(),TEXT("FestivalPhoneCheck"))){
        FString TestOrigin;
        if(FParse::Value(FCommandLine::Get(),TEXT("FestivalRelay="),TestOrigin)){
            Origin=TestOrigin;AllowLoopback=true;
        }
    }
#endif
    if(!ValidOrigin(Origin,AllowLoopback)){
        Error=TEXT("인터넷 접수 서버 주소를 확인하세요. 이 PC에서 행사 Wi-Fi 접수도 열 수 있습니다.");
        return false;
    }
    RoomId=Id();Key=Id()+Id();NextRequest=0.;
    Message=TEXT("인터넷 접수 방을 여는 중입니다.");DisplayChanged=true;Error.Empty();
    return true;
}
void FEventOnlineLobby::Stop(){
    if(InFlight){InFlight->OnProcessRequestComplete().Unbind();InFlight->CancelRequest();InFlight.Reset();}
    if(Active()){
        auto Request=PostJson(Origin+TEXT("/api/rooms/")+RoomId+TEXT("/close"),Key,MakeShared<FJsonObject>());
        Request->ProcessRequest();
    }
    RoomId.Empty();Key.Empty();Origin.Empty();PublicAddress.Empty();Message.Empty();
    Seen.Reset();SeenOrder.Reset();SentIds.Reset();PendingIds.Reset();OnlineOwners.Reset();
    Registered=false;DisplayChanged=true;
}
TSharedPtr<FJsonObject> FEventOnlineLobby::Snapshot() const {
    const auto Current=Room.snapshot();
    const auto State=derby::event::PublicJson(Current,"");
    auto Packet=MakeShared<FJsonObject>();
    auto Public=Parse(UTF8_TO_TCHAR(State.c_str()));
    const auto& Horses=Public->GetArrayField(TEXT("horses"));
    TArray<TSharedPtr<FJsonValue>> Owners,Results;
    for(int Index=0;Index<derby::event::TypeCount;++Index){
        const auto& Horse=Current.entries[Index];
        const FString* Owner=OnlineOwners.Find(UTF8_TO_TCHAR(Horse.owner.c_str()));
        // Existing PC registrations only reserve their slots online. Their
        // locally registered names and identities never enter the HTTP body.
        if(!Owner)Horses[Index]->AsObject()->SetStringField(TEXT("name"),TEXT(""));
        Owners.Add(MakeShared<FJsonValueString>(Owner?*Owner:FString()));
    }
    Packet->SetObjectField(TEXT("state"),Public);
    for(const FString& Job:PendingIds){
        if(const auto* Result=Seen.Find(Job))Results.Add(MakeShared<FJsonValueObject>(*Result));
    }
    Packet->SetArrayField(TEXT("owners"),Owners);
    Packet->SetArrayField(TEXT("results"),Results);
    return Packet;
}
void FEventOnlineLobby::ApplyJob(const TSharedPtr<FJsonObject>& Job) {
    FString JobId,Owner,Action,Error;
    if(!Job.IsValid() || !Job->TryGetStringField(TEXT("id"),JobId) || !IsLowerHex(JobId,32))return;
    if(Seen.Contains(JobId)){PendingIds.AddUnique(JobId);return;}
    if(!Job->TryGetStringField(TEXT("owner"),Owner) || !IsLowerHex(Owner,64) ||
        !Job->TryGetStringField(TEXT("action"),Action))Error=TEXT("참가 요청을 확인해 주세요.");
    else{
        FTCHARToUTF8 Bytes(*(TEXT("web:")+Owner));
        const FString Local=LexToString(FBlake3::HashBuffer(Bytes.Get(),Bytes.Length())).Left(32).ToLower();
        const std::string Token(TCHAR_TO_UTF8(*Local));
        std::string Outcome;
        if(Action==TEXT("reserve")){
            int32 Kind=INDEX_NONE;
            if(Job->TryGetNumberField(TEXT("kind"),Kind) && Kind>=0 && Kind<derby::event::TypeCount){
                Outcome=Room.reserve(Token,Kind);
                if(Outcome.empty())OnlineOwners.Add(Local,Owner);
            }else Error=TEXT("말 종류를 확인해 주세요.");
        }else if(Action==TEXT("confirm")){
            FString Name;
            if(Job->TryGetStringField(TEXT("name"),Name) && Name.Len()<=64)Outcome=Room.confirm(Token,TCHAR_TO_UTF8(*Name));
            else Error=TEXT("말 이름을 확인해 주세요.");
        }else if(Action==TEXT("release")){
            Outcome=Room.release(Token);if(Outcome.empty())OnlineOwners.Remove(Local);
        }else Error=TEXT("지원하지 않는 참가 요청입니다.");
        if(!Outcome.empty())Error=UTF8_TO_TCHAR(Outcome.c_str());
    }
    auto Result=MakeShared<FJsonObject>();
    Result->SetStringField(TEXT("id"),JobId);Result->SetBoolField(TEXT("ok"),Error.IsEmpty());
    Result->SetStringField(TEXT("error"),Error);Seen.Add(JobId,Result);SeenOrder.Add(JobId);PendingIds.Add(JobId);
    while(SeenOrder.Num()>512 && !PendingIds.Contains(SeenOrder[0])){
        Seen.Remove(SeenOrder[0]);SeenOrder.RemoveAt(0);
    }
}
bool FEventOnlineLobby::Tick(){
    const double Now=FPlatformTime::Seconds();
    if(Active() && !InFlight && Now>=NextRequest){
        FString Path=TEXT("/api/rooms");
        TSharedPtr<FJsonObject> Packet;
        if(Registered){
            Packet=Snapshot();SentIds=PendingIds;Path+=TEXT("/")+RoomId+TEXT("/sync");
        }else{
            Packet=MakeShared<FJsonObject>();Packet->SetStringField(TEXT("room"),RoomId);Packet->SetStringField(TEXT("key"),Key);
            SentIds.Reset();
        }
        InFlight=PostJson(Origin+Path,Registered?Key:FString(),Packet);
        InFlight->OnProcessRequestComplete().BindRaw(this,&FEventOnlineLobby::Completed);
        auto Starting=InFlight;
        if(!Starting->ProcessRequest() && InFlight==Starting)Completed(Starting,nullptr,false);
    }
    const bool Changed=DisplayChanged;DisplayChanged=false;return Changed;
}
void FEventOnlineLobby::Completed(FHttpRequestPtr Request,FHttpResponsePtr Response,bool Connected){
    if(Request!=InFlight || !Active())return;
    InFlight.Reset();
    const auto OldAddress=PublicAddress,OldMessage=Message;
    const double Now=FPlatformTime::Seconds();
    NextRequest=Now+2.;
    const int Code=Response?Response->GetResponseCode():0;
    const auto Reply=Connected && Code>=200 && Code<300 && Response->GetContent().Num()<256*1024 ?
        Parse(Response->GetContentAsString()):nullptr;
    const FString JoinPath=TEXT("/r/")+RoomId+TEXT("/");
    const TArray<TSharedPtr<FJsonValue>>* Jobs=nullptr;
    FString ReturnedId,ReturnedPath;
    if(!Registered && Reply && Reply->TryGetStringField(TEXT("room"),ReturnedId) && ReturnedId==RoomId &&
        Reply->TryGetStringField(TEXT("join"),ReturnedPath) && ReturnedPath==JoinPath){
        Registered=true;NextRequest=Now;Message=TEXT("출전 명단을 연결하는 중입니다.");
    }else if(Registered && Reply && Reply->TryGetArrayField(TEXT("jobs"),Jobs) && Jobs && Jobs->Num()<=64){
        for(const auto& Job:SentIds)PendingIds.Remove(Job);
        for(const auto& Item:*Jobs)if(Item.IsValid() && Item->Type==EJson::Object)ApplyJob(Item->AsObject());
        // Remove expired holds or operator-released seats from our ownership map.
        const auto Current=Room.snapshot();
        TSet<FString> Occupied;
        for(const auto& Item:Current.entries)if(!Item.owner.empty())Occupied.Add(UTF8_TO_TCHAR(Item.owner.c_str()));
        for(auto It=OnlineOwners.CreateIterator();It;++It)if(!Occupied.Contains(It.Key()))It.RemoveCurrent();
        PublicAddress=Origin+JoinPath;Message=TEXT("인터넷 접수가 연결되었습니다.");
        NextRequest=Now+(PendingIds.IsEmpty()?.75:.08);
    }else{
        if(Registered && (Code==404 || Code==410)){Registered=false;PublicAddress.Empty();}
        Message=TEXT("인터넷 접수 연결을 다시 시도합니다. 노트북의 인터넷 연결을 확인하세요.");
    }
    DisplayChanged|=(OldAddress!=PublicAddress || OldMessage!=Message);
}
