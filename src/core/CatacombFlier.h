#ifndef DOWNWELL_CORE_CATACOMB_FLIER_H
#define DOWNWELL_CORE_CATACOMB_FLIER_H

#include "SteeringFixedState.h"

namespace downwell {

constexpr bool catacombFlier(int object){return object>=121&&object<=124;}

// Compact Step and Alarm events of enmObake, gasChaser, gasWander and
// enmWanderSkull. Positions and angles use the steering world's Q16 units.
struct CatacombFlier : SteeringFixedState {
    struct Puff {
        std::int32_t x=0,y=0,age=0;
        std::int32_t dx=0,dy=0,rate=0;
    };
    static constexpr unsigned puffCount=9;
    static constexpr int puffEnd=8*65536,expired=9*65536;
    Puff puffs[puffCount];
    int object=0,ascent=0,ascentOffset=0,initialFrame=0,rate=4;
    std::int32_t ascentLock=0,rotation=0;
    bool angry=false;

    bool gas()const{return object==122||object==123;}
    bool wandering()const{return object==123||object==124;}
    int sprite()const{
        switch(object){
        case 121:return hitStun?194:ascent?203:192;
        case 122:return 236;
        case 123:return 233;
        default:return hitStun?231:angry?232:230;
        }
    }

    template<class Random,class Ops> bool create(int id,int px,int py,Random& random,Ops& ops){
        if(!catacombFlier(id)||!inheritedCreate(px,py,ops))return false;
        object=id;
        if(object==121){
            initialFrame=random.irandomSmall(3);
            ascentOffset=36+int(random.irandomSmall(60));
            ascent=int(random.chooseIndexSmall(2));
        }
        random.nextU32(); // vel = random_range(1, 1.5); no reader in these events.
        if(wandering()){
            chooseRotation(random);
            moveSpeedMilli=500+range(random,0,500);
            maxSpeedMilli=moveSpeedMilli;
            setDirection(range(random,0,359*65536));
            random.irandomSmall(359); // wonder
            if(!ops.alarm(0,30)||!ops.alarm(2,60))return false;
            cone=45;
        }else{
            moveSpeedMilli=object==121?100:1000;
            maxSpeedMilli=object==121?1000:1250;
            cone=10;
            if(!aimAtPlayer(ops))return false;
        }
        if(gas())for(unsigned i=0;i<puffCount;++i)
            puffs[i]={x16,y16,int(i)*32768,19661,-13107,13107};
        health=object==121?70:object==124?50:10;
        money=object==123?8:object==122?10:20;
        scriptActive=initialized=true;
        return true;
    }

    template<class Random> void enemyContact(Random& random){
        setDirection(direction16+range(random,-20*65536,20*65536));
    }

    template<class Random,class Ops> bool alarm(unsigned slot,bool stopped,Random& random,Ops& ops){
        if(slot==1){hitStun=false;return true;}
        if(slot==2&&wandering()&&!angry){
            chooseRotation(random);
            if(!ops.alarm(2,30+int(random.randomIntegerSmall(150))))return false;
            std::int32_t x,y;
            if(!ops.playerQ16(false,x)||!ops.playerQ16(true,y))return false;
            const auto dx=(x-pixelX*65536)>>12,dy=(y-pixelY*65536)>>12;
            if(magnitude(dx)<96*16&&magnitude(dy)<96*16&&dx*dx+dy*dy<96*96*256){
                setDirection(FixedTrig::pointDirection(x-pixelX*65536,y-pixelY*65536));
                rotation=0;
            }
        }
        if(slot==0&&object==124){
            if(!stopped&&!ops.movingFxQ16(Fixed16::raw(x16),Fixed16::raw(y16),angry?704:705,
                {0x3dcccccdu},Fixed16::raw(range(random,70*65536,110*65536)),Fixed16::raw(32768)))return false;
            return ops.alarm(0,angry?8:30);
        }
        // gasWander's Alarm 0 is empty. Skull's Alarm 3 clears a voice
        // handle which this Steam build never writes to a live voice.
        return true;
    }

    template<class Random,class Ops> bool step(bool stopped,Random& random,Ops& ops){
        if(!stopped){
            if(gas())stepPuffs(random);
            if(scriptActive){
                if(hit&&!takeHit(random,ops))return false;
                if(object==121){if(!stepObake(ops))return false;}
                else if(!stepFlight(ops))return false;
            }
            if(!publishPosition(ops))return false;
        }
        if(health<=0){
            alive=false;
            if(scriptActive){
                scriptActive=false;
                if(!ops.enemyDeath()||!deathBurst(random,ops)||
                   !ops.flashQ16(Fixed16::fromInteger(pixelX),Fixed16::fromInteger(pixelY))||!ops.currency(money))return false;
                if(!gas()&&!ops.corpse(object==121?195:229))return false;
                if(!ops.sound(object==121?127:object==124?143:130,50,0,1,"enemymove"))return false;
                if(object==124&&(!ops.debris()||!ops.debris()))return false;
                if(!gas())return ops.destroy();
                if(!ops.mask(582))return false; // noMask; puffs finish independently.
            }
            for(const auto& puff:puffs)if(puff.age!=expired)return true;
            return ops.destroy();
        }
        return ops.sprite(sprite())&&(object!=121||ops.mask(sprite()));
    }

private:
    static int magnitude(int value){return CheckCollisionFixed::magnitude(value);}
    static int sign(int value){return CheckCollisionFixed::sign(value);}
    template<class Random> static int range(Random& random,int low,int high){
        return low+Fixed16::random(random.nextU32(),Fixed16::raw(high-low)).v;
    }
    template<class Random> void chooseRotation(Random& random){
        rotation=range(random,13107,2*65536);
        if(random.chooseIndexSmall(2))rotation=-rotation;
    }
    template<class Random> void stepPuffs(Random& random){
        for(auto& p:puffs){
            if(p.age<puffEnd){p.age+=p.rate;p.x+=p.dx;p.y+=p.dy;}
            else if(scriptActive){
                const int speed=range(random,19661,39322);
                const int divisor=range(random,2*65536,5*65536);
                p.dx=int((std::uint32_t(speed)<<16)/unsigned(divisor));
                if(!random.chooseIndexSmall(2))p.dx=-p.dx;
                p.dy=magnitude(p.dx)-speed;
                const int jitter=range(random,-2*65536,2*65536);
                p.x=pixelX*65536+jitter;p.y=pixelY*65536+jitter;
                p.age=0;p.rate=range(random,19661,26214);
            }else p.age=expired;
        }
    }

