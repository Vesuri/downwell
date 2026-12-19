#ifndef DOWNWELL_CORE_AQUIFER_TURTLE_H
#define DOWNWELL_CORE_AQUIFER_TURTLE_H

#include "SteeringFixedState.h"

namespace downwell {

struct AquiferTurtle : SteeringFixedState {
    std::int32_t swimSpeed=0;
    unsigned startingFrame=0;

    template<class Random,class Ops> bool create(int px,int py,Random& random,Ops& ops){
        if(!inheritedCreate(px,py,ops))return false;
        money=4;health=50;
        startingFrame=random.irandomSmall(5);
        swimSpeed=32768+Fixed16::random(random.nextU32(),Fixed16::raw(32768)).v;
        xsp16=random.chooseIndexSmall(2)?-swimSpeed:swimSpeed;
        initialized=true;
        return true;
    }

    template<class Ops> bool swim(unsigned frame,Ops& ops){
        CheckCollisionFixed collision;
        if(!collision.run(x16,y16,xsp16,ysp16,[&](auto x,auto y,bool& blocked){
            return ops.meetingQ16(x,y,57,blocked);
        }))return false;
        if(collision.xcollision)xsp16=-collision.xcollision*swimSpeed;
        if(collision.ycollision)ysp16=0;
        xsp16=xsp16*19/20;
        ysp16=ysp16*9/10;
        x16+=xsp16;y16+=ysp16;
        const int sign=CheckCollisionFixed::sign(xsp16);
        const auto speed=CheckCollisionFixed::magnitude(xsp16);
        if(speed<1966)xsp16=sign*swimSpeed; // abs(xsp) < 0.03
        if(!publishPosition(ops))return false;
        if(CheckCollisionFixed::magnitude(xsp16)>13107&&!ops.xscale(sign))return false;
        if(hit){
            hit=false;
            ysp16=65536;
            if(!ops.alarm(0,5))return false;
        }
        if(frame==3)xsp16=sign*swimSpeed;
        return true;
    }
};

}
#endif
