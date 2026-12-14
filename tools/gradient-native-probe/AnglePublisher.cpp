#include "AngleChannel.h"
#include <cassert>
#include <chrono>
#include <iostream>
#include <string>
#include <sstream>

using namespace AngleChannel;
static int selfTest(){
    Target t{GetCurrentProcessId(),123,456,789,33};
    Frame f{};
    assert(!AngleChannel::read(t,0,f));
    {
        Publisher writer(t),collision(t);
        assert(writer.page && !collision.page);
        auto& p=*writer.page;
        assert(!AngleChannel::read(t,0,f));
        assert(!publish(p,0,0) && !publish(p,maxSequence+1,0));
        assert(!publish(p,1,-18001) && !publish(p,1,18001));
        assert(publish(p,1,-18000) && !publish(p,1,1));
        assert(AngleChannel::read(t,0,f) && f.sequence==1 && f.angle==-18000);
        assert(!AngleChannel::read(t,1,f));
        for(auto bad:{Target{t.pid+1,123,456,789,33},Target{t.pid,124,456,789,33},
                      Target{t.pid,123,457,789,33},Target{t.pid,123,456,790,33},Target{t.pid,123,456,789,34}})
            assert(!AngleChannel::read(bad,0,f));
        assert(publish(p,2,75) && publish(p,3,18000));
        assert(AngleChannel::read(t,1,f) && f.sequence==3 && f.angle==18000);
        p.generation=7;
        assert(!AngleChannel::read(t,1,f));
        p.generation=8;p.tick=GetTickCount64()-lifetime-1;
        assert(!AngleChannel::read(t,1,f));
        p.tick=GetTickCount64()+15000;
        assert(!AngleChannel::read(t,1,f));
        p.tick=GetTickCount64();p.angle=-20000;
        assert(!AngleChannel::read(t,1,f));
        const auto start=std::chrono::steady_clock::now();
        for(int i=5;i<=10004;++i){
            assert(publish(p,i,i-5000));
            assert(AngleChannel::read(t,i-1,f) && f.angle==i-5000 && f.sequence==i);
        }
        std::cout<<"10000 local samples, mean us: "<<std::chrono::duration<double,std::micro>(
            std::chrono::steady_clock::now()-start).count()/10000<<std::endl;
    }
    assert(!AngleChannel::read(t,0,f));
    return 0;
}
int main(int argc,char** argv){
    if(argc==2 && std::string(argv[1])=="--self-test")return selfTest();
    if(argc!=6)return 2;
    Target target{};
    std::istringstream args(std::string(argv[1])+" "+argv[2]+" "+argv[3]+" "+argv[4]+" "+argv[5]);
    if(!(args>>target.pid>>target.session>>target.fixture>>target.document>>target.layer) || !args.eof())return 2;
    Publisher writer(target);
    if(!writer.page)return 3;
    std::cout<<"ready"<<std::endl;
    std::string line;
    while(std::getline(std::cin,line)){
        std::istringstream in(line);
        int seq,angle;
        if(!(in>>seq>>angle) || !in.eof() || !publish(*writer.page,seq,angle))return 4;
        std::cout<<seq<<" "<<angle<<std::endl;
    }
    return 0;
}