    template<class Random,class Ops> bool takeHit(Random& random,Ops& ops){
        hit=false;
        if(object==121){
            moveSpeedMilli=-800;ascent=0;
        }else if(object==122){
            setDirection(hitDirection16);moveSpeedMilli=5000;
        }else if(object==123){
            std::int32_t px;if(!ops.playerQ16(false,px))return false;
            setDirection((270+20*sign(pixelX*65536-px))*65536);
            moveSpeedMilli=2000;maxSpeedMilli=1000;rate=8;
        }else{
            setDirection(range(random,250*65536,290*65536));
            moveSpeedMilli=2000;maxSpeedMilli=1800;rate=8;
            if(!angry){
                if(!ops.imageIndex(0)||!ops.alarm(3,30)||!ops.sound(145,50,0,1,"enemymove"))return false;
                angry=true;
                if(!ops.movingFxQ16(Fixed16::fromInteger(pixelX),Fixed16::fromInteger(pixelY),119,
                    {0x3f333333u},{},{}))return false;
                for(unsigned i=0;i<4;++i){
                    const auto speed=Fixed16::raw(range(random,65536,2*65536));
                    const auto angle=Fixed16::raw(range(random,45*65536,135*65536));
                    RunnerImageValue image;
                    if(!image.assignQ16(range(random,6554,11796))||
                       !ops.movingFxQ16(Fixed16::raw(x16),Fixed16::raw(y16),704,image,angle,speed))return false;
                }
                hitStun=true;return ops.alarm(1,5);
            }
        }
        hitStun=true;
        return ops.imageIndex(0)&&ops.sound(object==121?128:object==124?144:131,50,0,1,"enemymove")&&
            ops.alarm(1,object==121?8:5);
    }

    template<class Ops> bool chase(Ops& ops){
        std::int32_t x,y;
        if(!ops.enemyPlayerQ16(false,x)||!ops.enemyPlayerQ16(true,y))return false;
        int difference=direction16-FixedTrig::pointDirection(x-x16,y-y16);
        if(difference>180*65536)difference-=full;
        if(difference< -180*65536)difference+=full;
        if(magnitude(difference)<cone*65536){
            if(moveSpeedMilli<maxSpeedMilli)moveSpeedMilli+=50;
        }else if(moveSpeedMilli>1000)moveSpeedMilli-=object==121?1:250;
        if(moveSpeedMilli>maxSpeedMilli)moveSpeedMilli-=200;
        setDirection(direction16-sign(difference)*(object==121?6:2)*65536);
        return true;
    }
    void velocity(){
        const int length=(moveSpeedMilli*65536+sign(moveSpeedMilli)*500)/1000;
        xsp16=FixedTrig::lengthdir(false,length,direction16);
        ysp16=FixedTrig::lengthdir(true,length,direction16);
    }
    template<class Ops> bool stepObake(Ops& ops){
        std::int32_t px;
        if(!ops.playerQ16(false,px))return false;
        if(ascent==1){
            ysp16=-147456; // -2.25
            if(!ops.playerQ16(true,ascentLock))return false;
            ascentLock+=ascentOffset*65536;
            if(y16<ascentLock)ascent=2;
        }else if(ascent==2){
            ysp16+=11469; // 0.175
            if(y16>ascentLock){
                ascent=0;
                if(!ops.directedSmoke(pixelX+8,pixelY,0)||!ops.directedSmoke(pixelX-8,pixelY,180)||
                   !ops.sound(129,50,0,1,"enemymove"))return false;
            }
        }
        if(!ascent){if(!chase(ops))return false;velocity();}
        if((x16>320*65536&&xsp16>0)||(x16<160*65536&&xsp16<0))xsp16=0;
        if(!ops.xscale(px>pixelX*65536?1:-1))return false;
        x16+=xsp16;y16+=ysp16;
        return true;
    }
    template<class Ops> bool stepFlight(Ops& ops){
        if(wandering()&&!angry){
            if(moveSpeedMilli<maxSpeedMilli)moveSpeedMilli+=50;
            if(object==123&&moveSpeedMilli>maxSpeedMilli)moveSpeedMilli-=250;
            setDirection(direction16+rotation);
        }else if(!chase(ops))return false;
        velocity();
        CheckCollisionFixed wall;
        if(!wall.run(x16,y16,xsp16,ysp16,[&](auto x,auto y,bool& hit){return ops.meetingQ16(x,y,57,hit);}))return false;
        if(wall.xcollision){xsp16=0;setDirection(180*65536-direction16);}
        if(wall.ycollision){ysp16=0;setDirection(-direction16);}
        if(xsp16&&!ops.xscale(sign(xsp16)))return false;
        x16+=xsp16;y16+=ysp16;
        return true;
    }
};

}
#endif
