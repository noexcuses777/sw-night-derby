#include "DerbyCore.h"
#include "EventRace.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>
#include <type_traits>

#ifdef _WIN32
#if defined(PLATFORM_WINDOWS) && PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#else
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace derby {
namespace {
using Path=std::filesystem::path;
using Bytes=std::vector<std::uint8_t>;
constexpr char Magic[]="ODDBSAVE";
constexpr std::size_t MaxBytes=8*1024*1024;
std::uint64_t NextRevision(std::uint64_t old) {
    const auto now=std::chrono::system_clock::now().time_since_epoch().count();
    return std::max(old+1,static_cast<std::uint64_t>(now));
}
Path WithSuffix(Path p,const char* suffix) {p+=suffix;return p;}
bool SaveFail(std::string& e,const char* m){e=m;return false;}
// The on-disk format uses little endian, fixed widths and IEEE-754 doubles.
struct Writer {
    Bytes b;
    void U32(std::uint32_t v){for(int i=0;i<4;++i)b.push_back(static_cast<std::uint8_t>(v>>(i*8)));}
    void U64(std::uint64_t v){for(int i=0;i<8;++i)b.push_back(static_cast<std::uint8_t>(v>>(i*8)));}
    void I32(int v){U32(static_cast<std::uint32_t>(v));}
    void Real(double d){std::uint64_t u;std::memcpy(&u,&d,8);U64(u);}
    void Str(const std::string& s){U32(static_cast<std::uint32_t>(s.size()));b.insert(b.end(),s.begin(),s.end());}
};
struct Reader {
    const Bytes& b; size_t at=0;bool good=true;
    std::uint64_t Bits(size_t n){
        if (n>b.size()-at){good=false;return 0;}
        std::uint64_t v=0;
        for(size_t i=0;i<n;++i)v|=static_cast<std::uint64_t>(b[at++])<<(i*8);
        return v;
    }
    std::uint32_t U32(){return static_cast<std::uint32_t>(Bits(4));}
    int I32(){const auto u=U32();std::int32_t i;std::memcpy(&i,&u,4);return i;}
    std::uint64_t U64(){return Bits(8);}
    double Real(){const auto u=U64();double d;std::memcpy(&d,&u,8);if(!std::isfinite(d))good=false;return d;}
    std::string Str(){
        const auto n=U32();
        if(n>128 || n>b.size()-at){good=false;return {};}
        const std::string s(reinterpret_cast<const char*>(b.data()+at),n);at+=n;return s;
    }
};
std::uint32_t Crc(const Bytes& b,size_t from) {
    static const auto table=[] {
        std::array<std::uint32_t,256> t{};
        for(std::uint32_t i=0;i<256;++i) {
            std::uint32_t v=i;
            for(int k=0;k<8;++k) v=(v>>1) ^ (v&1 ? 0xedb88320u : 0u);
            t[i]=v;
        }
        return t;
    }();
    std::uint32_t c=~0u;
    for(size_t i=from;i<b.size();++i)c=table[(c^b[i])&255]^(c>>8);
    return ~c;
}
void PutRules(Writer& w,const Rules& r){
    for(int x:{r.version,r.startPoints,r.races,r.minimum,r.maximum,r.unit,r.defaultStake,r.deadHeatFull,r.eventMin,r.eventMax})w.I32(x);
    for(const auto* a:{&r.odds100,&r.paceCm,&r.gagDragCm})for(int x:*a)w.I32(x);
}
bool GetRules(Reader& f,Rules& r){
    for(int* i:{&r.version,&r.startPoints,&r.races,&r.minimum,&r.maximum,&r.unit,&r.defaultStake,&r.deadHeatFull,&r.eventMin,&r.eventMax})*i=f.I32();
    for(auto* a:{&r.odds100,&r.paceCm,&r.gagDragCm})for(int& x:*a)x=f.I32();
    std::string e;return f.good && r.Validate(e);
}
void PutTicket(Writer& w,const Ticket& t){w.I32(t.horse);w.I32(t.stake);w.I32(t.odds100);w.U64(t.payout);}
bool GetTicket(Reader& f,Ticket& t){
    t.horse=f.I32();t.stake=f.I32();t.odds100=f.I32();
    const auto payout=f.U64();
    if(payout>100000000LL || t.horse < -1 || t.horse>=HorseCount || t.stake<0 || t.stake>1000000) return false;
    t.payout=static_cast<std::int64_t>(payout);
    return f.good && (t.horse<0 ? (t.stake==0 && t.odds100==0 && payout==0) :
                         (t.stake>0 && t.odds100>=100 && t.odds100<=10000));
}
void PutPlan(Writer& w,const Plan& p){
    w.U32(p.seed);w.Str(p.engine);
    for(double d:p.finish)w.Real(d);
    w.U32(static_cast<std::uint32_t>(p.events.size()));
    for(const auto& e:p.events){w.I32(e.horse);w.Real(e.start);w.Real(e.duration);}
    w.U32(static_cast<std::uint32_t>(p.frames.size()));
    for(const auto& frame:p.frames)for(const auto& h:frame){w.I32(h.stationMm);w.I32(h.lateralMm);}
}
bool GetPlan(Reader& f,Plan& p,bool active){
    p.seed=f.U32();p.engine=f.Str();
    for(double& d:p.finish){d=f.Real();if (active ? (d<40 || d>120) : d!=0)return false;}
    const auto count=f.U32();
    if(active ? (count<2 || count>4) : count!=0)return false;
    double previousEnd=0;
    for(unsigned n=0;n<count;++n) {
        Event e{f.I32(),f.Real(),f.Real()};
        if(e.horse<0 || e.horse>=HorseCount || e.start<previousEnd || e.duration<2 || e.duration>5 ||
           e.start+e.duration>p.Duration()-6)return false;
        previousEnd=e.start+e.duration;p.events.push_back(e);
    }
    const auto frames=f.U32();
    if(active ? (frames<2 || frames>1201) : frames!=0)return false;
    if(frames>(f.b.size()-f.at)/(HorseCount*8))return false;
    p.frames.resize(frames);
    std::array<bool,HorseCount> crossed{};
    for(size_t i=0;i<frames;++i) for(int h=0;h<HorseCount;++h){
        auto& n=p.frames[i][h]; n.stationMm=f.I32();n.lateralMm=f.I32();
        if(n.stationMm<0 || n.stationMm>1500000 || std::abs(static_cast<long long>(n.lateralMm))>6500)return false;
        if(!i){if(n.stationMm!=0)return false;continue;}
        const int before=p.frames[i-1][h].stationMm, delta=n.stationMm-before;
        if(delta<=0 || delta>4000)return false;
        if(before<1200000 && n.stationMm>=1200000){
            const double t=(i-1+static_cast<double>(1200000-before)/delta)*Step;
            if(std::abs(t-p.finish[h])>.00000051)return false;
            crossed[h]=true;
        }
    }
    return f.good && (!active || std::all_of(crossed.begin(),crossed.end(),[](bool v){return v;}));
}
bool GoodSettlement(const Ticket& t,const Rules& r,const Plan& p,bool settled) {
    if(t.horse<0)return t.payout==0;
    if(t.stake<r.minimum || t.stake>r.maximum || t.stake%r.unit || t.odds100!=r.odds100[t.horse])return false;
    std::int64_t expected=0;
    const double first=*std::min_element(p.finish.begin(),p.finish.end());
    if(settled && p.finish[t.horse]==first) {
        const auto winners=std::count(p.finish.begin(),p.finish.end(),first);
        expected=static_cast<std::int64_t>(t.stake)*t.odds100/(100*(r.deadHeatFull?1:winners));
    }
    return t.payout==expected;
}
Bytes Encode(const Series& s,std::uint64_t generation) {
    Writer w;
    w.b.insert(w.b.end(),Magic,Magic+8); w.U32(0);
    // Envelope v1 remains readable if a later build changes the plan schema.
    w.U32(1);w.U32(PlanVersion);w.U64(generation);w.U64(s.seriesId);w.U64(s.raceId);
    w.I32(s.round);w.I32(s.roundLimit);w.I32(static_cast<int>(s.phase));w.U64(s.balance);
    PutTicket(w,s.ticket);w.Real(s.elapsed);PutRules(w,s.snapshot);
    PutPlan(w,s.plan);w.U32(static_cast<std::uint32_t>(s.history.size()));
    for(const auto& r:s.history){w.U64(r.id);PutRules(w,r.rules);PutTicket(w,r.ticket);PutPlan(w,r.plan);}
    const auto crc=Crc(w.b,12);
    for(int i=0;i<4;++i)w.b[8+i]=static_cast<std::uint8_t>(crc>>(8*i));
    return std::move(w.b);
}
bool Account(Reader& f,Series& s,unsigned& schema,std::string& e){
    if(f.b.size()<100 || std::memcmp(f.b.data(),Magic,8)!=0)return SaveFail(e,"저장 파일 식별 정보가 손상되었습니다.");
    f.at=8;
    if(f.U32()!=Crc(f.b,12))return SaveFail(e,"저장 파일의 무결성 검사가 실패했습니다.");
    if(f.U32()!=1)return SaveFail(e,"지원하지 않는 계정 저장 형식입니다. 백업 복구 또는 새 시리즈를 선택하세요.");
    schema=f.U32();s.revision=f.U64();s.seriesId=f.U64();s.raceId=f.U64();
    s.round=f.I32();s.roundLimit=f.I32();const int phase=f.I32();const auto balance=f.U64();
    if(!s.seriesId || s.seriesId>0x01ffffffffffffffULL || !s.revision || s.round<1 || s.roundLimit<s.round ||
       s.roundLimit>25 || phase<0 || phase>3 || balance>2600000000LL || !GetTicket(f,s.ticket))
        return SaveFail(e,"저장된 경기 번호 또는 계정 값이 유효하지 않습니다.");
    s.phase=static_cast<Phase>(phase);s.balance=static_cast<std::int64_t>(balance);
    if(s.phase==Phase::Selecting ? (s.raceId!=0 || s.ticket.horse!=-1) : (s.raceId!=s.seriesId*32+s.round))return SaveFail(e,"경기 ID와 처리 상태가 일치하지 않습니다.");
    if(s.phase==Phase::Running && s.ticket.payout!=0)return SaveFail(e,"진행 중 티켓에 지급 기록이 존재합니다.");
    return true;
}
bool Decode(const Bytes& bytes,Series& out,std::string& error) {
    Reader f{bytes};Series s;unsigned schema=0;
    if(!Account(f,s,schema,error))return false;
    if(schema!=PlanVersion)return SaveFail(error,"경주 버전이 다릅니다. 진행 중 티켓의 일회 환급을 선택할 수 있습니다.");
    s.elapsed=f.Real();
    const bool active=s.phase!=Phase::Selecting;
    if(!GetRules(f,s.snapshot) || !GetPlan(f,s.plan,active) || s.elapsed<0 || s.elapsed>s.plan.Duration() ||
       ((s.phase==Phase::Results || s.phase==Phase::Complete) && s.elapsed!=s.plan.Duration()) ||
       (s.phase==Phase::Complete && s.round!=s.roundLimit) ||
       !GoodSettlement(s.ticket,s.snapshot,s.plan,s.phase==Phase::Results || s.phase==Phase::Complete))
        return SaveFail(error,"경주 궤적·티켓 또는 정산 정보가 일치하지 않습니다.");
    const auto count=f.U32();
    if(count>static_cast<unsigned>(s.round-1))return SaveFail(error,"시리즈 이력 길이가 잘못되었습니다.");
    for(unsigned i=0;i<count;++i){
        CompletedRace r;r.id=f.U64();
        const std::uint64_t expected=s.seriesId*32+s.round-count+i;
        if(r.id!=expected || !GetRules(f,r.rules) || !GetTicket(f,r.ticket) || !GetPlan(f,r.plan,true) ||
           !GoodSettlement(r.ticket,r.rules,r.plan,true))
            return SaveFail(error,"이전 경기 기록을 복원할 수 없습니다.");
        s.history.push_back(std::move(r));
    }
    if(!f.good || f.at!=bytes.size())return SaveFail(error,"저장 파일 길이가 유효하지 않습니다.");
    out=std::move(s);error.clear();return true;
}
bool ReadBytes(const Path& path,Bytes& bytes,std::string& e){
    std::ifstream in(path,std::ios::binary|std::ios::ate);
    if(!in || in.tellg()<0 || in.tellg()>static_cast<std::streamoff>(MaxBytes))return SaveFail(e,"저장 파일이 없거나 읽기 범위를 초과합니다.");
    bytes.resize(static_cast<size_t>(in.tellg()));in.seekg(0);
    if(!in.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size())))return SaveFail(e,"저장 파일 읽기에 실패했습니다.");
    return true;
}
struct SaveLock {
#ifdef _WIN32
    HANDLE file=INVALID_HANDLE_VALUE;
    explicit SaveLock(const Path& p){file=CreateFileW(p.c_str(),GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_DELETE_ON_CLOSE,nullptr);}
    bool Held()const{return file!=INVALID_HANDLE_VALUE;}
    ~SaveLock(){if(Held()) CloseHandle(file);}
#else
    int file=-1;bool locked=false;
    explicit SaveLock(const Path& p){file=open(p.c_str(),O_CREAT|O_RDWR,0600);locked=file>=0 && flock(file,LOCK_EX|LOCK_NB)==0;}
    bool Held()const{return locked;}
    ~SaveLock(){if(file>=0)close(file);}
#endif
};
bool ReplaceWith(const Path& dest,const Bytes& b,std::string& e) {
    const auto temp=WithSuffix(dest,".tmp");
#ifdef _WIN32
    HANDLE h=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(h==INVALID_HANDLE_VALUE)return SaveFail(e,"임시 저장 파일을 열 수 없습니다.");
    DWORD written=0;
    const bool ok=WriteFile(h,b.data(),static_cast<DWORD>(b.size()),&written,nullptr) && written==b.size() && FlushFileBuffers(h);
    CloseHandle(h);
    if(!ok || !MoveFileExW(temp.c_str(),dest.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
        return SaveFail(e,"저장 파일을 교체하지 못했습니다. 이전 기록을 유지합니다.");
#else
    const int fd=open(temp.c_str(),O_CREAT|O_TRUNC|O_WRONLY,0600);
    if(fd<0)return SaveFail(e,"임시 저장 파일을 열 수 없습니다.");
    size_t written=0;
    while(written<b.size()){
        const auto n=write(fd,b.data()+written,b.size()-written);if(n<=0)break;written+=static_cast<size_t>(n);
    }
    const bool ok=written==b.size() && fsync(fd)==0;close(fd);
    if(!ok || rename(temp.c_str(),dest.c_str())!=0)return SaveFail(e,"저장 파일을 교체하지 못했습니다.");
#endif
    return true;
}
}
bool LoadSeries(const Path& path,Series& out,std::string& error){
    Bytes bytes;return ReadBytes(path,bytes,error) && Decode(bytes,out,error);
}
bool SaveSeries(const Path& path,Series& s,std::string& error) {
    std::error_code ec;
    if(!path.parent_path().empty())std::filesystem::create_directories(path.parent_path(),ec);
    if(ec)return SaveFail(error,"저장 폴더를 만들 수 없습니다.");
    SaveLock lock(WithSuffix(path,".lock"));
    if(!lock.Held())return SaveFail(error,"다른 저장 작업이 진행 중입니다.");
    Bytes previous;unsigned schema=0;Series prior;
    const bool exists=std::filesystem::exists(path,ec);
    if(ec)return SaveFail(error,"기존 파일 상태를 확인할 수 없습니다.");
    if(exists && !ReadBytes(path,previous,error))return false;
    Reader account{previous};
    const bool valid=exists && Account(account,prior,schema,error);
    const bool fresh=s.revision==0 && s.phase==Phase::Selecting && s.round==1;
    if(exists && !fresh && (!valid || prior.revision!=s.revision || prior.seriesId!=s.seriesId))
        return SaveFail(error,"다른 저장 기록이 있거나 원본이 손상되었습니다. 다시 불러오세요.");
    if(!exists && s.revision!=0)return SaveFail(error,"진행 중인 저장 파일이 사라졌습니다. 복구를 확인하세요.");
    const std::uint64_t next=NextRevision(valid?prior.revision:0);
    const auto bytes=Encode(s,next);
    Series verify;
    if(!Decode(bytes,verify,error))return false;
    if(exists && !ReplaceWith(WithSuffix(path,valid?".bak":".rejected"),previous,error))return false;
    if(!ReplaceWith(path,bytes,error))return false;
    s.revision=next;error.clear();return true;
}
bool RestoreBackup(const Path& path,Series& out,std::string& error) {
    SaveLock lock(WithSuffix(path,".lock"));
    if(!lock.Held())return SaveFail(error,"다른 저장 작업이 진행 중입니다.");
    Bytes backup,old; Series restored;
    if(!ReadBytes(WithSuffix(path,".bak"),backup,error) || !Decode(backup,restored,error))return false;
    std::error_code ec;
    if(std::filesystem::exists(path,ec)){
        if(!ReadBytes(path,old,error) || !ReplaceWith(WithSuffix(path,".rejected"),old,error))return false;
    }
    restored.revision=NextRevision(restored.revision);
    if(!ReplaceWith(path,Encode(restored,restored.revision),error))return false;
    out=std::move(restored);error.clear();return true;
}
bool RefundIncompatible(const Path& path,Series& out,std::string& error) {
    SaveLock lock(WithSuffix(path,".lock"));
    if(!lock.Held())return SaveFail(error,"다른 저장 작업이 진행 중입니다.");
    Bytes bytes;
    if(!ReadBytes(path,bytes,error))return false;
    Series s;Reader f{bytes};unsigned schema=0;
    if(!Account(f,s,schema,error))return false;
    if(schema==PlanVersion || s.phase!=Phase::Running)return SaveFail(error,"환급 대상인 구버전 진행 중 티켓이 없습니다.");
    s.balance+=s.ticket.stake;s.ticket={};s.raceId=0;s.phase=Phase::Selecting;s.revision=NextRevision(s.revision);
    const auto next=Encode(s,s.revision);
    Series verify;
    if(!Decode(next,verify,error) || !ReplaceWith(WithSuffix(path,".incompatible"),bytes,error) || !ReplaceWith(path,next,error))return false;
    out=std::move(s);error.clear();return true;
}
} // namespace derby

