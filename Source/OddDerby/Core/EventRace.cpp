#include "EventRace.h"
#include "TwinJet.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <random>

namespace derby::event {
namespace {
constexpr double Pi = 3.14159265358979323846;
constexpr double HalfStraight = (CourseLength - 2 * Pi * TurnRadius) / 4;

struct Draw {
    std::mt19937 rng;
    explicit Draw(std::uint32_t seed) : rng(seed) {}
    double Unit() { return static_cast<double>(rng()) / 4294967296.0; }
    double Between(double low, double high) { return low + (high - low) * Unit(); }
    int Below(int n) { return static_cast<int>(Unit() * n); }
    void Shuffle(std::vector<int>& list) {
        for (int i = static_cast<int>(list.size()) - 1; i > 0; --i) std::swap(list[i], list[Below(i + 1)]);
    }
};
std::vector<int> Indices(size_t n) {
    std::vector<int> order(n);
    std::iota(order.begin(), order.end(), 0);
    return order;
}
double Ease(double u) {
    u = std::clamp(u, 0., 1.);
    return u*u*(3.-2.*u);
}
double SafeClock(double t) { return std::isfinite(t) ? std::max(0.,t) : 0.; }
double BankWeight(double station) {
    const double s=std::fmod(station+CourseLength,CourseLength);
    const auto turn=[s](double begin,double end){
        constexpr double Lead=9.;
        return Ease((s-begin+Lead)/(2.*Lead))*(1.-Ease((s-end+Lead)/(2.*Lead)));
    };
    return turn(HalfStraight,HalfStraight+Pi*TurnRadius)+turn(3*HalfStraight+Pi*TurnRadius,CourseLength-HalfStraight);
}
double CrossTime(int previousMm, int currentMm, int frame, int lineMm) {
    const double u = static_cast<double>(lineMm-previousMm)/(currentMm-previousMm);
    return std::round((frame-1+u)*SampleStep*1e6)/1e6;
}
struct Pair {
    const SampleKey *first, *next;
    double u;
};
bool Locate(const RacePlan& plan, int slot, double clock, Pair& pair) {
    const size_t count = plan.types.size();
    if (slot<0 || static_cast<size_t>(slot)>=count || plan.keys.size()<2*count) return false;
    const auto frames = plan.keys.size()/count;
    const double tick = std::min(SafeClock(clock)/SampleStep, static_cast<double>(frames-1));
    const auto i = std::min(static_cast<size_t>(tick),frames-2);
    pair = {&plan.keys[i*count+slot], &plan.keys[(i+1)*count+slot], tick-i};
    return true;
}
double Interpolate(int a, int b, double u) { return (a+(b-a)*u)*.001; }

struct Form {
    double pace, startBias, lateBias, phase, slowPhase;
};
double ForwardSpeed(const Form& f, double t) {
    const double packPace = f.pace + f.startBias*std::exp(-t/18.) +
        0.39*std::sin(t*.175 + f.phase) + 0.17*std::sin(t*.335 + f.slowPhase) +
        (0.95+f.lateBias)*Ease((t-108.)/25.);
    return packPace*(1.-std::exp(-t/.87));
}
struct RawRun {
    std::vector<double> distance;
    double crossing = 0;
    double At(double t) const {
        const double tick = std::clamp(t/SampleStep,0.,static_cast<double>(distance.size()-1));
        const auto i = std::min(static_cast<size_t>(tick),distance.size()-2);
        return distance[i]+(distance[i+1]-distance[i])*(tick-i);
    }
};
RawRun FreeRun(const Form& f,double distance) {
    RawRun r;
    r.distance.reserve(3201);
    r.distance.push_back(0.);
    for (int i=1;i<=3200;++i) {
        const double previous=r.distance.back();
        const double increment=ForwardSpeed(f,(i-.5)*SampleStep)*SampleStep;
        const double next=previous+increment;
        r.distance.push_back(next);
        if (previous<distance && next>=distance)
            r.crossing=(i-1+(distance-previous)/increment)*SampleStep;
    }
    return r;
}

std::vector<int> StartingLanes(const std::vector<int>& byPace, const std::vector<int>& types, Draw& draw) {
    // Neighbouring lanes make the nose-to-nose finish readable from a fixed
    // line camera. Both the draw and the order within this block vary by seed.
    const int count=static_cast<int>(byPace.size());
    const int group=std::min(count,3);
    const auto costume=std::find(types.begin(),types.end(),7);
    const auto costumeRank=std::find(byPace.begin(),byPace.end(),static_cast<int>(costume-types.begin()))-byPace.begin();
    const bool costumeRaces=costume!=types.end();
    const bool costumeOnPodium=costumeRaces && costumeRank<group;
    const int firstLane=costumeRaces && !costumeOnPodium?1:0;
    const int base=costumeOnPodium?0:firstLane+draw.Below(count-group-firstLane+1);
    auto block=Indices(group);
    for (auto& lane:block) lane+=base;
    draw.Shuffle(block);
    std::vector<int> remaining;
    for (int i=0;i<count;++i) if (i<base || i>=base+group) remaining.push_back(i);
    draw.Shuffle(remaining);
    block.insert(block.end(),remaining.begin(),remaining.end());
    if(costumeRaces){
        // Positive local Y points toward decreasing track offset. Leave this
        // edge free for the two-person rig to fall without hitting another team.
        std::iter_swap(block.begin()+costumeRank,std::find(block.begin(),block.end(),0));
    }
    std::vector<int> lanes(count);
    for (int rank=0;rank<count;++rank) lanes[byPace[rank]]=block[rank];
    return lanes;
}

std::vector<double> LaneCenters(const std::vector<int>& lanes,const std::vector<int>& types,bool duringSpill,double& gap) {
    auto order=Indices(types.size());
    std::sort(order.begin(),order.end(),[&](int a,int b){return lanes[a]<lanes[b];});
    double occupied=0.;
    // Both shell halves and the saddle figure sweep +1.681 m toward the
    // outer rail and -1.031 m toward the next team during the rolling fall.
    const double outerExtra=duringSpill?1.09:.4;
    const double innerExtra=duringSpill?.45:0.;
    for(int kind:types)occupied+=2.*RunnerHalfWidth(kind)+(kind==7?outerExtra+innerExtra:0.);
    const double railMargin=duringSpill?.055:.19;
    gap=std::min(.55,(2.*(TurfRailOffset-railMargin)-occupied)/(types.size()-1));
    double edge=-(occupied+gap*(types.size()-1))*.5;
    std::vector<double> centers(types.size());
    for(int slot:order){
        const double width=RunnerHalfWidth(types[slot]);
        centers[slot]=edge+width+(types[slot]==7?outerExtra:0.);
        edge=centers[slot]+width+(types[slot]==7?innerExtra:0.)+gap;
    }
    return centers;
}

struct Duel {
    int leader, challenger;
    double start;
};
struct PackKey {
    double time;
    std::array<double,MaxEntrants> offset{};
};
struct Midrace {
    std::array<Duel,2> duels{};
    std::vector<PackKey> keys;

