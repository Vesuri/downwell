#ifndef DOWNWELL_CORE_TITLE_SMOKE_H
#define DOWNWELL_CORE_TITLE_SMOKE_H
#include "FixedPoint.h"
#include <cstdint>
namespace downwell {
// W1.35: objTitle's emitMovingFx puffs of sprTitleSparkle1/2 (655, 656):
// Step 0's rise puff (half the steps while the title rises) and Alarm 0's
// burst of 20. The VM evaluates emitMovingFx's arguments right to left;
// parentMovingFx Create has no random calls. Each puff moves at direction
// 90; myFx.image_angle = 0 afterwards draws it upright.
// emit(x, y, sprite, imageSpeed, speed), Q16 room coordinates.
struct TitleSmoke {
    // random_range(low, low + width) in Q16 from one word.
    template<class Random> static Fixed16 range(Random& random, std::int32_t low, std::int32_t width) {
        return Fixed16::random(random.nextU32(), Fixed16::raw(width)) + Fixed16::raw(low);
    }
    template<class Random, class Emit> static bool burst(Random& random, Fixed16 x, Fixed16 y, Emit emit) {
        for (unsigned particle = 0; particle < 20; ++particle) {
            const Fixed16 speed = range(random, 6554, 6554);   // random_range(0.1, 0.2)
            const Fixed16 image = range(random, 2294, 10813);  // random_range(0.035, 0.2)
            const int sprite = 655 + int(random.chooseIndexSmall(2));
            const Fixed16 dy = range(random, -16 * 65536, 32 * 65536);
            const Fixed16 dx = range(random, -70 * 65536, 140 * 65536);
            if (!emit(x + dx, y + dy, sprite, image, speed)) return false;
        }
        return true;
    }
    template<class Random, class Emit> static bool rise(Random& random, Fixed16 x, Fixed16 y, Emit emit) {
        if (!random.chooseIndexSmall(2)) return true; // choose(0, 1)
        const Fixed16 image = range(random, 6554, 26214); // random_range(0.1, 0.5)
        const int sprite = 655 + int(random.chooseIndexSmall(2));
        const Fixed16 dy = range(random, -16 * 65536, 32 * 65536);
        const Fixed16 dx = range(random, -66 * 65536, 132 * 65536);
        return emit(x + dx, y + dy, sprite, image, Fixed16::raw(6554)); // speed 0.1
    }
};
}
#endif
