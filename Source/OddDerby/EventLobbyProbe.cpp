#include "EventControl.h"

#if UE_BUILD_DEVELOPMENT
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/CommandLine.h"
#include "UnrealClient.h"

// Enabled exclusively by -FestivalCheck=2 -FestivalPhoneCheck. QAPath is
// created under an isolated UserDir by the packaged integration test.
void AEventControl::PhoneQA(){
    if(QAPath.IsEmpty())return;
    const FString Folder=QAPath/TEXT("Evidence");
    const FString Address=Folder/TEXT("phone-join.tmp");
    static FString Run;
    static int Step=0;
    static double Started=0.;
    const double Now=FPlatformTime::Seconds();
    if(Run!=QAPath){
        Run=QAPath;Step=0;Started=Now;
        IFileManager::Get().MakeDirectory(*Folder,true);
    }
    if(Step==3)return;
    auto Finish=[&](bool Passed,const FString& Why){
        Step=3;
        Lobby.StopHosting();
        IFileManager::Get().Delete(*Address,false,true,true);
        FFileHelper::SaveStringToFile((Passed?TEXT("PASS "):TEXT("FAIL "))+Why+TEXT("\n"),
            *(Folder/TEXT("phone-status.txt")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        FPlatformMisc::RequestExitWithStatus(false,Passed?0:1);
    };
    if(Now-Started>120.){Finish(false,TEXT("Timed out waiting for two browser clients or their completion signal."));return;}
    if(!Step){
        if(QACount!=2||ReadyModels!=derby::event::MaxEntrants){Finish(false,TEXT("Two teams and fifteen loaded entrants are required."));return;}
        Do("Admin");
        Submit(TEXT("706892"));
        if(!bAdmin||Page!=EEventPage::Admin){Finish(false,TEXT("Local operator gate failed in the isolated test profile."));return;}
        Do("Capacity",2-DesiredPlayers);
        Do("Open");
        FString Error;
        const bool Remote=FParse::Param(FCommandLine::Get(),TEXT("FestivalOnlinePhones"));
        if(!bRoomOpen||Lobby.Capacity()!=2){Finish(false,TEXT("A two-team room did not open."));return;}
        if(Remote){
            if(FParse::Param(FCommandLine::Get(),TEXT("FestivalPriorSeatCheck"))){
                FString Origin;
                if(!FParse::Value(FCommandLine::Get(),TEXT("FestivalRelay="),Origin) || Origin!=TEXT("http://127.0.0.1:8718") ||
                    !Lobby.ClaimLocal(0,TEXT("LOCAL_ONLY_NAME"),Error)){
                    Finish(false,TEXT("Local-only seat check requires the local inspection server."));return;
                }
            }
            Do("Internet");
            if(!Lobby.IsOnline()){Finish(false,TEXT("Internet registration did not start. ")+Notice);return;}
        }else if(!Lobby.StartLoopback(Error)){Finish(false,TEXT("Loopback registration did not start. ")+Error);return;}
        Step=4;return;
    }
    if(Step==4){
        if(Lobby.JoinUrl().IsEmpty())return;
        if(FParse::Param(FCommandLine::Get(),TEXT("FestivalPriorSeatCheck"))){
            FString Error;
            if(!Lobby.ReleaseLocal(0,Error)){Finish(false,TEXT("Could not clear the local-only test seat."));return;}
        }
        Refresh();
        Step=5;return;
    }
    if(Step==5){
        if(FParse::Param(FCommandLine::Get(),TEXT("FestivalQrPicture"))){
            FScreenshotRequest::RequestScreenshot(Folder/TEXT("phone-qr.png"),true,false,false);
        }
        if(!FFileHelper::SaveStringToFile(Lobby.JoinUrl(),*Address,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)){
            Finish(false,TEXT("Could not hand the private test address to the local browser."));return;
        }
        Step=1;return;
    }
    if(Step==1 && IFileManager::Get().FileExists(*(Folder/TEXT("phone-freeze.signal")))){
        Do("Start");
        if(!bRaceSaved||Page!=EEventPage::Intro||!Lobby.IsFrozen()||RaceKinds!=TArray<int32>{12,14}||
            RegisteredNames!=TArray<FString>{TEXT("눈꽃 질주"),TEXT("종강 열차")}){
            Finish(false,TEXT("Phone names and selected types did not enter the normal mounted introduction."));return;
        }
        Step=2;return;
    }
    if(Step==2 && IFileManager::Get().FileExists(*(Folder/TEXT("phone-done.signal")))){
        Finish(true,TEXT("Two isolated mobile browser contexts registered separate entrants with the packaged Windows game. The native operator started a saved heat with matching names and official bibs 1 and 2."));
    }
}
#endif
