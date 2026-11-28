#ifndef DOWNWELL_CORE_INTERACTION_PROMPT_H
#define DOWNWELL_CORE_INTERACTION_PROMPT_H
#include "HudReal.h"
namespace downwell {
// scrCheckThisSignStep uses binary64 arithmetic, not a decimal tenths counter.
struct InteractionPrompt {
    HudReal phase;
    bool step(bool eligible) {
        const auto two = HudReal::integer(2);
        if (eligible) {
            if(order(twoBounds)<0)phase=two;
            if(order(limitBounds)<=0)phase=phase.add({0x13333333333333ULL, -2}); // .3
        } else {
            phase = phase.add({0x1999999999999aULL, -4}); // .1
            if(order(twoBounds)>0)phase=phase.subtract(two); // once, not modulo
        }
        return true;
    }
    unsigned frame() const { return phase.floor(); }
    // compareRunnerReal(phase, c): the sign of the rounded binary64
    // difference outside its 1e-5 band. It is monotone in phase, so it is
    // exact as two thresholds per constant: +1 from above, -1 from below
    // (InteractionPromptTest checks them against the binary64 form).
    struct Bounds { HudReal below, above; };
    static constexpr Bounds twoBounds{{0x1ffff583a53b8eULL, 0}, {0x1000053e2d6239ULL, 1}};
    static constexpr Bounds limitBounds{{0x146663c74fb549ULL, 2}, {0x146669057d1783ULL, 2}}; // 5.1
    static int order(HudReal value, Bounds bounds) {
        if (!value.less(bounds.above)) return 1;
        return bounds.below.less(value) ? 0 : -1;
    }
private:
    int order(Bounds bounds) const { return order(phase, bounds); }
};
}
#endif
