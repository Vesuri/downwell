#include "core/CatacombFlier.h"
#include "core/GameMakerRandom.h"
#include <array>
#include <cstdio>
#include <cstdlib>

namespace {
using namespace downwell;
void check(bool ok,int line){
    if(!ok){std::fprintf(stderr,"Catacomb flier check failed at line %d\n",line);std::abort();}
}
#define REQUIRE(expr) check((expr),__LINE__)

struct World {
    std::array<int,4> alarms{{-1,-1,-1,-1}};
    int px=240,py=340,frame=1,pen=0,soundId=0,body=0,maskId=-1,reward=0;
    int effects=0,flashes=0,deaths=0,smokes=0,wood=0;
    bool destroyed=false;
    bool playerQ16(bool vertical,std::int32_t& value){value=(vertical?py:px)*65536;return true;}
    bool enemyPlayerQ16(bool vertical,std::int32_t& value){return playerQ16(vertical,value);}
    bool position(bool,RunnerImageValue value,RunnerImageValue& accepted){accepted=value;return true;}
    bool alarm(unsigned i,int ticks){alarms[i]=ticks;return true;}
    bool sprite(int sprite){pen=sprite;return true;}
    bool xscale(int){return true;}
    bool imageIndex(int index){frame=index;return true;}
    bool sound(int id,int,int,int,const char*){soundId=id;return true;}
    bool meetingQ16(std::int32_t,std::int32_t,int,bool& hit){hit=false;return true;}
    bool movingFxQ16(Fixed16,Fixed16,int,RunnerImageValue,Fixed16,Fixed16){++effects;return true;}
    bool flashQ16(Fixed16,Fixed16){++flashes;return true;}
    bool enemyDeath(){++deaths;return true;}
    bool currency(int amount){reward=amount;return true;}
    bool corpse(int sprite){body=sprite;return true;}
    bool debris(){++wood;return true;}
    bool directedSmoke(int,int,int){++smokes;return true;}
    bool mask(int value){maskId=value;return true;}
    bool destroy(){destroyed=true;return true;}
};
}

int main(){
    constexpr unsigned draws[]={6,1,7,7};
    constexpr int health[]={70,10,10,50},reward[]={20,10,8,20};
    for(int id=121;id<=124;++id){
        World world;GameMakerRandom random(5);CatacombFlier flier;
        REQUIRE(flier.create(id,224,368,random,world));
        REQUIRE(flier.health==health[id-121]&&flier.money==reward[id-121]&&random.drawCount()==draws[id-121]);
        if(id==121){
            flier.ascent=1;flier.ascentOffset=36;
            REQUIRE(flier.step(false,random,world)&&flier.ascent==2&&flier.ysp16==-147456);
            for(unsigned i=0;i<80&&flier.ascent;++i)REQUIRE(flier.step(false,random,world));
            REQUIRE(!flier.ascent&&world.pen==192&&world.maskId==192&&world.smokes==2&&world.soundId==129);
        }
        if(flier.gas()){
            flier.puffs[0].age=flier.puffEnd;
            const auto before=random.drawCount();
            REQUIRE(flier.step(true,random,world)&&random.drawCount()==before);
            REQUIRE(flier.step(false,random,world)&&random.drawCount()==before+5&&flier.puffs[0].age==0);
        }
        if(id==124){
            REQUIRE(flier.alarm(0,true,random,world)&&world.alarms[0]==30&&world.effects==0);
            flier.hit=true;
            const auto before=random.drawCount();
            REQUIRE(flier.step(false,random,world)&&flier.angry&&world.pen==231&&world.frame==0);
            REQUIRE(random.drawCount()==before+13&&world.alarms[1]==5&&world.alarms[3]==30&&world.effects==5);
            REQUIRE(flier.alarm(1,false,random,world)&&flier.step(false,random,world)&&world.pen==232);
        }
        flier.health=0;
        REQUIRE(flier.step(false,random,world)&&world.deaths==1&&world.reward==reward[id-121]);
        if(flier.gas()){
            REQUIRE(!world.destroyed&&!flier.scriptActive&&world.maskId==582);
            for(unsigned i=0;i<50&&!world.destroyed;++i)REQUIRE(flier.step(false,random,world));
            REQUIRE(!world.body);
        }else REQUIRE(world.body==(id==121?195:229)&&world.wood==(id==124?2:0));
        REQUIRE(world.destroyed&&world.deaths==1);
    }
    std::puts("Catacomb fliers: Create draws, Obake ascent, gas trails and retirement, skull anger, and deaths passed");
}
