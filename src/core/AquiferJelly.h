#ifndef DOWNWELL_CORE_AQUIFER_JELLY_H
#define DOWNWELL_CORE_AQUIFER_JELLY_H

#include "SteeringFixedState.h"

namespace downwell {

struct AquiferJelly : SteeringFixedState {
    static constexpr int swimSpeed=45875; // 0.7
    Fixed16 damping{};
    unsigned startingFrame=0,animationRate=0;
    int verticalScale=1;
    bool boost=false;

    template<class Random,class Ops> bool create(bool jello,int px,int py,Random& random,Ops& ops){
        if(!inheritedCreate(px,py,ops))return false;
        if(jello){
            if(!publish(false,240,ops))return false;
            x16=240*65536;
            if(!aim(ops))return false;
        }
        damping=Fixed16::raw(63898+Fixed16::random(random.nextU32(),Fixed16::raw(983)).v);
        startingFrame=random.irandomSmall(jello?5:6);
        health=jello?100:25;
        xsp16=random.chooseIndexSmall(2)?-swimSpeed:swimSpeed;
        ysp16=-swimSpeed;
        moveSpeedMilli=700;
        money=6;
        animationRate=jello?5243:6554+Fixed16::random(random.nextU32(),Fixed16::raw(6554)).v;
        initialized=true;
        return ops.xscale(CheckCollisionFixed::sign(xsp16));
    }

    template<class Ops> bool swim(unsigned frame,bool jello,Ops& ops){
        if(jello){
            if(!chase(frame,ops))return false;
        }else if(!pulse(frame,ops))return false;
        if(!publishPosition(ops))return false;
        if(jello)slow();
        if(hit){
            hit=false;
            if(!ops.sound(jello?358:147,50,0,1,"waterEnemy"))return false;
            if(jello)moveSpeedMilli=0;
            else slow();
            hitStun=true;
            if(!ops.alarm(0,5))return false;
        }
        if(!jello){
            if(frame==1)boost=false;
            if(frame==6&&!boost){
                xsp16=-CheckCollisionFixed::sign(xsp16)*swimSpeed;
                ysp16=-verticalScale*swimSpeed;
                const int facing=CheckCollisionFixed::sign(xsp16);
                if(facing&&!ops.xscale(facing))return false;
                boost=true;
            }
        }
        return true;
    }

private:
    template<class Ops> bool aim(Ops& ops){
        std::int32_t x,y;
        if(!ops.enemyPlayerQ16(true,y)||!ops.enemyPlayerQ16(false,x))return false;
        setDirection(FixedTrig::pointDirection(x-x16,y-y16));
        return true;
    }
    void slow(){
        xsp16=Fixed16::multiply(Fixed16::raw(xsp16),damping).v;
        ysp16=Fixed16::multiply(Fixed16::raw(ysp16),damping).v;
    }
    void integrate(){x16+=xsp16;y16+=ysp16;}
    template<class Ops> bool pulse(unsigned& frame,Ops& ops){
        if(pixelX<160||pixelX>320){
            xsp16=pixelX<160?swimSpeed:-swimSpeed;
            if(!ops.imageIndex(0))return false;
            frame=0;
        }
        if(verticalScale==1&&pixelY*256L<ops.viewTopQ8()-8*256L){
            if(!ops.yscale(-1))return false;
            verticalScale=-1;ysp16=swimSpeed;
        }
        slow();
        integrate();
        return true;
    }
    template<class Ops> bool chase(unsigned frame,Ops& ops){
        if(frame){
            boost=false;
        }else if(!boost){
            if(!aim(ops))return false;
            moveSpeedMilli=2000;
            boost=true;
        }
        xsp16=FixedTrig::lengthdir(false,speed16(),direction16);
        ysp16=FixedTrig::lengthdir(true,speed16(),direction16);
        if(CheckCollisionFixed::magnitude(xsp16)>13107&&!ops.xscale(CheckCollisionFixed::sign(xsp16)))return false;
        moveSpeedMilli=(moveSpeedMilli*965+500)/1000;
        if(moveSpeedMilli<50)moveSpeedMilli=0;
        integrate();
        return true;
    }
};

}
#endif
