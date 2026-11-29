#ifndef DOWNWELL_CORE_COLOR_H
#define DOWNWELL_CORE_COLOR_H
#include <cstdint>

namespace downwell {

struct Color {
    std::uint8_t r;
    std::uint8_t g;
    std::uint8_t b;
    std::uint8_t a;
};

} // namespace downwell

#endif
