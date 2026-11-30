#include "EventRace.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <numeric>
#include <random>
#include <set>
#include <stdexcept>

using namespace derby::event;
namespace {
void Require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
double FirstAcross(const RacePlan& plan,double station){
    double low=0.,high=plan.WinnerTime();
    for(int i=0;i<25;++i){
        const double mid=(low+high)*.5;
        if(plan.Sample(plan.Ranking(mid).front(),mid).distance>=station)high=mid;else low=mid;
    }
    return high;
}
int Run(const std::filesystem::path& folder,const std::vector<std::filesystem::path>& legacyRecordings) {
    std::filesystem::create_directories(folder);
    Require(MakePlan({0},0).types.empty() && MakePlan({0,0},1).types.empty() &&
            MakePlan({0,MaxEntrants},2).types.empty(),"invalid or duplicate type admitted");
    // The new race director renders between the saved 20 Hz keys. Quantized
    // stepping on bend entry used to tilt an entire horse in a single frame.
    const auto motion=MakePlan({0,2,3,7,8,11},1903);
    double bankStep=0.;
    for(int s=0;s<static_cast<int>(motion.types.size());++s){
        double prev=motion.Sample(s,0.).bank;
        for(int f=1;f<static_cast<int>(motion.finish[s]*144);++f){
            const double now=motion.Sample(s,f/144.).bank;
            bankStep=std::max(bankStep,std::abs(now-prev));prev=now;
        }
    }
    Require(bankStep<.0045,"single-frame corner banking jump at 144 Hz");
    std::cout<<"PASS continuous corner lean at 144 Hz, max change "<<bankStep*180./3.141592653589793<<" degrees/frame.\n";
    std::mt19937 rosters(2468);
    double fastest=200.,slowest=0.,minGap=1.,maxGap=0.,maxPhotoNose=0.,maxThird=0.,minSpeed=100.,maxSpeed=0.;
    int races=0,finishers=0,exchanges=0,barrelSpills=0,sweeps=0,costumeStops=0;
    int minClearChanges=1000,maxClearChanges=0,duelPasses=0;
    int quickestType=-1;double quickestTime=0.;
    std::set<int> winners;
    double largestPack=0.,largestSpeedStep=0.;
    double minTripSpeed=100., maxTripSpeed=0., minSlide=100., maxSlide=0.;
    std::vector<double> middleSpreads;
    for(int count=2;count<=MaxEntrants;++count) for(int seed=0;seed<64;++seed) {
        std::vector<int> types(MaxEntrants);
        std::iota(types.begin(),types.end(),0);
        std::shuffle(types.begin(),types.end(),rosters);types.resize(count);
        const auto p=MakePlan(types,seed);
        Require(p.types==types && p.finish.size()==types.size(),"lost bib-to-type mapping");
        auto result=p.Ranking(p.Duration()+2.);
        if(count==MaxEntrants){
            for(size_t f=0;f<p.keys.size()/count;f+=4){
                int lead=0,last=2500000;
                for(int i=0;i<count;++i){
                    int station=p.keys[f*count+i].stationMm;lead=std::max(lead,station);last=std::min(last,station);
                }
                if(lead>=950000 && lead<=2000000){
                    const double spread=(lead-last)*.001;
                    middleSpreads.push_back(spread);largestPack=std::max(largestPack,spread);
                }
            }
        }
        Require(std::set<int>(result.begin(),result.end()).size()==types.size(),"wrong finishing order size");
        const int first=result[0],second=result[1];
        winners.insert(types[first]);
        const double gap=p.finish[second]-p.finish[first];
        minGap=std::min(minGap,gap);maxGap=std::max(maxGap,gap);
        Require(gap>=.004 && gap<=.015,"top two did not finish in photo range");
        if(count>2) {
            const double third=p.finish[result[2]]-p.finish[first];maxThird=std::max(maxThird,third);
            Require(third>.048 && third<.175,"third contender too far or in front");
            Require(p.Sample(result[2],p.WinnerTime()-1.).distance>p.RaceDistance()-35.,"contender separated in home straight");
        }
        Require(p.PhotoStart()<p.WinnerTime() && p.PhotoEnd()>p.finish[second],"photo window misses runners");
        const double nose=p.RaceDistance()-p.Sample(second,p.WinnerTime()).distance;
        Require(nose>0. && nose<.34,"second's physical nose does not match recorded outcome");
        maxPhotoNose=std::max(maxPhotoNose,nose);
        fastest=std::min(fastest,p.WinnerTime());slowest=std::max(slowest,p.Duration());
        Require(p.RaceDistance()==2400. && p.WinnerTime()>=135. && p.Duration()<=150.,"two-lap race duration");
        int tumbles=0,signatures=0,finales=0,encores=0,lineBeats=0;
        const double bell=FirstAcross(p,derby::CourseLength);
        for(const auto& cue:p.events){
            Require(p.CueAt(cue.slot,cue.start+.01)==&cue,"overlapping cue on one runner");
            const double d=p.Sample(cue.slot,cue.start).distance;
            if(cue.kind==CueKind::Tumble){++tumbles;Require(d>=175 && d<=420,"tumble outside first curve");
                if(std::find(types.begin(),types.end(),7)!=types.end()){
                    Require(types[cue.slot]==7 && cue.runningSplit,"costume omitted from running split");
                    const auto approach=p.Sample(cue.slot,cue.start-1.0);
                    const auto trip=p.Sample(cue.slot,cue.TimeAtProgress(.145));
                    const auto at=p.Sample(cue.slot,cue.TimeAtProgress(.38));
                    Require(trip.speed>=13. && trip.speed>=approach.speed*.9,"costume slowed before tripping");
                    Require(at.distance-trip.distance>2. && at.distance-trip.distance<8.,"impact lost running momentum");
                    Require(cue.TimeAtProgress(.38)-cue.TimeAtProgress(.145)<.80,"impact reads as a slow kneel");
                    minTripSpeed=std::min(minTripSpeed,trip.speed);maxTripSpeed=std::max(maxTripSpeed,trip.speed);
                    minSlide=std::min(minSlide,at.distance-trip.distance);maxSlide=std::max(maxSlide,at.distance-trip.distance);
                    const auto later=p.Sample(cue.slot,cue.TimeAtProgress(.78));
                    for(double t=cue.TimeAtProgress(.38);t<cue.TimeAtProgress(.78);t+=1./60.){
                        const auto handDown=p.Sample(cue.slot,t);
                        Require(handDown.speed==0 && at.x==handDown.x && at.y==handDown.y,"hand or knee sliding through stationary interval");
                    }
                    Require(later.speed==0 && at.x==later.x && at.y==later.y,"rejoin moved before recovery");
                    for(int s=0;s<count;++s)if(s!=cue.slot)Require(p.Sample(s,0).lateral>at.lateral,"cast fell toward traffic");
                    ++costumeStops;
                }
                else if(std::find(types.begin(),types.end(),11)!=types.end()){
                    Require(types[cue.slot]==11,"barrel alternate omitted from tumble");++barrelSpills;
                }}
            if(cue.kind==CueKind::Signature){
                ++signatures;
                Require(cue.duration>=4.,"signature performance too brief");
                if(types[cue.slot]==2){
                    const double a=p.Sample(cue.slot,cue.start+.26*cue.duration).lateral;
                    const double b=p.Sample(cue.slot,cue.start+.74*cue.duration).lateral;
                    Require(a-b>.050,"S-shaped chase lost lateral displacement");++sweeps;
                }
            }
            if(cue.kind==CueKind::Finale){++finales;Require(d>=p.RaceDistance()-175. && cue.start+cue.duration<p.PhotoStart(),"final gesture outside home straight/inside photo");}
            const double cameraStart=cue.start-.7,cameraEnd=cue.start+cue.duration+.52;
            Require(cameraEnd<bell-1.5 || cameraStart>bell+1.65,"lap-bell panorama obscured by an act");
            if(cue.kind==CueKind::Encore){++encores;Require(cue.duration>=4.6 && cue.start+cue.duration<p.WinnerTime()-15.,"extra act unreadable or late");
                if(encores==1)Require(p.Sample(p.Ranking(cue.start).front(),cue.start).distance>202.,"first feature conflicts with opening field shot");}
            if(cue.kind==CueKind::Rival){
                const auto* reply=&cue+1;
                Require(reply!=p.events.data()+p.events.size() && reply->kind==CueKind::Response && reply->slot!=cue.slot && reply->start<cue.start+cue.duration,"duel has no on-screen reply");
                const auto a=p.Ranking(cue.start),b=p.Ranking(reply->start+reply->duration-.20);
                Require(a[0]==cue.slot && a[1]==reply->slot && b[0]==reply->slot && b[1]==cue.slot,"duel does not reverse the actual leading pair");
                const auto from=p.Sample(cue.slot,cue.start),beside=p.Sample(reply->slot,cue.start);
                if(from.distance-beside.distance<=2.5 || from.distance-beside.distance>=5. || std::abs(from.lateral-beside.lateral)>=3.1)
                    std::cerr<<"Duel framing: field "<<count<<", seed "<<p.seed<<", slots "<<cue.slot<<"/"<<reply->slot
                             <<", kinds "<<types[cue.slot]+1<<"/"<<types[reply->slot]+1<<", clock "<<cue.start
                             <<", longitudinal "<<from.distance-beside.distance<<", lateral "<<std::abs(from.lateral-beside.lateral)<<"\n";
                Require(from.distance-beside.distance>2.5 && from.distance-beside.distance<5. && std::abs(from.lateral-beside.lateral)<3.1,"duel rivals out of reach of one camera");
                ++duelPasses;
            }
            if(cue.kind==CueKind::LineBeat){++lineBeats;Require((cue.slot==first || cue.slot==second) && cue.start<p.finish[cue.slot] && cue.start+cue.duration>p.finish[cue.slot],"line gesture misses shutter");}
        }
        Require(tumbles==1 && signatures==count && finales==count && encores==4 && lineBeats==2,"missing individual performances");
        const Cue& spill=*std::find_if(p.events.begin(),p.events.end(),[](const Cue& cue){return cue.kind==CueKind::Tumble;});
        int lastLead=p.Ranking(8.)[0];bool swapped=false;
        for(double t=8.5;t<p.WinnerTime();t+=.5) {int lead=p.Ranking(t)[0];swapped|=lead!=lastLead;lastLead=lead;}
        exchanges+=static_cast<int>(swapped);
        int lastClear=-1,changes=0;
        for(double t=35.;t<127.;t+=.5){
            const auto lead=p.Ranking(t);
            if(p.Sample(lead[0],t).distance-p.Sample(lead[1],t).distance<1.3)continue;
            if(lastClear>=0 && lastClear!=lead[0])++changes;
            lastClear=lead[0];
        }
        minClearChanges=std::min(minClearChanges,changes);maxClearChanges=std::max(maxClearChanges,changes);
        Require(changes>=4,"fewer than four sustained visible lead changes in midrace");
        for(size_t frame=0;frame<p.keys.size()/count;++frame)for(int slot=0;slot<count;++slot){
            const auto& key=p.keys[frame*count+slot];
            if(frame>1 && key.stationMm>=950000 && key.stationMm<=2000000){
                const auto& before=p.keys[(frame-1)*count+slot];
                const auto& older=p.keys[(frame-2)*count+slot];
                largestSpeedStep=std::max(largestSpeedStep,std::abs(key.travelMm-2*before.travelMm+older.travelMm)*.001/SampleStep);
            }
            const double width=RunnerHalfWidth(types[slot]);
            const double pos=key.lateralMm*.001;
            const double fall=spill.Progress(frame*SampleStep);
            const bool apart=fall>=.22 && fall<=.83;
            const double outward=types[slot]==7?(apart?1.69:1.05):width;
            const double inward=types[slot]==7 && apart?1.04:width;
            Require(pos-outward>-TurfRailOffset && pos+inward<TurfRailOffset,"runner or tipped costume crosses rail");
            for(int other=slot+1;other<count;++other){
                const auto& near=p.keys[frame*count+other];
                if(std::abs(near.stationMm-key.stationMm)>3300)continue;
                const double otherWidth=types[other]==7 && apart?1.04:RunnerHalfWidth(types[other]);
                Require(std::abs(near.lateralMm-key.lateralMm)*.001>inward+otherWidth,"runner bodies overlap abreast");
            }
        }
        for(int h=0;h<count;++h) {
            Require(std::abs(p.Sample(h,p.finish[h]).distance-p.RaceDistance())<.000025,"interpolated line is off");
            const double lane=p.Sample(h,0.).lateral;
            const double realDistance=p.TravelMetres(h,p.finish[h]);
            const double laneTolerance=types[spill.slot]==7?1.25:.44;
            Require(std::abs(realDistance-(2400.+4.*3.14159265358979*lane))<laneTolerance,"two-lap lane length mismatch");
            double previous=-1.,walked=-1.;
            for(double t=0.;t<=p.finish[h]+1.;t+=.31) {
                const auto s=p.Sample(h,t);
                const double metres=p.TravelMetres(h,t);
                Require(std::isfinite(s.speed) && s.speed>=0 && s.speed<32 &&
                        s.distance>=previous && metres>=walked,"station/physical distance reversed");
                if(t>4.){
                    minSpeed=std::min(minSpeed,s.speed);
                    if(s.speed>maxSpeed){maxSpeed=s.speed;quickestType=p.types[h];quickestTime=t;}
                }
                previous=s.distance;walked=metres;
            }
        }
        ++races;finishers+=count;
    }
    Require(winners.size()==MaxEntrants && barrelSpills>0 && sweeps>0,"special fields missed");
    const auto path=folder/"photo-roundtrip.oddrun";
    const std::vector<int> types{11,7,2,4,5,0,12,13,14,1,3,6,8,9,10};
    std::vector<std::string> names{"눈꽃","앞뒤짝","꽃길","지휘자","반짝","파도","태엽","삼륜","쌍마","장미","쌍둥이","장대","황금","포니","코끼리"};
    const auto p=MakePlan(types,27),again=MakePlan(types,27);
    Require(p.finish==again.finish && p.keys.size()==again.keys.size(),"seed mismatch");
    Require(std::equal(p.keys.begin(),p.keys.end(),again.keys.begin(),[](auto a,auto b){
        return a.stationMm==b.stationMm && a.travelMm==b.travelMm && a.lateralMm==b.lateralMm;}),"seed changed nodes");
    std::string error;std::vector<std::string> restoredNames;double clock=0;RacePlan restored;
    Require(SaveRecording(path,p,names,4.125,error),error.c_str());
    Require(SaveRecording(path,p,names,p.PhotoStart(),error),error.c_str());
    Require(LoadRecording(path,restored,restoredNames,clock,error),error.c_str());
    Require(names==restoredNames && p.types==restored.types && p.finish==restored.finish && clock==p.PhotoStart(),"restore drift");
    for(size_t i=0;i<p.events.size();++i){
        const auto& cue=p.events[i];
        const double impact=cue.TimeAtProgress(.335);
        Require(std::abs(restored.events[i].Progress(impact)-.335)<1e-10,"restored choreography clock drift");
    }
    for(double t=0.;t<p.Duration();t+=1./144.)
        Require(p.Ranking(t)==restored.Ranking(t) && p.TravelMetres(0,t)==restored.TravelMetres(0,t),"replay mismatch");
    std::fstream corrupt(path,std::ios::binary|std::ios::in|std::ios::out);
    corrupt.seekp(24);corrupt.put('Z');corrupt.close();
    Require(!LoadRecording(path,restored,restoredNames,clock,error),"bad CRC accepted");
    auto backup=path;backup+=".bak";
    Require(LoadRecording(backup,restored,restoredNames,clock,error) && clock==4.125,"prior checkpoint lost");
    for(const auto& previousRecording:legacyRecordings){
        Require(LoadRecording(previousRecording,restored,restoredNames,clock,error),"older packaged race could not be read");
        Require(restored.rulesVersion>=2 && restored.rulesVersion<CompetitionRulesVersion && restored.types.size()==restoredNames.size(),"previous roster/version changed");
        const auto order=restored.Ranking(restored.Duration());
        const double distance=restored.rulesVersion>=6?2400.:1200.;
        Require(order.size()==restored.types.size() && restored.RaceDistance()==distance && std::abs(restored.Sample(order[0],restored.WinnerTime()).distance-distance)<.000025,"legacy finish moved");
        for(const auto& cue:restored.events)Require(!cue.runningSplit,"new split timing applied to an old recording");
        std::cout<<"PASS legacy packaged "<<restored.types.size()<<"-team save: names, saved clock, rules v"<<restored.rulesVersion<<", interpolated finish and ranking.\n";
    }
    std::cout<<"PASS "<<races<<" fields, "<<finishers<<" finishers; winners cover all "<<MaxEntrants<<" types.\n"
             <<"PASS all saved samples keep side-by-side runners inside turf rails; "<<costumeStops<<" split-shell stops leave space for the measured 1.69m / 1.04m fall envelope.\n"
             <<"Running split speed at trip "<<minTripSpeed<<" .. "<<maxTripSpeed<<" m/s; travel from trip to planted stance "<<minSlide<<" .. "<<maxSlide<<" m.\n"
             <<"First/last finishing times across runs "<<fastest<<" .. "<<slowest<<" s. Top-two gap "<<minGap*1000
             <<" .. "<<maxGap*1000<<" ms. Furthest second nose at first crossing "<<maxPhotoNose*100<<" cm. Third at most "<<maxThird<<" s.\n"
             <<exchanges<<" races changed leader after 8 seconds. Sampled speeds past 4s (includes tumble) "<<minSpeed<<" .. "<<maxSpeed<<" m/s; fastest type "<<quickestType+1<<" at "<<quickestTime<<" s.\n"
             <<"Middle of each two-lap race: "<<minClearChanges<<" .. "<<maxClearChanges<<" changes of leader measured with a >=1.3 m margin; "<<duelPasses<<" staged side-by-side duels reversed the actual leading pair.\n"
             <<"PASS "<<barrelSpills<<" alternate barrel spills, "<<sweeps<<" on-track S-chases; individual signatures/finales, lane lengths, full motion+name+clock round-trip, 144 Hz replay and damaged-recording backup.\n";
    auto full=std::vector<int>(MaxEntrants);
    std::iota(full.begin(),full.end(),0);
    const auto field=MakePlan(full,6u);
    for(const auto& show:{field,MakePlan({7,14},20261218u)}){
        std::cout<<"Recorded "<<show.types.size()<<"-team release rehearsal; first lap crossed at "<<FirstAcross(show,derby::CourseLength)<<" s. Cues:\n";
        for(const auto& cue:show.events)if(cue.kind!=CueKind::Signature && cue.kind!=CueKind::Finale){
            const char* labels[]{"Signature","Tumble","Finale","Encore","LineBeat","Rival","Response"};
            std::cout<<"  "<<labels[static_cast<int>(cue.kind)]<<" type "<<show.types[cue.slot]+1<<" at "<<cue.start<<" .. "<<cue.start+cue.duration<<" s\n";
        }
    }
    std::sort(middleSpreads.begin(),middleSpreads.end());
    const double percentile95=middleSpreads[middleSpreads.size()*95/100];
    Require(percentile95<36. && largestPack<44.,"middle pack spread exceeds broadcast frame budget");
    std::cout<<"Middle spread over 64 full fields: median "<<middleSpreads[middleSpreads.size()/2]
             <<" m; 95th percentile "<<percentile95<<" m; max "<<largestPack<<" m. Maximum 50ms speed change "
             <<largestSpeedStep<<" m/s from 950 to 2000 m. Release 15-team rehearsal spread:\n";
    for(int target:{950,1100,1200,1450,1650,1850,2000}){
        for(size_t f=1;f<field.keys.size()/MaxEntrants;++f){
            int lead=0,last=2500000;
            for(int i=0;i<MaxEntrants;++i){
                const int d=field.keys[f*MaxEntrants+i].stationMm;
                lead=std::max(lead,d);last=std::min(last,d);
            }
            if(lead>=target*1000){
                const double span=(lead-last)*.001;
                Require(span>=8. && span<=36.,"release seed mid-race field no longer fits the broadcast");
                std::cout<<"  "<<target<<" m: "<<span<<" m\n";break;
            }
        }
    }
    return 0;
}
}
int main(int argc,char** argv){try{
    if(argc<2)return 2;
    std::vector<std::filesystem::path> legacy;
    for(int i=2;i<argc;++i)if(*argv[i])legacy.emplace_back(argv[i]);
    return Run(argv[1],legacy);
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
