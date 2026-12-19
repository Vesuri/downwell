#include "core/AquiferJelly.h"
#include "core/AquiferMohawk.h"
#include "core/GameMakerRandom.h"
#include "core/MainRoomLifetime.h"
#include <cstdio>
#include <cstdlib>

using namespace downwell;
namespace {
struct Ops {
    std::int32_t playerX=240*65536,playerY=500*65536;
    int alarms[3]={-1,-1,-1},facing=1,verticalScale=1,lastSound=0,frame=-1;
    long viewTop=0;
    bool rightWall=false,visible=true;

    bool position(bool,RunnerImageValue value,RunnerImageValue& out){out=value;return true;}
    bool alarm(int index,int ticks){alarms[index]=ticks;return true;}
    bool xscale(int value){facing=value;return true;}
    bool yscale(int value){verticalScale=value;return true;}
    bool playerQ16(bool vertical,std::int32_t& out){out=vertical?playerY:playerX;return true;}
    bool enemyPlayerQ16(bool vertical,std::int32_t& out){return playerQ16(vertical,out);}
    bool imageIndex(int index){frame=index;return true;}
    bool sound(int id,int,int,int,const char*){lastSound=id;return true;}
    bool inView(bool& out,int){out=visible;return true;}
    long viewTopQ8()const{return viewTop;}
    bool meetingQ16(std::int32_t x,std::int32_t,int,bool& hit){hit=rightWall&&x>240*65536;return true;}
};

void check(bool ok,const char* message){
    if(!ok){std::fprintf(stderr,"%s\n",message);std::exit(1);}
}
}

int main(){
    GameMakerRandom admittedRandom(27),rejectedRandom(27);
    AquiferMohawk admitted,rejected;
    Ops a,b;
    check(admitted.create(240,400,7,admittedRandom,a)&&admitted.alive,"the eighth gas enemy survives Create");
    check(rejected.create(240,400,8,rejectedRandom,b)&&!rejected.alive,"the ninth gas enemy is destroyed in Create");
    check(admittedRandom.drawCount()==rejectedRandom.drawCount()&&a.alarms[2]==60&&b.alarms[0]==10,
        "the rejected gas enemy completes the rest of Create");
    for(unsigned i=0;i<16;++i)
        check(admittedRandom.stateWord(i)==rejectedRandom.stateWord(i),"gas cap preserves the WELL state");

    admitted.setDirection(315*65536);
    admitted.aimDraw();
    check(admitted.drawSprite==339&&admitted.drawFacing==1,"Mohawk Draw uses the lower right sector");
    admitted.setDirection(359*65536);
    admitted.aimDraw();
    check(admitted.drawSprite==339,"the last one-degree interval retains the previous pose");
    admitted.setDirection(45*65536);
    admitted.rotation=0;
    a.playerY=370*65536;
    a.rightWall=true;
    check(admitted.swim(a)&&admitted.direction16==315*65536&&admitted.xsp16==0,
        "positive X wall collision uses the source's additive reflection below 180 degrees");
    check(admitted.rotationAlarm(admittedRandom,a)&&admitted.direction16==90*65536&&
        a.alarms[2]>=30&&a.alarms[2]<180,"rotation alarm faces up below the player and reschedules");

    AquiferJelly red;
    Ops jelly;
    check(red.create(false,208,800,admittedRandom,jelly)&&red.health==25,"Red Jelly Create");
    jelly.viewTop=816*256;
    red.hit=true;
    check(red.swim(6,false,jelly)&&red.boost&&red.verticalScale==-1&&red.ysp16==AquiferJelly::swimSpeed&&
        red.hitStun&&jelly.alarms[0]==5&&jelly.lastSound==147,"Red Jelly flip, hit and kick on frame 6");
    check(red.swim(1,false,jelly)&&!red.boost,"frame 1 rearms the Red Jelly kick");
    AquiferJelly jello;
    check(jello.create(true,208,800,admittedRandom,jelly)&&jello.health==100&&jello.pixelX==240,
        "Jellofish starts at the room midpoint with 100 HP");
    jelly.playerX=250*65536;jelly.playerY=800*65536;
    check(jello.swim(0,true,jelly)&&jello.x16==Fixed16::fromInteger(242).v&&jello.boost,
        "Jellofish aims and makes its first two-pixel frame-0 kick");
    jello.hit=true;
    check(jello.swim(0,true,jelly)&&jello.moveSpeedMilli==0&&jelly.lastSound==358,
        "Jellofish hit ends the kick and plays its own cue");
    const LifetimeInstance lifetimes[]={{128,840,true},{128,839,true},
        {130,936,true},{130,935,true},{131,1640,true},{131,1641,true},{131,1641,false}};
    unsigned removed=0;
    check(retireMainRoomObjectsChecked(7,11,3,1000L*4096,
        [&](unsigned i){return lifetimes[i];},
        [&](unsigned i){removed|=1u<<i;return true;},MainRoomLifetimePhase::endStep,true)&&
        removed==((1u<<1)|(1u<<3)|(1u<<5)),
        "end-step retirement uses each family's strict limits and active roster");
    std::puts("Aquifer enemy event checks passed");
}
