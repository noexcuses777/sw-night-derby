#include "EventRoom.h"
#include <fstream>
#include <iostream>

// Drives the production room and HTTP listener over loopback.
// Operator commands in this executable read from stdin, never HTTP.
int main(int argc,char** argv) {
    using namespace derby::event;
    Room room;
    std::array<std::string,TypeCount> names,bios,moves;
    for(int i=0;i<TypeCount;++i){names[i]="경주마 "+std::to_string(i+1);bios[i]="행사 등록 시험";}
    if(argc>3){
        std::ifstream catalog(std::filesystem::path(argv[3]),std::ios::binary);
        std::string line;
        for(int i=0;i<TypeCount;++i){
            if(!std::getline(catalog,line))return 2;
            const auto a=line.find('\t'), b=line.find('\t',a==line.npos?0:a+1);
            if(a==line.npos||b==line.npos)return 2;
            names[i]=line.substr(0,a);bios[i]=line.substr(a+1,b-a-1);moves[i]=line.substr(b+1);
        }
    }
    room.catalog(names,bios,moves);
    room.open(2);
    Listener server(room);
    std::string result;
    const std::filesystem::path save=argc>1?std::filesystem::path(argv[1]):std::filesystem::path();
    const std::filesystem::path portraits=argc>2?std::filesystem::path(argv[2]):std::filesystem::path();
    if(!server.start(true,result,portraits)){std::cerr<<result<<"\n";return 1;}
    std::cout<<server.url()<<std::endl;
    for(std::string command;std::getline(std::cin,command);){
        if(command=="exit")break;
        if(command=="freeze")result=room.freeze();
        else if(command=="reopen"){room.reopen();result.clear();}
        else if(command=="fifteen")result=room.capacity(TypeCount);
        else if(command=="over-capacity")result=room.capacity(TypeCount+1);
        else if(command=="two")result=room.capacity(2);
        else if(command=="operator-claim")result=room.claimLocal(TypeCount-1,"운영자 등록");
        else if(command=="operator-release")result=room.releaseLocal(TypeCount-1);
        else if(command=="save")result=SaveRegistration(room,save);
        else if(command=="restore"){
            bool backup=false;
            server.stop();result=LoadRegistration(room,save,backup);
            if(result.empty()&&server.start(true,result,portraits)){
                std::cout<<(backup?"BACKUP ":"PRIMARY ")<<server.url()<<std::endl;
                continue;
            }
        }
        else result="알 수 없는 명령";
        std::cout<<(result.empty()?"OK":result)<<std::endl;
    }
}
