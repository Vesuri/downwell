#ifndef DOWNWELL_CORE_AQUIFER_OXYGEN_H
#define DOWNWELL_CORE_AQUIFER_OXYGEN_H

#include "FixedPoint.h"
#include "HudReal.h"

namespace downwell {

// objPlayer_n alarms 8 and 9, gainOxygen, and the two oxygen Draw events.
// RunSession retains the air value shared with the time-stop code.
struct AquiferOxygen {
    enum class Breath { none, bubble, breathe, warning, urgent };
    static constexpr auto full = Fixed16::fromInteger(100);
    static unsigned breathInterval(Fixed16 oxygen){
        return oxygen.v>40*65536?120:oxygen.v>20*65536?60:40;
    }

    unsigned breathAlarm = 60, depletionAlarm = 13;
    unsigned breath = 0, refillStun = 0;
    HudReal blink{};
    unsigned ringSprite = 0, ringFrame = 0;
    bool readoutVisible = false;

    void reset(bool hard) {
        *this = {};
        depletionAlarm = rate(hard);
    }

    void gain(Fixed16& oxygen, Fixed16 amount) {
        const auto sum = std::int64_t(oxygen.v) + amount.v;
        constexpr std::int32_t minimum = -0x7fffffff - 1;
        oxygen = sum > full.v ? full : Fixed16::raw(sum < minimum ? minimum : std::int32_t(sum));
        depletionAlarm = 30;
        breathAlarm = 5;
        refillStun = 7;
    }

    Breath advanceBreath(Fixed16 oxygen, bool canBreathe) {
        if (--breathAlarm) return Breath::none;
        breathAlarm = 120;
        if (!canBreathe) return Breath::none;
        if (breath < 3) {
            ++breath;
            breathAlarm = 5;
            return Breath::bubble;
        }
        breath = 0;
        breathAlarm = breathInterval(oxygen);
        if (oxygen.v > Fixed16::fromInteger(40).v) return Breath::breathe;
        if (oxygen.v > Fixed16::fromInteger(20).v) return Breath::warning;
        return Breath::urgent;
    }

    bool advanceDepletion(Fixed16& oxygen, bool hard, bool wet, bool stopped, bool immune) {
        if (--depletionAlarm) return false;
        if (!wet) oxygen = full;
        else if (!stopped && !immune && oxygen.v > 0) oxygen.v -= Fixed16::fromInteger(1).v;
        depletionAlarm = oxygen.v > full.v ? rate(hard) / 2 : rate(hard);
        return wet && !stopped && !immune && oxygen.v <= 0;
    }

    void draw(Fixed16 oxygen, bool hard, bool showRing, bool showReadout) {
        ringSprite = 0;
        if (showRing && oxygen.v > 0) {
            ringFrame = oxygen.v >= full.v ? 0 : unsigned((full.v - oxygen.v) * 15 / full.v);
            ringSprite = refillStun ? 726 : 725;
            if (refillStun) {
                --refillStun;
                if (ringFrame) --ringFrame;
            }
        }

        readoutVisible = showReadout;
        if (!showReadout) return;
        // Draw adds binary64 values, including their rounding at blink edges.
        if (hard) {
            if (oxygen.v >= full.v) blink = {};
            else if (oxygen.v < 0) blink = HudReal::integer(3);
            else blink = blink.add({0x13333333333333ULL, -2}); // 0.3
        } else if (oxygen.v >= Fixed16::fromInteger(40).v) blink = {};
        else if (oxygen.v < Fixed16::fromInteger(20).v)
            blink = blink.add({0x1999999999999aULL, -3}); // 0.2
        else blink = blink.add({0x1999999999999aULL, -4}); // 0.1
    }

    bool warningRed() const { return (blink.floor() & 1u) != 0; }

private:
    static unsigned rate(bool hard) { return hard ? 7 : 13; }
};

}
#endif
