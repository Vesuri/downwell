#ifndef DOWNWELL_CORE_AQUIFER_SCENERY_H
#define DOWNWELL_CORE_AQUIFER_SCENERY_H

#include "AlarmBank.h"
#include "AquiferWater.h"
#include "AquiferSquid.h"
#include "DeferredInstanceQueue.h"

namespace downwell {

inline std::int32_t aquiferRandom(GameMakerRandom& random, int first, int span) {
    return first + Fixed16::random(random.nextU32(), Fixed16::raw(span)).v;
}

struct AquiferBubble {
    std::int32_t xx=0, yy=0, vx=0, vy=0, rise=0; // Q16 room coordinates
    unsigned phase=0, imageSpeed=0, age=0; // Q16 animation, four frames
    std::uint32_t serial=0;
    int x=0, y=0;
    bool small=false, live=true, active=true, animate=true;

    int objectId()const{return small?380:381;}

    int sprite(bool hard)const{return small?722:hard?724:723;}
    unsigned frame()const{return (phase>>16)&3u;}
    bool obtainable()const{return small&&age>=10;}
    ContactBounds bounds(bool hard)const{return contactPixelBounds(x,y,1,1,sprite(hard));}
    void publish(){x=Fixed16::roundQ16(xx);y=Fixed16::roundQ16(yy);}

    void drawMotion(GameMakerRandom& random,bool collectible){
        small=collectible;
        vx=aquiferRandom(random,-32768,65536);
        static constexpr int microY[]={0,-1,-1,-1,-2,-2}, smallY[]={-1,-1,-1,-2,-2,-3};
        vy=(small?smallY:microY)[random.chooseIndexSmall(6)]*65536;
        rise=small?aquiferRandom(random,13107,26214):aquiferRandom(random,6554,32768);
    }
    void drawAnimation(GameMakerRandom& random){
        imageSpeed=small?aquiferRandom(random,1966,1311):aquiferRandom(random,655,2621);
        phase=unsigned(aquiferRandom(random,0,7*65536));
    }
    // Builder births carry Create's Q16 state in the existing motion slots.
    DeferredCreateInstance builderCommand()const{
        DeferredCreateInstance cmd{381,x,y};
        cmd.motionState=xx; cmd.auxiliaryState=yy;
        cmd.integerVelocityX=vx; cmd.integerVelocityY=vy; cmd.integerMoveSpeed=rise;
        cmd.integerImageIndex=phase; cmd.integerDirection=imageSpeed;
        return cmd;
    }
    static AquiferBubble fromBuilder(const DeferredCreateInstance& cmd){
        AquiferBubble b;
        b.xx=cmd.motionState; b.yy=cmd.auxiliaryState; b.x=cmd.x; b.y=cmd.y;
        b.vx=cmd.integerVelocityX; b.vy=cmd.integerVelocityY; b.rise=cmd.integerMoveSpeed;
        b.phase=cmd.integerImageIndex; b.imageSpeed=cmd.integerDirection;
        return b;
    }
    void advanceAnimation(){
        if(animate)phase=(phase+imageSpeed)&(4*65536-1);
    }

    template<class Wall>
    bool step(bool hard,bool timeBound,const AquiferWater& water,int viewY,Wall wall){
        animate=timeBound;
        if(timeBound){
            vy=small&&hard?-rise/3:-rise;
            bool blocked=false;
            if(!wall(sprite(hard),xx+vx,yy,blocked))return false;
            if(blocked)vx=small?-vx/5:-vx/2;
            if(small){
                if(!wall(sprite(hard),xx,yy+vy,blocked))return false;
                if(blocked)vy=0;
            }
            if(!water.overlaps(bounds(hard)))live=false;
            if(small&&vx>-3277&&vx<3277)vx=vx>0?3277:vx<0?-3277:0;
        }
        // Small bubbles hold in stopped time. Microbubbles still integrate
        // their remembered velocity, and expire above the view in either state.
        if(!small||timeBound){
            if(!small&&vx>-655&&vx<655)vx=0;
            xx+=vx; yy+=vy;
            vx=small?vx*97/100:vx*39/40;
            vy=vy*9/10;
            publish();
            const int minimum=small?3277:655;
            if(vx>-minimum&&vx<minimum)vx=0;
            if(vy>-3277&&vy<3277)vy=0;
        }
        if(!small&&y<viewY)live=false;
        return true;
    }

    bool reaches(const ContactBounds& player,Fixed16 oxygen)const{
        const auto radius=(oxygen.v<50*65536?50*65536:
                          oxygen.v>100*65536?100*65536:oxygen.v)*4/25;
        const auto gap=[](std::int32_t c,int lo,int hi){
            return c<lo*65536?lo*65536-c:c>(hi-1)*65536?c-(hi-1)*65536:0;
        };
        const auto dx=gap(xx,player.left,player.right),dy=gap(yy,player.top,player.bottom);
        if(dx>radius||dy>radius)return false;
        return std::int64_t(dx)*dx+std::int64_t(dy)*dy<=std::int64_t(radius)*radius;
    }
};

struct AquiferCoral {
    short x=0,y=0;
    unsigned char frame=0;
};

struct AquiferClam {
    short x=0,y=0;
    int health=30;
    std::uint32_t serial=0;
    unsigned char type=0, halves=0;
    signed char stunAlarm=-1;
    bool live=true, active=true, hit=false, stunned=false, flash=false, animate=false;

    int normalSprite()const{return 539+2*type;}
    int sprite()const{return normalSprite()+int(flash);}
    unsigned frame()const{return flash?0:halves/2;}
    unsigned frames()const{return flash?1:type?2:4;}
    int facing()const{return x>240?-1:1;}
    ContactBounds bounds()const{return contactPixelBounds(x,y,facing(),1,normalSprite());}
    void advanceAnimation(){if(animate)halves=(halves+1)%(2*frames());}
};

struct AquiferScenery {
    AquiferCoral corals[256];
    AquiferClam clams[64];
    AquiferBubble bubbles[160];
    // Several descending Squids can each emit 27 concurrent puffs. Keep
    // room for overlapping trails and death bursts on the hard route.
    AquiferInk ink[256];
    unsigned inkCount=0;
    unsigned coralCount=0, clamCount=0, bubbleCount=0, microCount=0;
    std::uint32_t serial=0;

    void reset(){coralCount=clamCount=bubbleCount=microCount=inkCount=0;serial=0;}
    void advanceInkAnimation(){
        unsigned kept=0;
        for(unsigned i=0;i<inkCount;++i)
            if(!ink[i].animationEnded())ink[kept++]=ink[i];
        inkCount=kept;
    }
    bool addBubble(AquiferBubble bubble){
        if(!bubble.live)return true;
        if(bubbleCount==sizeof bubbles/sizeof *bubbles)return false;
        bubble.serial=++serial;
        bubbles[bubbleCount++]=bubble;
        if(bubble.active&&!bubble.small)++microCount;
        return true;
    }
    void activateBubble(AquiferBubble& b){
        b.active=true;
        if(!b.small)++microCount;
    }
    void retireBubble(AquiferBubble& b){
        if(!b.live)return;
        b.live=false;
        if(b.active&&!b.small)--microCount;
    }
    void compactBubbles(){
        unsigned kept=0;
        for(unsigned i=0;i<bubbleCount;++i)
            if(bubbles[i].live)bubbles[kept++]=bubbles[i];
        bubbleCount=kept;
    }
};

}
#endif
