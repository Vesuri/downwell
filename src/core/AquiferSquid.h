#ifndef DOWNWELL_CORE_AQUIFER_SQUID_H
#define DOWNWELL_CORE_AQUIFER_SQUID_H

#include "Binary32Timeline.h"
#include "EnemyContact.h"
#include "SteeringFixedState.h"

namespace downwell {

struct AquiferSquid : SteeringFixedState {
    unsigned swimRate=4; // imgSp in twentieths
    bool ascending=true, kicked=false;

    template<class Ops> bool create(int x,int y,Ops& ops){
        if(!inheritedCreate(x,y,ops))return false;
        health=15;
        money=10;
        initialized=true;
        return true;
    }
    template<class Ops> bool move(Ops& ops){
        y16+=ysp16;
        return publishPosition(ops);
    }

    template<class Ops> bool kick(unsigned phase,unsigned remainder,Ops& ops){
        // round(image_index), with ties to even.
        const unsigned fifths=5*phase+remainder;
        if(fifths<35*128||fifths>45*128){
            kicked=false;
            return true;
        }
        if(kicked)return true;
        if(ascending)ysp16=-2*65536;
        kicked=true;
        return ops.kick(ascending);
    }

    static Fixed16 inkDirection(int y){
        // sin takes radians. y/10 radians in Q16 degrees, reduced for FixedTrig.
        constexpr int turn=360*65536;
        const auto angle=std::int32_t((std::int64_t(y)*37549362/100)%turn);
        return Fixed16::raw(270*65536+20*FixedTrig::sine(angle));
    }
};

struct AquiferInk {
    static constexpr int sprite=88, mask=598;
    static constexpr unsigned frames=8;
    std::uint32_t serial=0;
    std::int32_t xx=0, yy=0, speed=0, angle=0, scale=0;
    std::int32_t phase=0, rate=0; // binary32 timeline in Q27
    bool animate=true, started=false;
    std::int32_t trigAngle=0, trigX=0, trigY=0; // cache of angle's trig
    bool trigValid=false;

    int x()const{return Fixed16::roundQ16(xx);}
    int y()const{return Fixed16::roundQ16(yy);}
    unsigned drawFrame()const{
        // Sprite 88's 24px canvas scales about (12,12). The bank samples
        // radii 2..12. The field query uses the unsnapped scale.
        const auto radius=unsigned(Fixed16::roundQ16(12*scale));
        return (radius-2)*frames+unsigned(phase>>Binary32Timeline::fraction);
    }
    ContactBounds bounds()const{
        const auto local=contactSpriteBounds(mask);
        const int px=x(),py=y();
        return {Fixed16::roundQ16(px*65536+local.left*scale),
                Fixed16::roundQ16(px*65536+local.right*scale),
                Fixed16::roundQ16(py*65536+local.top*scale),
                Fixed16::roundQ16(py*65536+local.bottom*scale)};
    }
    bool animationEnded(){
        return animate&&Binary32Timeline::advance(phase,rate,frames*Binary32Timeline::one);
    }
    void step(bool bound){
        animate=bound;
        if(!bound)return;
        if(!started){started=true;phase=0;}
        // A3.8: the angle rarely changes; take its trig once per angle.
        if(!trigValid||trigAngle!=angle){
            trigAngle=angle;trigValid=true;
            trigX=FixedTrig::cosine(angle);trigY=-FixedTrig::sine(angle);
        }
        xx+=FixedTrig::lengthdirTrig(speed,trigX);
        yy+=FixedTrig::lengthdirTrig(speed,trigY);
        speed=Fixed16::multiply(Fixed16::raw(speed),Fixed16::raw(62259)).v; // 0.95
    }
};

} // namespace downwell
#endif
