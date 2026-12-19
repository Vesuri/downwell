#ifndef DOWNWELL_CORE_AQUIFER_MOHAWK_H
#define DOWNWELL_CORE_AQUIFER_MOHAWK_H

#include "SteeringFixedState.h"

namespace downwell {

struct AquiferMohawk : SteeringFixedState {
    static constexpr unsigned gasLimit=8;
    int rotation=0,drawSprite=338,drawFacing=1;

    template<class Random,class Ops> bool create(int px,int py,unsigned activeGas,Random& random,Ops& ops){
        if(!inheritedCreate(px,py,ops))return false;
        rotation=rotationDraw(random,117965); // 0.2 to 2
        if(!ops.alarm(2,60))return false;
        random.irandomSmall(359); // wonder
        // The newborn is included in instance_number. The remainder of
        // Create still runs after instance_destroy.
        alive=activeGas<gasLimit;
        health=10;
        random.nextU32(); // vel, unused
        random.irandomSmall(45); // either targetdir range, overwritten by 90
        moveSpeedMilli=1000;maxSpeedMilli=1700;
        setDirection(90*65536);
        money=10;initialized=scriptActive=true;
        return ops.alarm(0,10); // No Alarm 0 event is serialized.
    }

    template<class Random,class Ops> bool rotationAlarm(Random& random,Ops& ops){
        rotation+=rotationDraw(random,52429); // 0.2 to 1
        if(rotation>2*65536)rotation=2*65536;
        if(rotation< -2*65536)rotation=-2*65536;
        const int interval=30+int(random.randomIntegerSmall(150));
        std::int32_t playerY;
        if(!ops.alarm(2,interval)||!ops.playerQ16(true,playerY))return false;
        if(pixelY*65536>playerY)setDirection(90*65536);
        return true;
    }

    template<class Ops> bool swim(Ops& ops){
        moveSpeedMilli-=10;
        if(moveSpeedMilli<=200)moveSpeedMilli=1700;
        std::int32_t playerY;
        if(!ops.playerQ16(true,playerY))return false;
        if(hit){
            hit=false;
            std::int32_t playerX;
            if(!ops.playerQ16(false,playerX))return false;
            setDirection(hitDirection16+45*65536*CheckCollisionFixed::sign(pixelX*65536-playerX));
            if(!ops.sound(154,50,0,1,"waterEnemy")||!ops.imageIndex(0)||!ops.alarm(1,5))return false;
            moveSpeedMilli=1000;hitStun=true;
        }
        if(pixelY*65536>playerY)setDirection(direction16+rotation);
        else if(!chase(ops))return false;
        xsp16=FixedTrig::lengthdir(false,speed16(),direction16);
        ysp16=FixedTrig::lengthdir(true,speed16(),direction16);
        CheckCollisionFixed collision;
        if(!collision.run(x16,y16,xsp16,ysp16,[&](auto x,auto y,bool& blocked){
            return ops.meetingQ16(x,y,57,blocked);
        }))return false;
        if(collision.xcollision){
            xsp16=0;
            if(collision.xcollision==1&&direction16<=180*65536)
                setDirection(180*65536+3*direction16);
            else setDirection(180*65536-direction16);
        }
        if(collision.ycollision){
            ysp16=0;setDirection(-direction16);
        }
        if(CheckCollisionFixed::magnitude(xsp16)>13107&&!ops.xscale(CheckCollisionFixed::sign(xsp16)))return false;
        bool visible;
        if(!ops.inView(visible,32))return false;
        if(visible){x16+=xsp16;y16+=ysp16;}
        return publishPosition(ops);
    }

    void bump(const AquiferMohawk& other){
        setDirection(direction16+2*65536*CheckCollisionFixed::sign(direction16-other.direction16));
    }
    template<class Random,class Ops> bool emitDeath(Random& random,Ops& ops){return deathBurst(random,ops);}
    void aimDraw(){
        constexpr int angle=1474560; // 22.5 degrees
        constexpr int sprites[]={338,341,342,341,338,339,340,339,338};
        constexpr int facings[]={1,1,1,-1,-1,-1,-1,1,1};
        if(direction16>=359*65536)return; // Keep the last Draw's pose.
        const unsigned sector=unsigned(direction16+angle)/(angle*2);
        drawSprite=sprites[sector];drawFacing=facings[sector];
    }

private:
    template<class Random> static int rotationDraw(Random& random,int span){
        const int amount=13107+Fixed16::random(random.nextU32(),Fixed16::raw(span)).v;
        return random.chooseIndexSmall(2)?-amount:amount;
    }
    template<class Ops> bool chase(Ops& ops){
        std::int32_t x,y;
        if(!ops.enemyPlayerQ16(true,y)||!ops.enemyPlayerQ16(false,x))return false;
        int diff=direction16-FixedTrig::pointDirection(x-x16,y-y16);
        if(diff>180*65536)diff-=full;
        else if(diff< -180*65536)diff+=full;
        if(CheckCollisionFixed::magnitude(diff)<10*65536){
            if(moveSpeedMilli<1700)moveSpeedMilli+=50;
        }else if(moveSpeedMilli>1000)moveSpeedMilli-=250;
        if(moveSpeedMilli>1700)moveSpeedMilli-=200;
        setDirection(direction16-2*65536*CheckCollisionFixed::sign(diff));
        return true;
    }
};

}
#endif
