#include "core/AquiferJelly.h"
#include "core/AquiferMohawk.h"
#include "core/AquiferSquid.h"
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
    unsigned kicks=0;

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
    bool kick(bool){++kicks;return true;}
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

    AquiferSquid squid;
    Ops swim;
    check(squid.create(243,803,swim)&&squid.pixelX==240&&squid.pixelY==800&&
          squid.health==15&&squid.money==10,"Squid Create snaps and sets health and reward");
    check(squid.kick(895,4,swim)&&swim.kicks==0,"Squid waits for round(image_index) == 4");
    check(squid.kick(896,0,swim)&&squid.ysp16==-2*65536&&squid.kick(1152,0,swim)&&
        swim.kicks==1,"Squid kicks once across both half-even boundaries");
    check(squid.kick(1152,1,swim)&&!squid.kicked,"Squid rearms beyond 4.5");
    squid.ascending=false;
    squid.ysp16=3*65536;
    check(squid.kick(1024,0,swim)&&swim.kicks==2&&squid.ysp16==3*65536,
        "Descending kick preserves downward velocity from the turn alarm");
    const ContactActor player{0,0,1,1,31}, contact{0,4*256,1,-1,enemyContactMask(132,325)};
    check(contact.mask==324&&classifyEnemyContact(player,contact,132,0)==EnemyContact::stomp&&
        classifyEnemyContact(player,contact,132,4*256)==EnemyContact::damage,
        "Squid retains its flipped body mask in both stomp branches while stunned");

    AquiferInk ink;
    ink.xx=240*65536;ink.yy=800*65536;
    ink.speed=2*65536;ink.angle=270*65536;ink.scale=32768;ink.rate=Binary32Timeline::one/6;
    const auto bounds=ink.bounds();
    check(bounds.left==238&&bounds.right==242&&bounds.top==798&&bounds.bottom==802&&ink.drawFrame()==32,
        "Ink has a scaled mask and resolves its half-size art");
    ink.step(false);
    check(!ink.started&&!ink.animationEnded()&&ink.phase==0&&ink.y()==800,"Stopped ink holds its timeline and motion");
    ink.step(true);
    check(ink.started&&ink.y()==802&&ink.speed<2*65536,"Ink drifts and decays when bound");
    unsigned age=0;
    do {ink.step(true);++age;} while(age<55&&!ink.animationEnded());
    check(age>=48&&age<=49,"Ink retires on its Animation End");

    const LifetimeInstance lifetimes[]={{128,840,true},{128,839,true},
        {130,936,true},{130,935,true},{131,1640,true},{131,1641,true},{131,1641,false},
        {132,840,true},{132,839,true},{132,4000,true},{132,4001,true}};
    unsigned removed=0;
    check(retireMainRoomObjectsChecked(sizeof lifetimes/sizeof *lifetimes,11,3,1000L*4096,
        [&](unsigned i){return lifetimes[i];},
        [&](unsigned i){removed|=1u<<i;return true;},MainRoomLifetimePhase::endStep,true)&&
        removed==((1u<<1)|(1u<<3)|(1u<<5)|(1u<<8)|(1u<<10)),
        "end-step retirement uses each family's strict limits and active roster");
    std::puts("Aquifer enemy event checks passed");
}
