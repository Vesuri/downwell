#ifndef DOWNWELL_CORE_SKELETON_THROWER_H
#define DOWNWELL_CORE_SKELETON_THROWER_H
#include <cstdint>
namespace downwell {
// enmSkeleton 120 (C1.4) on the compact enemy record: the Step body inside
// !global.pTimeStop, its presentation tail and its four alarms, in integers.
// It never moves (xsp, ysp 0 and grounded), so only its image, facing and
// timers change. image_index is a Q8 phase: the runner's epsilon comparisons
// (image_index < 3, > 4, > 6) decide exactly on Q8 values. imgSp is in
// twentieths of a frame (0, 0.2 or 0.3). Create sets active = 1, so the idle
// branch (sprite 208 at 0.2) only ever shows before the first Step.
struct SkeletonThrower {
    static constexpr int idleSprite=208, throwSprite=207, hitSprite=205;
    static constexpr unsigned throwRate=6; // imgSp 0.3
    int sprite=idleSprite;
    unsigned rate=0;   // imgSp: image_speed takes it at the next Step's start
    int facing=1;      // image_xscale
    bool hitStun=false;
    bool shot=false;   // eShotDelay
    int alarm[4]={-1,-1,-1,-1};
    struct Effects { bool hitSound=false, throwBone=false, resetImage=false; };
    static unsigned frames(int sprite){
        return sprite==idleSprite?6u:sprite==throwSprite?8u:sprite==hitSprite?1u:0u;
    }
    // hit: the bullet hit queued for this Step. playerLeft: x > global.plx.
    // The caller throws (bulletEnmBone's Create, sound 134, then the arc's
    // choose draws) when throwBone is set, before anything else draws RNG;
    // the throw reads facing as this Step left it.
    Effects step(bool hit,bool playerLeft,unsigned& phase){
        Effects out;
        if(hit){
            hitStun=true;alarm[1]+=5; // an idle alarm (-1) becomes 4
            phase=0;out.hitSound=out.resetImage=true;rate=0;alarm[3]=30;
        }
        if(sprite==idleSprite){phase=0;out.resetImage=true;rate=throwRate;}
        sprite=throwSprite;
        if(phase<3u*256u)facing=playerLeft?-1:1;
        if(phase>4u*256u&&!shot){out.throwBone=true;shot=true;}
        if(phase>6u*256u&&rate){rate=0;alarm[2]=30;}
        return out;
    }
    // The Step's tail, stopped or not: a stunned skeleton shows its hit
    // sprite at frame 0.
    void finish(unsigned& phase){
        if(hitStun){phase=0;sprite=hitSprite;}
    }
    // Alarm 0 clears edamaged (unobserved); 1 ends the stun; 2 rewinds the
    // throw and rearms alarm 3; 3 restarts the animation.
    void alarmEvent(unsigned index,unsigned& phase){
        switch(index){
            case 1:hitStun=false;break;
            case 2:phase=0;shot=false;alarm[3]=15;break;
            case 3:rate=throwRate;break;
            default:break;
        }
    }
};

// bulletEnmBone 269 (C1.4): positions and speeds in tenths of a pixel, so the
// throw's 1, 0.8, 1.2 and -3, -3.1, -3.2 and its gravity 0.1 are exact.
// x = round(xx) rounds halves to even, as the runner's fistp. The image
// phase is Q16 frames over sprSkeletonBone's four; image_speed starts at the
// object's default 1 and takes the sampled imgSp from the first Step.
struct BoneShot {
    std::int32_t xx=0,yy=0;   // tenths, room offsets (as the enemy records)
    std::int32_t xsp=0,ysp=0; // tenths per update
    int x=0,y=0;              // published pixels, room offsets
    std::int32_t phase=0;     // Q16 frames, [0, 4)
    std::int32_t speed=65536; // image_speed, Q16
    std::int32_t sampled=0;   // imgSp, Q16, signed
    int objHp=1;
    bool active=true;
    static int roundTenths(std::int32_t tenths){
        std::int32_t whole=tenths>=0?tenths/10:-((-tenths+9)/10);
        const std::int32_t rest=tenths-whole*10;
        if(rest>5||(rest==5&&(whole&1)))++whole;
        return int(whole);
    }
    // Create at (x, y): xsp and ysp's random_range draws are spent (the
    // skeleton overwrites them), imgSp = random_range(0.05, 0.5). Then the
    // throw's speeds; imgSp *= -sign(xarc).
    template<class Random> void create(int px,int py,Random& random){
        *this=BoneShot{};
        x=px;y=py;xx=px*10;yy=py*10;
        random.nextU32();random.nextU32();
        // 0.05 + random(0.45), in Q16 (3277 + random(29491)).
        sampled=3277+std::int32_t((std::uint64_t(random.nextU32())*29491u+0x80000000u)>>32);
    }
    void launch(int xTenths,int yTenths){
        xsp=xTenths;ysp=yTenths;
        if(xTenths>0)sampled=-sampled;
    }
    void advanceImage(){
        phase+=speed;
        while(phase>=4*65536)phase-=4*65536;
        while(phase<0)phase+=4*65536;
    }
    unsigned frame()const{return unsigned(phase>>16)&3u;}
    // The Step under !pTimeStop: image_speed = imgSp, gravity, then the
    // published position. Returns true when objHp has run out (the caller
    // destroys it and creates the impact).
    bool step(){
        speed=sampled;
        ysp+=1;xx+=xsp;yy+=ysp;
        x=roundTenths(xx);y=roundTenths(yy);
        if(objHp<=0&&active){speed=0;xsp=ysp=0;active=false;return true;}
        return false;
    }
};
}
#endif