namespace derby::event {
namespace {
constexpr char EventMagic[]="ODDRUN01";
size_t EventCount(unsigned rules,size_t entrants) {
    return 2*entrants + (rules>=6 ? 11 : rules==5 ? 5 : 1);
}

bool ValidName(const std::string& name) {
    if (name.empty() || name.size()>128) return false;
    for (size_t at=0;at<name.size();) {
        const unsigned first=static_cast<unsigned char>(name[at++]);
        if (first<0x20 || first==0x7f) return false;
        if (first<0x80) continue;
        const int tail=first<0xe0?1:first<0xf0?2:3;
        if (first<0xc2 || first>0xf4 || name.size()-at<static_cast<size_t>(tail)) return false;
        unsigned scalar=first & (0x7fU>>(tail+1));
        for (int i=0;i<tail;++i) {
            const unsigned b=static_cast<unsigned char>(name[at++]);
            if ((b & 0xc0)!=0x80) return false;
            scalar=(scalar<<6)|(b&0x3f);
        }
        if ((tail==2 && scalar<0x800) || (tail==3 && scalar<0x10000) ||
            (scalar>=0xd800 && scalar<=0xdfff) || scalar>0x10ffff) return false;
    }
    return true;
}
bool ValidEventRun(const RacePlan& p,const std::vector<std::string>& names,double elapsed) {
    const auto n=p.types.size();
    if (n<2 || n>MaxEntrants || !ValidName(p.engine) || !p.rulesVersion || p.rulesVersion>CompetitionRulesVersion ||
        names.size()!=n || p.finish.size()!=n || p.keys.size()%n || p.events.size()!=EventCount(p.rulesVersion,n)) return false;
    const size_t frames=p.keys.size()/n;
    const bool twoLaps=p.rulesVersion>=6;
    const int lineMm=static_cast<int>(p.RaceDistance()*1000.);
    if (frames<2 || frames>(twoLaps?3400u:2100u) || !std::isfinite(elapsed) || elapsed<0 || elapsed>(frames-1)*SampleStep) return false;
    std::array<bool,MaxEntrants> used{};
    std::array<int,MaxEntrants> cueMask{};
    std::array<double,MaxEntrants> previousEnd{};
    int tumbles=0,encores=0,lineBeats=0,rivals=0,responses=0;
    double lastStart=-1;
    for (const auto& cue:p.events) {
        const int kind=static_cast<int>(cue.kind);
        const bool repeatable=twoLaps && (cue.kind==CueKind::Encore || cue.kind==CueKind::Rival || cue.kind==CueKind::Response);
        if (cue.slot<0 || static_cast<size_t>(cue.slot)>=n || kind<0 || kind>(twoLaps?6:p.rulesVersion==5?4:2) ||
            !std::isfinite(cue.start) || !std::isfinite(cue.duration) || cue.start<0 ||
            cue.start<lastStart || cue.duration<.1 || cue.duration>8 ||
            cue.start+cue.duration>(frames-1)*SampleStep || (!repeatable && (cueMask[cue.slot] & (1<<kind))) ||
            (twoLaps && cue.start<previousEnd[cue.slot])) return false;
        lastStart=cue.start;
        previousEnd[cue.slot]=cue.start+cue.duration;
        cueMask[cue.slot]|=1<<kind;
        if (cue.kind==CueKind::Tumble) ++tumbles;
        if (cue.kind==CueKind::Encore) ++encores;
        if (cue.kind==CueKind::LineBeat) ++lineBeats;
        if (cue.kind==CueKind::Rival) ++rivals;
        if (cue.kind==CueKind::Response) ++responses;
    }
    if (tumbles!=1 || (p.rulesVersion>=5 && (encores!=(twoLaps?4:2) || lineBeats!=2)) ||
        (twoLaps && (rivals!=2 || responses!=2))) return false;
    for (size_t slot=0;slot<n;++slot) {
        const int type=p.types[slot];
        if (type<0 || type>=MaxEntrants || used[type] || !ValidName(names[slot]) ||
            (cueMask[slot]&5)!=5 || !std::isfinite(p.finish[slot]) ||
            p.finish[slot]<(twoLaps?125.:60.) || p.finish[slot]>(twoLaps?160.:95.)) return false;
        used[type]=true;
        int previous=0,previousTravel=0;
        bool crossed=false;
        for (size_t i=0;i<frames;++i) {
            const auto& node=p.keys[i*n+slot];
            if (node.stationMm<0 || node.stationMm>lineMm+200000 || node.travelMm<0 || node.travelMm>lineMm+300000 ||
                std::abs(node.lateralMm*0.001)>TurfRailOffset) return false;
            if (i==0 && (node.stationMm || node.travelMm)) return false;
            if (i && (node.stationMm<previous || node.stationMm-previous>1900 ||
                      node.travelMm<previousTravel || node.travelMm-previousTravel>2100)) return false;
            if (previous<lineMm && node.stationMm>=lineMm) {
                const double fraction=static_cast<double>(lineMm-previous)/(node.stationMm-previous);
                const double crossing=(i-1+fraction)*SampleStep;
                if (std::abs(crossing-p.finish[slot])>.00000051) return false;
                crossed=true;
            }
            previous=node.stationMm;previousTravel=node.travelMm;
        }
        if (!crossed) return false;
    }
    return true;
}
bool DecodeRun(const Bytes& b,RacePlan& plan,std::vector<std::string>& names,double& elapsed,std::string& error) {
    if (b.size()<40 || b.size()>1024*1024 || std::memcmp(b.data(),EventMagic,8)!=0)
        return SaveFail(error,"행사 경기 녹화 파일의 머리글이 올바르지 않습니다.");
    Reader f{b};f.at=8;
    if (f.U32()!=Crc(b,12)) return SaveFail(error,"행사 경기 녹화의 무결성 검사가 실패했습니다.");
    if (f.U32()!=RecordingVersion) return SaveFail(error,"이 버전의 행사 경기 기록은 재생할 수 없습니다.");
    RacePlan read;
    read.seed=f.U32();
    read.engine=f.Str();read.rulesVersion=f.U32();
    const double clock=f.Real();
    const auto n=f.U32(),frames=f.U32(),cues=f.U32();
    if (!read.rulesVersion || read.rulesVersion>CompetitionRulesVersion || n<2 || n>MaxEntrants ||
        frames<2 || frames>(read.rulesVersion>=6?3400u:2100u) || cues!=EventCount(read.rulesVersion,n))
        return SaveFail(error,"주행 기록의 출전자 수 또는 표본 수가 올바르지 않습니다.");
    std::vector<std::string> readNames;
    for (unsigned i=0;i<n;++i) {
        read.types.push_back(f.I32());readNames.push_back(f.Str());read.finish.push_back(f.Real());
    }
    for (unsigned i=0;i<cues;++i) {
        const int slot=f.I32(),kind=f.I32();
        const double start=f.Real(),duration=f.Real();
        const bool runningSplit=read.rulesVersion>=7 && kind==int(CueKind::Tumble) &&
            slot>=0 && size_t(slot)<read.types.size() && read.types[slot]==7;
        read.events.push_back({slot,start,duration,static_cast<CueKind>(kind),runningSplit});
    }
    const size_t count=static_cast<size_t>(frames)*n;
    if (!f.good || b.size()-f.at!=count*12) return SaveFail(error,"주행 표본의 길이를 확인할 수 없습니다.");
    read.keys.reserve(count);
    for (size_t i=0;i<count;++i) read.keys.push_back({f.I32(),f.I32(),f.I32()});
    if (!f.good || !ValidEventRun(read,readNames,clock)) return SaveFail(error,"경기 순위 또는 이동 기록이 유효하지 않습니다.");
    names=std::move(readNames);plan=std::move(read);elapsed=clock;error.clear();return true;
}
}
bool SaveRecording(const Path& path,const RacePlan& p,const std::vector<std::string>& names,
                   double elapsed,std::string& error) {
    if (!ValidEventRun(p,names,elapsed)) return SaveFail(error,"참가자 이름 또는 주행 기록을 저장할 수 없습니다.");
    Writer w;
    w.b.insert(w.b.end(),EventMagic,EventMagic+8);
    w.U32(0);w.U32(RecordingVersion);w.U32(p.seed);w.Str(p.engine);w.U32(p.rulesVersion);w.Real(elapsed);
    w.U32(static_cast<unsigned>(p.types.size()));w.U32(static_cast<unsigned>(p.keys.size()/p.types.size()));
    w.U32(static_cast<unsigned>(p.events.size()));
    for (size_t i=0;i<names.size();++i) {w.I32(p.types[i]);w.Str(names[i]);w.Real(p.finish[i]);}
    for (const auto& cue:p.events) {w.I32(cue.slot);w.I32(static_cast<int>(cue.kind));w.Real(cue.start);w.Real(cue.duration);}
    for (const auto& key:p.keys) {w.I32(key.stationMm);w.I32(key.lateralMm);w.I32(key.travelMm);}
    const auto crc=Crc(w.b,12);
    for (int i=0;i<4;++i) w.b[8+i]=static_cast<std::uint8_t>(crc>>(i*8));
    std::error_code ec;
    if (!path.parent_path().empty()) std::filesystem::create_directories(path.parent_path(),ec);
    if (ec) return SaveFail(error,"행사 기록 폴더를 열 수 없습니다.");
    SaveLock lock(WithSuffix(path,".lock"));
    if (!lock.Held()) return SaveFail(error,"다른 행사 저장 작업이 진행 중입니다.");
    if (std::filesystem::exists(path,ec)) {
        Bytes old;
        if (!ReadBytes(path,old,error)) return false;
        const bool sound=old.size()>=16 && std::memcmp(old.data(),EventMagic,8)==0 &&
            Reader{old,8}.U32()==Crc(old,12);
        if (!ReplaceWith(WithSuffix(path,sound?".bak":".rejected"),old,error)) return false;
    }
    if (ec || !ReplaceWith(path,w.b,error)) return false;
    error.clear();return true;
}
bool LoadRecording(const Path& path,RacePlan& p,std::vector<std::string>& names,double& elapsed,std::string& error) {
    Bytes b;
    return ReadBytes(path,b,error) && DecodeRun(b,p,names,elapsed,error);
}
}
