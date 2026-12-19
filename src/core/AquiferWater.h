#ifndef DOWNWELL_CORE_AQUIFER_WATER_H
#define DOWNWELL_CORE_AQUIFER_WATER_H

#include "GameMakerRandom.h"
#include "FixedPoint.h"
#include "EnemyContact.h"
#include "PlayerBoxContact.h"

namespace downwell {

class AquiferWater {
    struct Splash {
        std::int32_t x, y, vx, vy; // Q16 room coordinates
        unsigned age, frame;
        std::uint32_t firstYoungerBullet;
    };
    static constexpr unsigned capacity = 192;
    Splash splash_[capacity];
    unsigned count_ = 0;
    int surface_ = 0;
    bool present_ = false;

    static int pixel(std::int32_t value) { return Fixed16::roundQ16(value); }
    bool overlaps(int left, int top, int right, int bottom) const {
        // WaterLine at x=160, collision sprite 720 (axis-aligned, inclusive).
        return present_ && right >= -8 && left <= 472 && bottom >= surface_ - 9 && top <= surface_ + 29976;
    }

public:
    void reset() { present_ = false; count_ = 0; }
    void create(int y) { present_ = true; surface_ = y; }
    bool present() const { return present_; }
    int surface() const { return surface_; }
    bool point(int x, int y) const { return overlaps(x,y,x,y); }
    bool overlaps(const ContactBounds& box)const{
        return overlaps(box.left,box.top,box.right-1,box.bottom-1);
    }

    bool playerContact(long x, long y, bool wasWet, bool& wet, int& rise) const {
        wet = false;
        rise = 0;
        if (!present_) return true;
        PlayerBoxContact::Bounds b;
        std::int32_t left, top, right, bottom;
        if (!PlayerBoxContact::prepare(x*5,y*5,240,176,b) || !b.left.roundPixel(left) ||
            !b.right.roundPixel(right) || !b.top.roundPixel(top) || !b.bottom.roundPixel(bottom)) return false;
        wet = overlaps(left,top,right,bottom);
        if (!wet || wasWet) return true;
        // At a ties-to-even half pixel, subtracting a whole pixel can move the
        // rounded mask by zero or two pixels on the last probe.
        rise = bottom - (surface_ - 9);
        for (;;) {
            if (!PlayerBoxContact::prepare(x*5,(y-256L*rise)*5,240,176,b) || !b.bottom.roundPixel(bottom)) return false;
            if (bottom < surface_ - 9) return true;
            ++rise;
        }
    }

    void splash(long x, long y, int rise, long velocity, bool entering,
                std::uint32_t firstYoungerBullet, GameMakerRandom& random) {
        const auto sample = [&random](unsigned span) {
            return std::int32_t((std::uint64_t(random.nextU32())*span)>>32);
        };
        for (unsigned n = 0; n < 24; ++n) {
            const int dx = int(random.chooseIndexSmall(5)) - 2;
            const auto sx = std::int32_t((x + (240L+dx)*256) * 256);
            const auto sy = std::int32_t((y + (176L-rise)*256) * 256);
            const long fall = velocity > 0 ? velocity * 2 / 15 : 256;
            long vy = sample(unsigned(fall*256)) - fall*256;
            if (velocity <= 0) vy -= 65536;
            long vx = sample(velocity > 0 ? 131072 : 65536);
            if (random.chooseIndexSmall(2)) vx = -vx;
            const unsigned frame = random.irandomSmall(7);
            if (!entering) vy = sample(3*65536);
            if (count_ == capacity) continue;
            splash_[count_++] = {sx,sy,std::int32_t(vx),std::int32_t(vy),0,frame,firstYoungerBullet};
        }
    }

    template<class Wall> bool step(bool hard, Wall wall) {
        unsigned kept = 0;
        for (unsigned i = 0; i < count_; ++i) {
            auto s = splash_[i];
            if (++s.age == 120) continue;
            s.vx = s.vx*100/101;
            s.vy += 1311; // 0.02 in Q16
            s.x += s.vx;
            s.y += s.vy;
            const int x = pixel(s.x), y = pixel(s.y);
            const ContactBounds box{x-(hard?2:1),x+(hard?2:1),y-(hard?2:3),y+(hard?2:-1)};
            if (overlaps(box.left,box.top,box.right-1,box.bottom-1)) continue;
            bool blocked = false;
            if (!wall(box,blocked)) return false;
            if (!blocked) splash_[kept++] = s;
        }
        count_ = kept;
        return true;
    }

    unsigned splashCount() const { return count_; }
    // The room layer inserts at the head. Bullets and splash particles
    // share depth 0, and scrCheckInWater runs before any shots that Step.
    template<class Draw> bool drawSplashBefore(unsigned& remaining,std::uint32_t bullet,Draw draw) const {
        while (remaining && splash_[remaining-1].firstYoungerBullet > bullet) {
            const auto& s = splash_[--remaining];
            // Create draws irandom(7), while sprites 723 and 724 each have
            // four subimages. Default Draw wraps the selected image index.
            if (!draw(pixel(s.x),pixel(s.y),(s.frame+s.age*3/10)%4)) return false;
        }
        return true;
    }
};
}
#endif
