#include "DerbyCore.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <numeric>
#include <random>

namespace derby {
namespace {
constexpr double CirclePi = 3.14159265358979323846;
constexpr double Straight = (CourseLength - 2.0 * CirclePi * TurnRadius) / 2.0;
constexpr int FinishMm = 1200000;
struct CourseFrame { double x, y, yaw; bool turning; };
CourseFrame Center(double distance) {
    double d = std::fmod(distance + Straight / 2.0, CourseLength);
    if (d < 0) d += CourseLength;
    const double west = -Straight / 2.0, east = Straight / 2.0;
    if (d < Straight) return {west + d, 0, 0, false};
    d -= Straight;
    if (d < CirclePi * TurnRadius) {
        const double a = d / TurnRadius;
        return {east + TurnRadius * std::sin(a), TurnRadius * (1.0 - std::cos(a)), a, true};
    }
    d -= CirclePi * TurnRadius;
    if (d < Straight) return {east - d, 2 * TurnRadius, CirclePi, false};
    const double a = (d - Straight) / TurnRadius;
    return {west - TurnRadius * std::sin(a), TurnRadius * (1.0 + std::cos(a)), CirclePi + a, true};
}
struct Stream {
    std::mt19937 bits;
    explicit Stream(std::uint32_t seed) : bits(seed) {}
    double Unit() { return static_cast<double>(bits()) / 4294967296.0; }
    int Index(int count) { return static_cast<int>(Unit() * count); }
    Order Shuffled() {
        Order order{};
        std::iota(order.begin(), order.end(), 0);
        for (int i = HorseCount-1; i > 0; --i) std::swap(order[i],order[Index(i+1)]);
        return order;
    }
};
double SameTimePrecision(double seconds) { return std::round(seconds * 1000000.0) / 1000000.0; }
double SafeTime(double seconds, double maximum) {
    return std::isfinite(seconds) ? std::clamp(seconds, 0.0, maximum) : 0;
}
bool Fail(std::string& error, const char* message) { error = message; return false; }
}

Pose TrackAt(double station, double lateral) {
    const CourseFrame f = Center(station);
    Pose p;
    p.x = f.x + lateral * std::sin(f.yaw);
    p.y = f.y - lateral * std::cos(f.yaw);
    p.yaw = f.yaw; p.distance = station; p.lateral = lateral;
    return p;
}

double Plan::Duration() const { return *std::max_element(finish.begin(), finish.end()); }
Pose Plan::Sample(int horse, double seconds) const {
    if (horse < 0 || horse >= HorseCount || frames.size() < 2) return {};
    const double f = SafeTime(seconds, (frames.size()-1) * Step) / Step;
    const auto i = std::min(static_cast<size_t>(f), frames.size()-2);
    const double a = std::clamp(f - i, 0.0, 1.0);
    const Node& first = frames[i][horse];
    const Node& next = frames[i+1][horse];
    const double s = (first.stationMm + (next.stationMm-first.stationMm)*a) / 1000.0;
    const double l = (first.lateralMm + (next.lateralMm-first.lateralMm)*a) / 1000.0;
    Pose p = TrackAt(s,l);
    const auto frame = Center(s);
    const double ds = (next.stationMm-first.stationMm) / (1000.0*Step);
    const double dl = (next.lateralMm-first.lateralMm) / (1000.0*Step);
    const double tangential = ds * (frame.turning ? (1.0 + l/TurnRadius) : 1.0);
    p.speed = std::hypot(tangential, dl);
    p.yaw -= std::atan2(dl,tangential);
    // Sample ahead/behind the shoulders of the corner to ease into the lean.
    double turnWeight = 0;
    for (int offset=-4; offset<=4; ++offset) turnWeight += Center(s+offset*1.5).turning ? 1.0/9.0 : 0;
    p.bank = turnWeight * std::atan(p.speed*p.speed / (9.81*(TurnRadius+l))) * 0.38;
    return p;
}
Order Plan::Ranking(double seconds) const {
    Order ids{}; std::iota(ids.begin(),ids.end(),0);
    const double t = SafeTime(seconds, Duration());
    std::array<double,HorseCount> distance{};
    for (int id:ids) distance[id] = Sample(id,t).distance;
    std::sort(ids.begin(),ids.end(),[&](int a,int b) {
        const bool fa = finish[a] <= t, fb = finish[b] <= t;
        if (fa != fb) return fa;
        if (fa && finish[a]!=finish[b]) return finish[a]<finish[b];
        if (!fa && distance[a]!=distance[b]) return distance[a]>distance[b];
        return a<b;
    });
    return ids;
}
int Plan::Place(int horse, double seconds) const {
    if (horse<0 || horse>=HorseCount || frames.empty()) return 0;
    const Order order=Ranking(seconds);
    for (int i=0; i<HorseCount; ++i) {
        if (order[i]==horse || (seconds>=finish[horse] && finish[order[i]]==finish[horse])) return i+1;
    }
    return 0;
}
Plan MakePlan(const Rules& rules, std::uint32_t seed) {
    Plan plan; plan.seed = seed;
    std::string validation;
    if(!rules.Validate(validation))return plan;
    Stream rng(seed);
    const Order lanes=rng.Shuffled(), actors=rng.Shuffled();
    const int count=rules.eventMin+rng.Index(rules.eventMax-rules.eventMin+1);
    for (int i=0;i<count;++i) {
        const double start = 12.0 + (39.0/count)*(i+rng.Unit()*0.6);
        plan.events.push_back({actors[i], start, 2.8+rng.Unit()*1.5});
    }
    struct Form { double cruise, early, kick, wave, lateralPhase; };
    std::array<Form,HorseCount> form{};
    std::array<double,HorseCount> station{};
    auto lane = [&](int h,double t) {
        return (lanes[h]-3.5)*1.55 + 0.095*std::sin(0.34*t+form[h].lateralPhase);
    };
    std::array<Node,HorseCount> first{};
    for (int i=0;i<HorseCount;++i) {
        form[i]={rules.paceCm[i]/100.0+(rng.Unit()-.5)*.9, (rng.Unit()-.5)*3.0,
                 (rng.Unit()-.5)*3.5, rng.Unit()*2*CirclePi, rng.Unit()*2*CirclePi};
        first[i]={0,static_cast<int>(std::lround(lane(i,0)*1000))};
    }
    plan.frames.push_back(first);
    plan.frames.reserve(920);
    int crossing=0;
    for(int n=1;n<=1200 && crossing<HorseCount;++n) {
        const double t=(n-.5)*Step;
        std::array<Node,HorseCount> nodes{};
        for (int h=0;h<HorseCount;++h) {
            const auto& f=form[h]; const double s=station[h], l=lane(h,t);
            const double progress=s/CourseLength;
            const double lift=std::clamp((progress-.63)/.34,0.0,1.0);
            double speed=f.cruise + f.early*std::exp(-t/19.0) + (1.1+f.kick)*lift
                       + .85*std::sin(t*.17+f.wave) + .42*std::sin(t*.37+.5*f.wave);
            speed *= 1.0-std::exp(-t/.88);
            for (const auto& e:plan.events) {
                if (e.horse==h && t>e.start && t<e.start+e.duration)
                    speed -= rules.gagDragCm[h]/100.0 * std::pow(std::sin(CirclePi*(t-e.start)/e.duration),2);
            }
            if (plan.finish[h] > 0)
                speed = std::max(2.0,speed*std::exp(-(t-plan.finish[h])/5.0));
            // A common finish line and common starting line mean outer paths
            // physically travel further. Divide physical speed by the metric.
            const bool corner=Center(s+speed*Step*.5).turning;
            station[h] += std::max(0.01,speed)*Step / (corner ? 1+l/TurnRadius : 1.0);
            nodes[h] = {static_cast<int>(std::lround(station[h]*1000)),static_cast<int>(std::lround(lane(h,n*Step)*1000))};
            const int prev=plan.frames.back()[h].stationMm, now=nodes[h].stationMm;
            if (prev<FinishMm && now>=FinishMm) {
                const double fraction=static_cast<double>(FinishMm-prev)/(now-prev);
                plan.finish[h]=SameTimePrecision(((n-1)+fraction)*Step);
                ++crossing;
            }
        }
        plan.frames.push_back(nodes);
    }
    return plan;
}
int Rules::MaxStake(std::int64_t balance) const {
    if (unit<=0 || balance<minimum) return 0;
    const int cap=static_cast<int>(std::min<std::int64_t>(maximum,balance));
    return cap - cap%unit;
}
int Rules::DefaultStake(std::int64_t balance) const {return std::min(defaultStake,MaxStake(balance));}
bool Rules::Validate(std::string& error) const {
    if (version!=1) return Fail(error,"규칙 파일의 버전을 지원하지 않습니다.");
    if (races<1 || races>25 || startPoints<0 || startPoints>100000000)
        return Fail(error,"시리즈 경기 수(1~25) 또는 시작 포인트(0~1억)를 확인하세요.");
    if (unit<=0 || minimum<=0 || maximum<minimum || maximum>1000000 || defaultStake<minimum ||
        defaultStake>maximum || minimum%unit || maximum%unit || defaultStake%unit)
        return Fail(error,"최소·최대·기본 금액은 양수이며 단위의 배수여야 합니다. 최대 한도는 100만 P입니다.");
    if ((deadHeatFull!=0 && deadHeatFull!=1) || eventMin<2 || eventMax>4 || eventMin>eventMax)
        return Fail(error,"공동우승은 0 또는 1, 경기당 사건 범위는 2~4로 지정하세요.");
    for (int h=0;h<HorseCount;++h)
        if (odds100[h]<100 || odds100[h]>10000 || paceCm[h]<1600 || paceCm[h]>1800 ||
            gagDragCm[h]<0 || gagDragCm[h]>300)
            return Fail(error,"배당은 100~10000, 속도는 1600~1800 cm/s, 개그 감속은 0~300 cm/s 범위입니다.");
    error.clear();return true;
}
void Series::New(const Rules& rules) {
    *this=Series{};
    const auto ticks=std::chrono::system_clock::now().time_since_epoch().count();
    std::random_device noise;
    seriesId=(static_cast<std::uint64_t>(ticks)^ (static_cast<std::uint64_t>(noise())<<22)) & 0x01ffffffffffffffULL;
    if (!seriesId) seriesId=1;
    balance=rules.startPoints; roundLimit=rules.races; snapshot=rules;
}
bool Series::Confirm(const Rules& rules,std::uint32_t seed,int horse,int stake,std::string& error) {
    if (phase!=Phase::Selecting || !seriesId) return Fail(error,"확정 가능한 경기가 없습니다.");
    if (!rules.Validate(error)) return false;
    if (horse < -1 || horse>=HorseCount || (horse==-1 && stake!=0))
        return Fail(error,"관전은 0 P로, 단승은 출전자 한 명을 선택하세요.");
    if (horse>=0 && (stake<rules.minimum || stake>rules.MaxStake(balance) || stake%rules.unit))
        return Fail(error,"포인트가 잔액·허용 범위·설정 단위를 충족하지 않습니다.");
    Plan candidate=MakePlan(rules,seed);
    if (*std::min_element(candidate.finish.begin(),candidate.finish.end())<=0)
        return Fail(error,"경주를 생성하지 못했습니다. 포인트를 그대로 보관합니다.");
    plan=std::move(candidate); snapshot=rules;
    ticket={horse,stake,horse>=0?rules.odds100[horse]:0,0};
    raceId=seriesId*32+round; balance-=stake; elapsed=0; phase=Phase::Running;
    error.clear(); return true;
}
void Series::Advance(double seconds) {
    if (phase==Phase::Running && std::isfinite(seconds) && seconds>0)
        elapsed=std::min(plan.Duration(),elapsed+seconds);
}
bool Series::Settle(std::string& error) {
    if (phase!=Phase::Running || elapsed<plan.Duration()) return Fail(error,"결승 판정 전이거나 이미 정산한 경기입니다.");
    const double first=*std::min_element(plan.finish.begin(),plan.finish.end());
    if (ticket.horse>=0 && plan.finish[ticket.horse]==first) {
        const auto winners=std::count(plan.finish.begin(),plan.finish.end(),first);
        const int divisor=snapshot.deadHeatFull ? 1 : static_cast<int>(winners);
        ticket.payout=static_cast<std::int64_t>(ticket.stake)*ticket.odds100/(100*divisor);
    }
    balance+=ticket.payout; phase=Phase::Results; error.clear();return true;
}
bool Series::Next(std::string& error) {
    if (phase!=Phase::Results) return Fail(error,"정산 후 다음 경기로 이동할 수 있습니다.");
    if (round==roundLimit) {phase=Phase::Complete;}
    else {
        history.push_back({raceId,snapshot,ticket,std::move(plan)});
        ++round; phase=Phase::Selecting; raceId=0; ticket={};plan={}; elapsed=0;
    }
    error.clear();return true;
}
} // namespace derby