    double Offset(int slot,double time) const {
        for (size_t i=1;i<keys.size();++i) {
            const auto& next=keys[i];
            if (time>next.time) continue;
            const auto& prev=keys[i-1];
            const double u=Ease((time-prev.time)/(next.time-prev.time));
            return prev.offset[slot]+u*(next.offset[slot]-prev.offset[slot]);
        }
        return keys.back().offset[slot];
    }
};
Midrace StageDuels(const std::vector<int>& lanes,Draw& draw) {
    // The two rivals can see each other across one lane. Swap the actual pace
    // advantage while the reply plays, with enough room to win by a full head.
    const int n=static_cast<int>(lanes.size());
    auto byLane=Indices(n);
    std::sort(byLane.begin(),byLane.end(),[&](int a,int b){return lanes[a]<lanes[b];});
    auto pairs=Indices(n-1);
    draw.Shuffle(pairs);
    Midrace show;
    const double first=draw.Between(56.15,56.65),second=draw.Between(97.25,97.75);
    const auto firstPair=pairs[0];
    int nextPair=firstPair;
    if (n>2) {
        nextPair=pairs[1];
        for (auto pair:pairs) if (std::abs(pair-firstPair)>1) { nextPair=pair;break; }
    }
    const int side=draw.Below(2);
    show.duels={Duel{byLane[firstPair+side],byLane[firstPair+1-side],first},
                Duel{byLane[nextPair+1-side],byLane[nextPair+side],second}};
    auto running=Indices(n);
    draw.Shuffle(running);
    auto mark=[&](double time,int lead,int following) {
        const int lastLeader=running.front();
        draw.Shuffle(running);
        if (lead<0) {
            if (lastLeader==running.front()) std::swap(running.front(),running[1+draw.Below(n-1)]);
        } else {
            std::iter_swap(running.begin(),std::find(running.begin(),running.end(),lead));
            std::iter_swap(running.begin()+1,std::find(running.begin()+1,running.end(),following));
        }
        PackKey k{time,{}};
        double gap=0.;
        for(int rank=1;rank<n;++rank){
            gap+=rank==1?draw.Between(3.0,4.1):draw.Between(.9,1.65);
            k.offset[running[rank]]=-gap;
        }
        for(int slot:running)k.offset[slot]+=gap*.5;
        show.keys.push_back(k);
    };
    mark(34.,-1,-1);
    mark(draw.Between(42.,45.),-1,-1);
    for(size_t i=0;i<show.duels.size();++i) {
        const auto& d=show.duels[i];
        mark(d.start,d.leader,d.challenger);
        mark(d.start+6.45,d.challenger,d.leader);
        mark(d.start+draw.Between(16.,20.),-1,-1);
        mark(d.start+draw.Between(28.,31.),-1,-1);
    }
    return show;
}
void Schedule(RacePlan& plan,const std::vector<double>& arrival,double first,const Midrace& show,Draw& draw) {
    const int n=static_cast<int>(plan.types.size());
    auto order=Indices(n);
    draw.Shuffle(order);
    const auto costume=std::find(plan.types.begin(),plan.types.end(),7);
    const auto barrel=std::find(plan.types.begin(),plan.types.end(),11);
    const int faller=costume!=plan.types.end()?static_cast<int>(costume-plan.types.begin()):
        barrel!=plan.types.end()?static_cast<int>(barrel-plan.types.begin()):order[0];
    const bool runningSplit=plan.types[faller]==7;
    plan.events.push_back({faller,draw.Between(19.75,20.75),runningSplit?4.95:4.85,CueKind::Tumble,runningSplit});
    // Leave the 1200 m passage clear from the last featured pose through
    // the lap bell, then give the camera a full wide shot before the next act.
    constexpr double blocks[]{33.85,75.15,110.1},windows[]{21.75,21.5,21.2};
    // Give the rockets a clear acceleration and run-out between pair
    // exchanges. Do not cancel thrust underneath a visible flame.
    const auto jetSlot=std::find_if(order.begin(),order.end(),[&](int slot){return plan.types[slot]==8;});
    if(jetSlot!=order.end() && n>2){
        const int firstMiddle=(n+2)/3;
        const int available=(2*n+2)/3-firstMiddle;
        const int index=static_cast<int>(jetSlot-order.begin());
        std::iter_swap(jetSlot,order.begin()+firstMiddle+index%((available+1)/2));
    }
    int within[3]{};
    for (int i=0;i<n;++i) {
        const int block=n==2?2*i:3*i/n;
        const int count=n==2?1:((block+1)*n+2)/3-(block*n+2)/3;
        const double spacing=windows[block]/count;
        const double start=blocks[block]+within[block]++*spacing+draw.Between(.06,.19);
        plan.events.push_back({order[i],start,draw.Between(4.05,4.23),CueKind::Signature});
    }
    draw.Shuffle(order);
    for (int i=0;i<n;++i) {
        const double start=std::max(first-8.05+3.95*i/(n-1),arrival[order[i]]-7.6);
        const double duration=std::min(draw.Between(1.85,2.4),first-1.56-start);
        plan.events.push_back({order[i],start,duration,CueKind::Finale});
    }
    // Rotate performers across the four feature windows before repeating one.
    draw.Shuffle(order);
    std::array<int,MaxEntrants> performed{};
    int previous=-1;
    auto feature=[&](double start,double duration,std::initializer_list<int> preferred) {
        int best=1000,actor=-1;
        for(int slot:order){
            if(slot==previous)continue;
            const bool match=std::find(preferred.begin(),preferred.end(),plan.types[slot])!=preferred.end();
            const int penalty=4*performed[slot]+(match?0:1)+(start<15. && slot==faller?2:0);
            if(penalty<best){best=penalty;actor=slot;}
        }
        plan.events.push_back({actor,start+draw.Between(0.,.2),duration,CueKind::Encore});
        ++performed[actor];previous=actor;
    };
    feature(13.9,4.65,{1,4,6,9,10});
    feature(28.16,4.85,{3,5,7,8,11,12,13,14});
    feature(63.85,4.75,{6,3,9,10,14});
    feature(104.95,4.65,{0,2,4,5,8,11,12,13});
    for(const auto& duel:show.duels){
        plan.events.push_back({duel.leader,duel.start,4.25,CueKind::Rival});
        plan.events.push_back({duel.challenger,duel.start+1.7,4.9,CueKind::Response});
    }
    // Two independently sampled finish poses are safe to replay across the
    // shutter. Neither pose changes an athlete's path or the crossing clock.
    auto leaders=Indices(n);
    std::partial_sort(leaders.begin(),leaders.begin()+2,leaders.end(),[&](int a,int b){return arrival[a]<arrival[b];});
    for(int i=0;i<2;++i)plan.events.push_back({leaders[i],arrival[leaders[i]]-1.10,1.73,CueKind::LineBeat});
    std::sort(plan.events.begin(),plan.events.end(),[](const Cue& a,const Cue& b){return a.start<b.start;});
}
double GestureDistance(const Cue& e,double time,int type) {
    const double t=time-e.start;
    if(type==8 && (e.kind==CueKind::Signature || e.kind==CueKind::Encore))return jet::Distance(t,e.duration);
    if(e.kind!=CueKind::Signature && e.kind!=CueKind::Finale && e.kind!=CueKind::Tumble)return 0.;
    if (t<=0.) return 0.;
    if (e.kind==CueKind::Tumble) {
        if(type==7)return 0.; // The separated costume uses a stopped playback clock.
        // The tumbling rig loses up to 13.4 real metres and gradually catches
        // back up. The interpolation keeps both entry and recovery speed continuous.
        return -(type==11?14.1:13.4)*Ease(t/1.85)*(1.-Ease((t-2.2)/9.8));
    }
    if (t>=e.duration) return 0.;
    constexpr double feature[]{1.45,-.62,1.28,1.22,1.75,.92,1.25,-1.38,1.85,.85,1.32,-1.16,1.52,1.84,-1.17};
    static_assert(sizeof(feature)/sizeof(feature[0])==MaxEntrants);
    const double swing=std::sin(Pi*t/e.duration);
    return feature[type]*(e.kind==CueKind::Finale?.55:1.)*swing*swing;
}
double CostumeClock(double t,const Cue& spill) {
    const double age=t-spill.start,d=spill.duration;
    // Keep the incoming stride until the seam starts opening. Integrating the
    // speed profile lets both halves carry momentum into the impact, then stop.
    const auto ramp=[age](double start,double end){
        const double u=std::clamp((age-start)/(end-start),0.,1.);
        return (end-start)*u*u*u*(1.-.5*u)+std::max(0.,age-end);
    };
    const double trip=spill.TimeAtProgress(.15)-spill.start;
    const double impact=spill.TimeAtProgress(.335)-spill.start;
    const double pickup=spill.TimeAtProgress(.80)-spill.start;
    const double lag=ramp(trip,impact)-.38*ramp(pickup,d)-.62*ramp(d,d+1.45);
    // Spread the run back to the pack across the straight. A single smoothstep
    // concentrates half the lost ground into the middle of the chase.
    const double restart=d+1.45, chase=27.4, shoulder=3.8;
    const double caught=(ramp(restart,restart+shoulder)-
                         ramp(restart+chase-shoulder,restart+chase))/(chase-shoulder);
    return t-lag*(1.-std::clamp(caught,0.,1.));
}
double SLine(const Cue* cue,double t) {
    if(!cue || (cue->kind!=CueKind::Signature && cue->kind!=CueKind::Finale))return 0.;
    const double u=cue->Progress(t);
    return .70*std::sin(2.*Pi*u)*std::sin(Pi*u);
}
}

double RunnerHalfWidth(int type) {
    // Maximum side-to-side silhouettes at track scale, including mounted
    // equipment, three-wheeler side wheels and the staggered relay ponies.
    constexpr double widths[]{.44,.43,.45,.52,.59,.43,.43,.65,.59,.36,.78,.51,.51,.70,.83};
    static_assert(sizeof(widths)/sizeof(widths[0])==MaxEntrants);
    return type>=0 && type<MaxEntrants?widths[type]:.5;
}

double Cue::Progress(double clock) const {
    const double u=duration>0?std::clamp((SafeClock(clock)-start)/duration,0.,1.):0.;
    // Inverse of TimeAtProgress. The shell flips quickly, while taking the
    // weight off a planted hand and reacquiring the rail need readable time.
    return runningSplit?2.*u/(.15+std::sqrt(.0225+3.4*u)):u;
}
double Cue::TimeAtProgress(double progress) const {
    const double p=std::clamp(progress,0.,1.);
    return start+duration*(runningSplit?p*(.15+.85*p):p);
}
const Cue* RacePlan::CueAt(int slot,double clock) const {
    for (const auto& cue:events)
        if (cue.slot==slot && clock>=cue.start && clock<cue.start+cue.duration) return &cue;
    return nullptr;
}
Pose RacePlan::Sample(int slot,double clock) const {
    Pair pair{};
    if (!Locate(*this,slot,clock,pair)) return {};
    const auto &a=*pair.first,&b=*pair.next;
    const double station=Interpolate(a.stationMm,b.stationMm,pair.u);
    const double lateral=Interpolate(a.lateralMm,b.lateralMm,pair.u);
    Pose pose=TrackAt(station,lateral);
    pose.finishDistance=RaceDistance();
    // Position and adjudication still interpolate the saved mm samples. Use
    // shared centred tangents at each key for the rendered facing and lean.
    const auto stride=static_cast<std::ptrdiff_t>(types.size());
    const auto previous=pair.first-keys.data()>=stride?pair.first-stride:pair.first;
    const auto following=keys.data()+keys.size()-pair.next>stride?pair.next+stride:pair.next;
    const auto velocity=[&](int SampleKey::*member){
        const double before=(b.*member-previous->*member)/(previous==pair.first?1.:2.);
        const double after=(following->*member-a.*member)/(following==pair.next?1.:2.);
        return (before+(after-before)*pair.u)*.001/SampleStep;
    };
    const double ds=velocity(&SampleKey::stationMm),dl=velocity(&SampleKey::lateralMm);
    const double curvature=BankWeight(station);
    const double tangent=ds*(1.+curvature*lateral/TurnRadius);
    pose.speed=velocity(&SampleKey::travelMm);
    pose.yaw-=std::atan2(dl*Ease(tangent/.8),std::max(.1,tangent));
    // The turnout shape controls balance early. The inside/outside lane's
    // piecewise circular derivative must not snap the body roll at the tangent.
    pose.bank=curvature*.38*std::atan((tangent*tangent+dl*dl)/(9.81*(TurnRadius+lateral)));
    return pose;
}
double RacePlan::TravelMetres(int slot,double clock) const {
    Pair pair{};
    return Locate(*this,slot,clock,pair)?Interpolate(pair.first->travelMm,pair.next->travelMm,pair.u):0.;
}
std::vector<int> RacePlan::Ranking(double clock) const {
    auto order=Indices(types.size());
    if (finish.size()!=types.size()) return {};
    const double t=SafeClock(clock);
    std::array<double,MaxEntrants> distance{};
    for (int slot:order) {
        Pair pair{};
        if (!Locate(*this,slot,t,pair)) return {};
        distance[slot]=Interpolate(pair.first->stationMm,pair.next->stationMm,pair.u);
    }
    std::sort(order.begin(),order.end(),[&](int a,int b){
        if (t>=finish[a] || t>=finish[b]) {
            if (finish[a]!=finish[b]) return finish[a]<finish[b];
        } else if (distance[a]!=distance[b]) return distance[a]>distance[b];
        return a<b;
    });
    return order;
}
int RacePlan::Place(int slot,double clock) const {
    auto order=Ranking(clock);
    auto place=std::find(order.begin(),order.end(),slot);
    return place==order.end()?0:1+static_cast<int>(place-order.begin());
}
double RacePlan::Duration() const { return finish.empty()?0.:*std::max_element(finish.begin(),finish.end()); }
double RacePlan::WinnerTime() const { return finish.empty()?0.:*std::min_element(finish.begin(),finish.end()); }
double RacePlan::PhotoStart() const { return std::max(0.,WinnerTime()-1.5); }
double RacePlan::PhotoEnd() const {
    if (finish.size()<2) return 0.;
    auto firstTwo=finish;
    std::nth_element(firstTwo.begin(),firstTwo.begin()+1,firstTwo.end());
    return firstTwo[1]+.68;
}
RacePlan MakePlan(const std::vector<int>& types,std::uint32_t seed) {
    const int n=static_cast<int>(types.size());
    if (n<2 || n>MaxEntrants) return {};
    std::array<bool,MaxEntrants> seen{};
    for (int type:types) {
        if (type<0 || type>=MaxEntrants || seen[type]) return {};
        seen[type]=true;
    }
    RacePlan plan;
    plan.seed=seed;plan.types=types;plan.finish.resize(n);
    const double distance=plan.RaceDistance();
    const int finishMm=static_cast<int>(distance*1000.);
    Draw draw(seed);
    std::vector<Form> forms;
    std::vector<RawRun> runs;
    for (int h=0;h<n;++h) {
        forms.push_back({draw.Between(16.61,17.02),draw.Between(-.70,.70),draw.Between(-.40,.40),
                         draw.Between(0.,2.*Pi),draw.Between(0.,2.*Pi)});
        runs.push_back(FreeRun(forms.back(),distance));
    }
    auto byPace=Indices(n);
    std::stable_sort(byPace.begin(),byPace.end(),[&](int a,int b){return runs[a].crossing<runs[b].crossing;});
    const auto lanes=StartingLanes(byPace,types,draw);
    double normalGap=0.,spillGap=0.;
    const auto centers=LaneCenters(lanes,types,false,normalGap);
    const auto protectedCenters=LaneCenters(lanes,types,true,spillGap);
    const double first=runs[byPace[0]].crossing;
    std::vector<double> target(n);
    target[byPace[0]]=first;
    target[byPace[1]]=first+draw.Between(.005,.014);
    if (n>2) target[byPace[2]]=first+draw.Between(.055,.165);
    double previous=first+.26;
    for (int rank=3;rank<n;++rank) {
        previous+=draw.Between(.075,.155);
        target[byPace[rank]]=previous;
    }
    const auto tactics=StageDuels(lanes,draw);
    const auto pack=FreeRun({16.82,0.,0.,.4,1.9},distance);
    Schedule(plan,target,first,tactics,draw);
    std::vector<std::vector<const Cue*>> cues(n);
    for (const auto& cue:plan.events) cues[cue.slot].push_back(&cue);
    const auto costume=std::find(types.begin(),types.end(),7);
    const auto spillCue=std::find_if(plan.events.begin(),plan.events.end(),[](const Cue& cue){return cue.kind==CueKind::Tumble;});
    const Cue* spill=costume==types.end()?nullptr:&*spillCue;
    const int frames=static_cast<int>(std::ceil((*std::max_element(target.begin(),target.end())+3.)/SampleStep))+1;
    plan.keys.reserve(static_cast<size_t>(frames)*n);
    std::vector<Pose> last(n);
    std::vector<double> travel(n,0.);
    std::array<double,MaxEntrants> stations{};
    std::array<double,MaxEntrants> motionClock{};
    for (int i=0;i<frames;++i) {
        const double t=i*SampleStep;
        const double u=spill?spill->Progress(t):0.;
        const double clearPocket=Ease(u/.20)*(1.-Ease((u-.83)/.17));
        const double delay=spill?t-CostumeClock(t,*spill):0.;
        const double gap=normalGap+(spillGap-normalGap)*clearPocket;
        const double sway=std::min(.045,gap*.13);
        for (int slot=0;slot<n;++slot) {
            // Sustain the correction over ~30 seconds. Each athlete arrives
            // under its own continuous course curve with its own finishing speed.
            // The field briefly checks its stride around the fallen pair.
            // Each runner retains its own pace, position and finishing curve.
            const double localTime=t-delay*(types[slot]==7?1.:.36);
            motionClock[slot]=localTime;
            const double adjusted=localTime+(runs[slot].crossing-target[slot])*Ease((localTime-first+36.)/30.);
            double station=runs[slot].At(adjusted);
            const double mix=Ease((localTime-23.)/17.)*(1.-Ease((localTime-first+22.)/15.));
            if (mix>0.) {
                const double chase=pack.At(localTime)+tactics.Offset(slot,localTime);
                station+=(chase-station)*mix;
            }
            if (t>target[slot]) {
                const double dt=t-target[slot];
                station=distance+4.5*ForwardSpeed(forms[slot],runs[slot].crossing)*(1.-std::exp(-dt/4.5));
            }
            for (const auto* cue:cues[slot]) station+=GestureDistance(*cue,t,types[slot]);
            stations[slot]=station;
        }
        for (int slot=0;slot<n;++slot){
            const double station=stations[slot];
            double lateral=centers[slot]+(protectedCenters[slot]-centers[slot])*clearPocket+
                sway*std::sin(forms[slot].phase+.31*motionClock[slot])*Ease(t/3.);
            if(types[slot]==2){
                double slide=SLine(plan.CueAt(slot,t),t);
                // Use the vacant edge of the lane for the S-shaped late chase.
                // Keep a full animal-width when the neighbouring lane is abreast.
                if(slide!=0.){
                    const int neighborLane=lanes[slot]+(slide>0.?1:-1);
                    const auto neighbor=std::find(lanes.begin(),lanes.end(),neighborLane);
                    if(neighbor!=lanes.end()){
                        const auto other=static_cast<size_t>(neighbor-lanes.begin());
                        const double clearance=Ease((std::abs(station-stations[other])-3.3)/7.);
                        const double beside=gap-2.*sway-.006;
                        slide=std::copysign(std::min(std::abs(slide),beside+clearance*.70),slide);
                    }
                    const double edge=TurfRailOffset-RunnerHalfWidth(types[slot])-.10;
                    lateral=std::clamp(lateral+slide,-edge,edge);
                }
            }
            const Pose physical=TrackAt(station,lateral);
            if (i) travel[slot]+=std::hypot(physical.x-last[slot].x,physical.y-last[slot].y);
            last[slot]=physical;
            const int mm=static_cast<int>(std::lround(station*1000));
            if (i) {
                const int before=plan.keys[(i-1)*n+slot].stationMm;
                if (before<finishMm && mm>=finishMm) plan.finish[slot]=CrossTime(before,mm,i,finishMm);
            }
            plan.keys.push_back({mm,static_cast<int>(std::lround(lateral*1000)),static_cast<int>(std::lround(travel[slot]*1000))});
        }
    }
    return plan;
}
}
