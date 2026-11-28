#ifndef DOWNWELL_CORE_PLAYER_DAMAGE_NUMBER_H
#define DOWNWELL_CORE_PLAYER_DAMAGE_NUMBER_H
#include "FixedPoint.h"
#include "AlarmBank.h"
namespace downwell {
// Object 221, no parent/sprite/mask. Step has no time-stop guard. W3.20:
// positions and speeds are Q16 (the VM narrows positions to binary32 and
// keeps binary64 speeds; the motion now differs by well under a pixel).
struct PlayerDamageNumber {
    std::uint32_t drawBirth=0; // Shared depth -1000 insertion order, assigned by world owner.
    Fixed16 x{},y{};
    std::int32_t amount=0;    // Whole damage, drawn as "-" plus the number.
    std::int32_t direction=0; // Q16 degrees.
    // xsp starts at the Create sentinel 999; the first Step replaces it
    // with lengthdir_x(2, dir).
    static constexpr Fixed16 unstarted=Fixed16::fromInteger(999);
    Fixed16 xSpeed=unstarted,ySpeed=Fixed16::fromInteger(3);
    int alarm0=60;
    bool valid=true,destroyRequested=false;
    static constexpr std::uint32_t damping=52429; // 0.8 in Q16.
    void create(Fixed16 px,Fixed16 py){*this=PlayerDamageNumber{};x=px;y=py;}
    // scrDmgCalcFxPlayer writes the arguments after Create.
    bool assignDamage(std::int32_t damage,std::int32_t angle){
        if(!valid)return false;
        amount=damage;direction=angle;return true;
    }
    void advanceAlarm(unsigned index){
        if(valid&&!destroyRequested&&index==0&&AlarmBank::advanceValue(alarm0))destroyRequested=true;
    }
    // publish runs after each position write, Y then X. It may not mutate
    // this instance.
    template<class Publish> bool step(Publish publish){
        if(!valid)return false;
        if(destroyRequested)return true;
        if(xSpeed==unstarted)xSpeed=Fixed16::raw(FixedTrig::lengthdir(false,2*65536,direction));
        if(!move(y,-ySpeed.v)||!publish(false,*this)){valid=false;return false;}
        if(!move(x,xSpeed.v)||!publish(true,*this)){valid=false;return false;}
        ySpeed=Fixed16::raw(Fixed16::scale(ySpeed.v,damping));
        xSpeed=Fixed16::raw(Fixed16::scale(xSpeed.v,damping));
        return true;
    }
    // Draw uses the CURRENT font/vertical alignment. Text renders "-" plus
    // the amount at the unrounded position. Four cardinal black offsets
    // precede the red centre; no diagonal outline.
    template<class Draw> bool draw(Draw& out)const{
        if(!valid)return false;
        if(destroyRequested)return true;
        out.align(1);out.color(0);
        for(unsigned i=0;i<4;++i){
            const std::int32_t d=(i&1)?-65536:65536;
            const Fixed16 px=Fixed16::raw(x.v+(i<2?d:0)),py=Fixed16::raw(y.v+(i<2?0:d));
            if(!out.text(px,py,amount))return false;
        }
        out.color(255);
        if(!out.text(x,y,amount))return false;
        out.align(0);return true; // Original leaves draw color red.
    }
private:
    static bool move(Fixed16& p,std::int32_t d){
        if(d>0?p.v>0x7fffffff-d:p.v<-0x7fffffff-1-d)return false;
        p.v+=d;return true;
    }
};
}
#endif
