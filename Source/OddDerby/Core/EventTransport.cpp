#include "EventRoom.h"
#include "EventPage.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <bcrypt.h>
#include <algorithm>
#include <atomic>
#include <charconv>
#include <cctype>
#include <fstream>
#include <map>
#include <string_view>
#include <thread>
#include <vector>
#pragma comment(lib,"ws2_32.lib")
#pragma comment(lib,"iphlpapi.lib")
#pragma comment(lib,"bcrypt.lib")

namespace derby::event {
std::string NewToken() {
    unsigned char bytes[16];
    if (BCryptGenRandom(nullptr,bytes,sizeof bytes,BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0) return {};
    constexpr char hex[]="0123456789abcdef";
    std::string value;
    value.reserve(32);
    for(unsigned char c:bytes){value.push_back(hex[c>>4]); value.push_back(hex[c&15]);}
    return value;
}
namespace {
using Clock=std::chrono::steady_clock;
using Fields=std::map<std::string,std::string>;
bool localIP(const IN_ADDR& a) {
    const auto n=ntohl(a.s_addr);
    return (n>>24)==10 || (n>>20)==0xAC1 || (n>>16)==0xC0A8;
}
std::string privateAddress() {
    ULONG size=15*1024;
    std::vector<unsigned char> mem(size);
    DWORD result=ERROR_BUFFER_OVERFLOW;
    for(int pass=0; pass<3 && result==ERROR_BUFFER_OVERFLOW; ++pass) {
        mem.resize(size);
        result=GetAdaptersAddresses(AF_INET,GAA_FLAG_SKIP_DNS_SERVER|GAA_FLAG_SKIP_MULTICAST|GAA_FLAG_SKIP_ANYCAST|GAA_FLAG_INCLUDE_GATEWAYS,
            nullptr,reinterpret_cast<PIP_ADAPTER_ADDRESSES>(mem.data()),&size);
    }
    if(result!=NO_ERROR)return {};
    int best=-1;
    std::string address;
    for(auto* net=reinterpret_cast<PIP_ADAPTER_ADDRESSES>(mem.data());net;net=net->Next) {
        if(net->OperStatus!=IfOperStatusUp || (net->IfType!=IF_TYPE_ETHERNET_CSMACD && net->IfType!=IF_TYPE_IEEE80211))continue;
        const int priority=(net->FirstGatewayAddress?4:0)+(net->IfType==IF_TYPE_IEEE80211?2:0);
        if(priority<=best)continue;
        for(auto* uni=net->FirstUnicastAddress;uni;uni=uni->Next){
            if(!uni->Address.lpSockaddr || uni->Address.lpSockaddr->sa_family!=AF_INET)continue;
            const auto a=reinterpret_cast<const sockaddr_in*>(uni->Address.lpSockaddr)->sin_addr;
            if(!localIP(a))continue;
            char buf[INET_ADDRSTRLEN]{};
            if(inet_ntop(AF_INET,&a,buf,sizeof buf)){address=buf;best=priority;break;}
        }
    }
    return address;
}
bool nonblock(SOCKET fd){u_long enabled=1; return ioctlsocket(fd,FIONBIO,&enabled)==0;}
bool wouldBlock(){return WSAGetLastError()==WSAEWOULDBLOCK;}
std::string trim(std::string_view value) {
    const size_t a=value.find_first_not_of(" \t"), b=value.find_last_not_of(" \t");
    return a==value.npos?std::string():std::string(value.substr(a,b-a+1));
}
std::string lower(std::string value) {
    for(char& c:value) if(c>='A'&&c<='Z') c=static_cast<char>(c-'A'+'a');
    return value;
}
bool number(std::string_view s,int& n) {
    if(s.empty())return false;
    const auto [end,error]=std::from_chars(s.data(),s.data()+s.size(),n);
    return error==std::errc()&&end==s.data()+s.size();
}
int digit(char c) {
    if(c>='0'&&c<='9')return c-'0';
    if(c>='a'&&c<='f')return c-'a'+10;
    if(c>='A'&&c<='F')return c-'A'+10;
    return -1;
}
bool decode(std::string_view src,std::string& result) {
    for(size_t i=0;i<src.size();++i){
        const auto c=src[i];
        if(c=='+')result+=' ';
        else if(c=='%'){
            if(i+2>=src.size())return false;
            const int a=digit(src[i+1]),b=digit(src[i+2]);
            if(a<0||b<0)return false;
            result+=static_cast<char>((a<<4)+b);i+=2;
        } else result+=c;
    }
    return true;
}
bool form(std::string_view raw,Fields& target){
    while(!raw.empty()){
        const size_t sep=raw.find('&');
        const auto pair=raw.substr(0,sep);
        const size_t equal=pair.find('=');
        if(equal==pair.npos)return false;
        std::string key,val;
        if(!decode(pair.substr(0,equal),key)||!decode(pair.substr(equal+1),val)||!target.emplace(key,val).second)return false;
        if(sep==raw.npos)break;
        raw.remove_prefix(sep+1);
    }
    return true;
}
std::string clientToken(std::string_view cookies) {
    while(!cookies.empty()){
        const auto semi=cookies.find(';');
        const auto pair=trim(cookies.substr(0,semi));
        if(pair.starts_with("derbyseat=")){
            const auto value=pair.substr(10);
            if(value.size()==32 && std::all_of(value.begin(),value.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');}))return value;
        }
        if(semi==cookies.npos)break;
        cookies.remove_prefix(semi+1);
    }
    return {};
}
struct Request {std::string method,path,body;Fields headers;};
enum class Parse {Wait,Done,Bad};
Parse parse(const std::string& data,Request& req) {
    const auto end=data.find("\r\n\r\n");
    if(end==data.npos)return data.size()>8192?Parse::Bad:Parse::Wait;
    if(end>8192)return Parse::Bad;
    const auto line=data.find("\r\n");
    const std::string_view first(data.data(),line);
    const auto f=first.find(' '), last=first.rfind(' ');
    if(f==first.npos||last<=f||first.substr(last+1)!="HTTP/1.1")return Parse::Bad;
    req.method=std::string(first.substr(0,f));req.path=std::string(first.substr(f+1,last-f-1));
    for(size_t pos=line+2;pos<end;){
        const auto next=data.find("\r\n",pos);
        const std::string_view row(data.data()+pos,next-pos);
        const auto colon=row.find(':');
        if(colon==row.npos || row.empty() || row.front()==' ' || row.front()=='\t')return Parse::Bad;
        const auto key=lower(std::string(row.substr(0,colon)));
        const auto val=trim(row.substr(colon+1));
        if(!req.headers.emplace(key,val).second)return Parse::Bad;
        pos=next+2;
    }
    if(req.headers.contains("transfer-encoding"))return Parse::Bad;
    int len=0;
    if(auto it=req.headers.find("content-length");it!=req.headers.end()&&(!number(it->second,len)||len<0||len>1024))return Parse::Bad;
    if(data.size()<end+4+static_cast<size_t>(len))return Parse::Wait;
    req.body=data.substr(end+4,static_cast<size_t>(len));
    return Parse::Done;
}
const char* CommonHeaders="Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer\r\n";
std::string reply(std::string_view status,std::string_view type,const std::string& body,const std::string& extra={}) {
    return "HTTP/1.1 "+std::string(status)+"\r\nContent-Type: "+std::string(type)+"\r\n"+CommonHeaders+extra
        +"Connection: close\r\nContent-Length: "+std::to_string(body.size())+"\r\n\r\n"+body;
}
std::string errorReply(std::string_view code,const std::string& message){
    return reply(code,"application/json; charset=utf-8","{\"error\":"+JsonString(message)+"}");
}
struct Client {
    SOCKET fd=INVALID_SOCKET; bool stream=false,done=false;
    std::string input,output,owner; size_t sent=0; uint64_t revision=0;
    Clock::time_point opened=Clock::now(),heartbeat=Clock::now(),writeStarted=Clock::now();
};
}
struct Listener::Impl {
    Room& room;
    SOCKET listener=INVALID_SOCKET;
    bool initialized=false;
    std::atomic<bool> stopFlag{false};
    std::thread thread;
    std::string host,root;
    std::array<std::string,TypeCount> photos;
    explicit Impl(Room& data):room(data){}
    void handle(Client& peer, Request& req) {
        if(req.headers["host"]!=host){peer.output=errorReply("403 Forbidden","접속 주소를 확인해 주세요.");return;}
        if(!req.path.starts_with(root)){peer.output=errorReply("404 Not Found","행사 참가 주소를 확인해 주세요.");return;}
        const auto route=req.path.substr(root.size());
        peer.owner=clientToken(req.headers["cookie"]);
        if(req.method=="GET" && route.empty()){
            std::string cookie;
            if(peer.owner.empty()){
                peer.owner=NewToken();
                if(peer.owner.empty()){peer.output=errorReply("503 Service Unavailable","참가 번호를 만들 수 없습니다.");return;}
                cookie="Set-Cookie: derbyseat="+peer.owner+"; HttpOnly; SameSite=Strict; Max-Age=86400; Path=/r/\r\n";
            }
            cookie+="Content-Security-Policy: default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; connect-src 'self'; img-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'self'\r\n";
            peer.output=reply("200 OK","text/html; charset=utf-8",ParticipantPage,cookie);return;
        }
        if(peer.owner.empty()){peer.output=errorReply("403 Forbidden","참가 화면을 다시 열어 주세요.");return;}
        if(req.method=="GET"&&route.starts_with("portrait/")&&route.ends_with(".jpg")){
            int kind=-1;
            const std::string_view name(route);
            if(route.size()<14 || !number(name.substr(9,name.size()-13),kind)||kind<0||kind>=TypeCount||photos[kind].empty()){
                peer.output=errorReply("404 Not Found","해당 출전마 사진이 없습니다.");return;
            }
            const auto& jpg=photos[kind];
            peer.output="HTTP/1.1 200 OK\r\nContent-Type: image/jpeg\r\nCache-Control: private, max-age=86400, immutable\r\nX-Content-Type-Options: nosniff\r\nConnection: close\r\nContent-Length: "+std::to_string(jpg.size())+"\r\n\r\n"+jpg;
            return;
        }
        if(req.method=="GET"&&route=="state"){peer.output=reply("200 OK","application/json; charset=utf-8",PublicJson(room.snapshot(),peer.owner));return;}
        if(req.method=="GET"&&route=="events"){
            peer.output="HTTP/1.1 200 OK\r\nContent-Type: text/event-stream; charset=utf-8\r\n"+std::string(CommonHeaders)+"Connection: close\r\n\r\nretry: 800\n\n";
            peer.stream=true;return;
        }
        if(req.method!="POST"||(route!="reserve"&&route!="confirm"&&route!="release")){peer.output=errorReply("404 Not Found","참가 주소를 확인해 주세요.");return;}
        if(req.headers["origin"]!="http://"+host || !lower(req.headers["content-type"]).starts_with("application/x-www-form-urlencoded")){
            peer.output=errorReply("403 Forbidden","같은 행사 참가 화면에서 다시 시도해 주세요.");return;
        }
        Fields fields;
        if(!form(req.body,fields)){peer.output=errorReply("400 Bad Request","입력 형식을 확인해 주세요.");return;}
        std::string message;
        if(route=="reserve"){
            int kind=-1;
            if(!number(fields["kind"],kind))message="말 종류를 선택해 주세요.";
            else message=room.reserve(peer.owner,kind);
        }else if(route=="confirm")message=room.confirm(peer.owner,fields["name"]);
        else message=room.release(peer.owner);
        peer.output=message.empty()?reply("200 OK","application/json; charset=utf-8",PublicJson(room.snapshot(),peer.owner)):errorReply("409 Conflict",message);
    }
    void run() {
        std::vector<Client> clients;
        while(!stopFlag.load()){
            fd_set read,write;
            FD_ZERO(&read);FD_ZERO(&write);FD_SET(listener,&read);
            const auto now=Clock::now();
            const auto revision=room.revision();
            for(auto& p:clients){
                FD_SET(p.fd,&read);
                if(p.stream && p.output.empty()){
                    if(p.revision!=revision){const auto s=room.snapshot();p.output="event: roster\ndata: "+PublicJson(s,p.owner)+"\n\n";p.revision=s.revision;p.heartbeat=now;p.writeStarted=now;}
                    else if(now-p.heartbeat>std::chrono::seconds(10)){p.output=": ping\n\n";p.heartbeat=now;p.writeStarted=now;}
                }
                if(!p.output.empty())FD_SET(p.fd,&write);
                if((!p.stream && now-p.opened>std::chrono::seconds(6)) || (!p.output.empty()&&now-p.writeStarted>std::chrono::seconds(8)))p.done=true;
            }
            timeval timeout{0,40000};
            if(select(0,&read,&write,nullptr,&timeout)==SOCKET_ERROR)break;
            for(auto& p:clients){
                if(p.done)continue;
                if(FD_ISSET(p.fd,&read)){
                    char chunk[4096];
                    const int got=recv(p.fd,chunk,sizeof chunk,0);
                    if(got==0 || (got==SOCKET_ERROR&&!wouldBlock())){p.done=true;continue;}
                    if(got>0 && p.output.empty() && !p.stream){
                        p.input.append(chunk,static_cast<size_t>(got));
                        Request req;
                        const auto parsed=parse(p.input,req);
                        if(parsed==Parse::Bad)p.output=errorReply("400 Bad Request","요청 형식을 확인해 주세요.");
                        else if(parsed==Parse::Done)handle(p,req);
                        if(!p.output.empty()){p.input.clear();p.writeStarted=Clock::now();}
                    }else if(got>0 && p.stream){p.done=true;continue;}
                }
                if(FD_ISSET(p.fd,&write)&&p.sent<p.output.size()){
                    const int sent=send(p.fd,p.output.data()+p.sent,static_cast<int>(p.output.size()-p.sent),0);
                    if(sent==SOCKET_ERROR){if(!wouldBlock())p.done=true;continue;}
                    if(sent>0){p.sent+=static_cast<size_t>(sent);p.writeStarted=Clock::now();}
                    if(p.sent==p.output.size()){p.output.clear();p.sent=0;if(!p.stream)p.done=true;}
                }
            }
            std::erase_if(clients,[](const Client& p){if(!p.done)return false;closesocket(p.fd);return true;});
            if(FD_ISSET(listener,&read)){
                const SOCKET accepted=accept(listener,nullptr,nullptr);
                if(accepted!=INVALID_SOCKET){
                    if(clients.size()>=48||!nonblock(accepted))closesocket(accepted);
                    else {clients.emplace_back();clients.back().fd=accepted;}
                }
            }
        }
        for(const auto& p:clients)closesocket(p.fd);
    }
};
Listener::Listener(Room& room):impl(std::make_unique<Impl>(room)){}
Listener::~Listener(){stop();}
bool Listener::start(bool loopback,std::string& error,const std::filesystem::path& portraits){
    auto& p=*impl;
    error.clear();
    if(p.thread.joinable())return true;
    const auto room=p.room.snapshot();
    if(!room.open||room.code.size()!=8){error="먼저 행사 접수를 열어 주세요.";return false;}
    WSADATA data{};
    if(WSAStartup(MAKEWORD(2,2),&data)!=0){error="Windows 네트워크를 시작할 수 없습니다.";return false;}
    p.initialized=true;
    const auto ip=loopback?std::string("127.0.0.1"):privateAddress();
    if(ip.empty()){error="행사장 Wi-Fi 또는 유선 사설 네트워크에 연결해 주세요. 공용 PC 접수는 계속 이용할 수 있습니다.";stop();return false;}
    sockaddr_in address{};address.sin_family=AF_INET;inet_pton(AF_INET,ip.c_str(),&address.sin_addr);
    p.listener=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    BOOL exclusive=TRUE;
    if(p.listener==INVALID_SOCKET || setsockopt(p.listener,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,reinterpret_cast<const char*>(&exclusive),sizeof exclusive)==SOCKET_ERROR){
        error="참가 접속 소켓을 열 수 없습니다.";stop();return false;
    }
    int port=8787;
    for(;port<=8799;++port){address.sin_port=htons(static_cast<unsigned short>(port));if(bind(p.listener,reinterpret_cast<const sockaddr*>(&address),sizeof address)==0)break;}
    if(port>8799||listen(p.listener,24)!=0||!nonblock(p.listener)){error="접속 포트 8787~8799를 열 수 없습니다.";stop();return false;}
    std::array<bool,TypeCount> present{};
    for(int i=0;i<TypeCount;++i){
        auto& bytes=p.photos[i];bytes.clear();
        if(portraits.empty())continue;
        std::ifstream image(portraits/(std::to_string(i)+".jpg"),std::ios::binary|std::ios::ate);
        const auto size=image.tellg();
        if(size<4||size>1024*1024)continue;
        image.seekg(0);bytes.resize(static_cast<size_t>(size));
        if(!image.read(bytes.data(),static_cast<std::streamsize>(size)) ||
            static_cast<unsigned char>(bytes[0])!=0xff || static_cast<unsigned char>(bytes[1])!=0xd8 ||
            static_cast<unsigned char>(bytes[bytes.size()-2])!=0xff || static_cast<unsigned char>(bytes.back())!=0xd9){bytes.clear();continue;}
        present[i]=true;
    }
    p.room.portraits(present);
    p.host=ip+":"+std::to_string(port);p.root="/r/"+room.code+"/";p.stopFlag.store(false);
    try { p.thread=std::thread([&p]{p.run();}); }
    catch(...) {error="참가 접속 처리를 시작할 수 없습니다.";stop();return false;}
    return true;
}
void Listener::stop(){
    auto& p=*impl;
    p.stopFlag.store(true);
    if(p.thread.joinable())p.thread.join();
    if(p.listener!=INVALID_SOCKET){closesocket(p.listener);p.listener=INVALID_SOCKET;}
    if(p.initialized){WSACleanup();p.initialized=false;}
    p.host.clear();p.root.clear();
}
std::string Listener::url() const {return impl->host.empty()?std::string():"http://"+impl->host+impl->root;}
}
