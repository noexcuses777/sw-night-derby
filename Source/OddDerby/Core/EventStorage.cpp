#include "EventRoom.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <wincrypt.h>
#include <fstream>
#include <limits>
#include <vector>
#pragma comment(lib,"crypt32.lib")

namespace derby::event {
namespace {
using Path=std::filesystem::path;
struct SystemBlob {
    DATA_BLOB bytes{};
    ~SystemBlob(){if(bytes.pbData){SecureZeroMemory(bytes.pbData,bytes.cbData);LocalFree(bytes.pbData);}}
};
std::string ReadOne(Room& room,const Path& path) {
    std::ifstream input(path,std::ios::binary|std::ios::ate);
    const auto length=input.tellg();
    if(length<=0||length>65536)return "접수 기록을 읽을 수 없습니다.";
    std::vector<BYTE> packet(static_cast<size_t>(length));
    input.seekg(0);
    if(!input.read(reinterpret_cast<char*>(packet.data()),static_cast<std::streamsize>(length)))return "접수 기록이 불완전합니다.";
    DATA_BLOB sealed{static_cast<DWORD>(packet.size()),packet.data()};
    SystemBlob plain;
    if(!CryptUnprotectData(&sealed,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&plain.bytes))
        return "이 Windows 사용자로 접수 기록을 열 수 없거나 기록이 손상됐습니다.";
    const auto* data=plain.bytes.pbData;
    const size_t size=plain.bytes.cbData;
    if(size<6||memcmp(data,"ODL1",4)!=0)return "지원하지 않는 행사 접수 기록입니다.";
    const int capacity=data[4],count=data[5];
    if(count>TypeCount)return "기록의 출전 인원이 올바르지 않습니다.";
    std::array<Entry,TypeCount> entries;
    size_t pos=6;
    for(int row=0;row<count;++row){
        if(pos+34>size)return "접수 기록의 참가자 정보가 잘렸습니다.";
        const int kind=data[pos++],len=data[pos++];
        if(kind>=TypeCount||len<1||pos+32+len>size||!entries[kind].owner.empty())return "접수 기록에 잘못된 출전 정보가 있습니다.";
        entries[kind].owner.assign(reinterpret_cast<const char*>(data+pos),32);pos+=32;
        entries[kind].name.assign(reinterpret_cast<const char*>(data+pos),len);pos+=len;
    }
    if(pos!=size)return "접수 기록 끝부분이 올바르지 않습니다.";
    return room.restoreConfirmed(capacity,entries);
}
Path Backup(const Path& path){return Path(path.wstring()+L".bak");}
}
std::string SaveRegistration(const Room& room,const Path& path) {
    const auto s=room.snapshot();
    if(!s.open||path.empty())return "저장할 행사 접수가 없습니다.";
    std::vector<BYTE> bytes{'O','D','L','1',static_cast<BYTE>(s.capacity),0};
    for(int i=0;i<TypeCount;++i){
        const auto& e=s.entries[i];
        if(!e.ready())continue;
        bytes.push_back(static_cast<BYTE>(i));bytes.push_back(static_cast<BYTE>(e.name.size()));
        bytes.insert(bytes.end(),e.owner.begin(),e.owner.end());bytes.insert(bytes.end(),e.name.begin(),e.name.end());
        ++bytes[5];
    }
    DATA_BLOB input{static_cast<DWORD>(bytes.size()),bytes.data()};
    SystemBlob sealed;
    const bool protectedOK=CryptProtectData(&input,L"SW Night Derby",nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&sealed.bytes)!=FALSE;
    SecureZeroMemory(bytes.data(),bytes.size());
    if(!protectedOK)return "Windows 사용자 보호 기능으로 접수 기록을 저장할 수 없습니다.";
    std::error_code ec;
    if(!path.parent_path().empty())std::filesystem::create_directories(path.parent_path(),ec);
    if(ec)return "접수 기록 폴더를 만들 수 없습니다.";
    const auto token=NewToken();
    if(token.empty())return "임시 접수 기록을 만들 수 없습니다.";
    const Path tmp=path.parent_path()/(path.filename().wstring()+L"."+std::wstring(token.begin(),token.end())+L".tmp");
    const HANDLE handle=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(handle==INVALID_HANDLE_VALUE)return "접수 기록 쓰기를 시작할 수 없습니다.";
    DWORD written=0;
    const bool ready=WriteFile(handle,sealed.bytes.pbData,sealed.bytes.cbData,&written,nullptr)!=FALSE
        && written==sealed.bytes.cbData && FlushFileBuffers(handle)!=FALSE;
    CloseHandle(handle);
    bool replaced=false;
    if(ready){
        if(GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES)
            replaced=MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_WRITE_THROUGH)!=FALSE;
        else replaced=ReplaceFileW(path.c_str(),tmp.c_str(),Backup(path).c_str(),0,nullptr,nullptr)!=FALSE;
    }
    if(!replaced){DeleteFileW(tmp.c_str());return "접수 기록 교체에 실패했습니다. 기존 기록에서 복원할 수 있습니다.";}
    return {};
}
std::string LoadRegistration(Room& room,const Path& path,bool& usedBackup) {
    usedBackup=false;
    const auto error=ReadOne(room,path);
    if(error.empty())return {};
    std::error_code ec;
    if(std::filesystem::is_regular_file(Backup(path),ec) && ReadOne(room,Backup(path)).empty()){
        usedBackup=true;return {};
    }
    return error;
}
}
