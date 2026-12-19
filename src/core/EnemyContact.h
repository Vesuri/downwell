#ifndef DOWNWELL_CORE_ENEMY_CONTACT_H
#define DOWNWELL_CORE_ENEMY_CONTACT_H

#include "GameMakerRounding.h"

namespace downwell {

// Integer pixel-cell edges: right/bottom are exclusive. Margin/origin values
// are verified against the pinned data.win export by verify-enemy-contact.py.
struct ContactBounds { int left, right, top, bottom; };
// The verified records; contactSpriteBounds reads the same values from a
// table built from them at compile time.
constexpr ContactBounds contactSpriteBoundsReference(int sprite) {
    switch (sprite) {
        case 31: return {-4, 4, -4, 8};
        case 84: return {-2, 2, -1, 2};
        case 91: return {-4, 4, -2, 1};
        case 133: return {-4, 4, -4, 4};
        case 134: return {-6, 6, -6, 6};
        case 139: return {-8, 8, -7, 9};
        case 140: return {-8, 8, -7, 9};
        case 153: return {-6, 7, -4, 4};
        case 154: return {-6, 7, -4, 4};
        case 157: return {-5, 5, -6, 6};
        case 162: return {-6, 0, -6, 7};
        case 163: return {-6, 7, -4, 5};
        case 164: return {-6, 7, -4, 5};
        case 166: return {-6, 6, -5, 8};
        case 174: return {-9, 9, -6, 4};
        case 177: return {-7, 7, -6, 7};
        case 186: return {-8, 8, -4, 8};
        case 192: return {-8, 8, -8, 8};
        case 194: return {-8, 8, -8, 8};
        case 203: return {-4, 4, -8, 11};
        case 208: return {-10, 10, -7, 8};
        case 226: return {-7, 7, -8, 6};
        case 243: return {-8, 8, -6, 8}; // sprJumpySkull: enmJumpySkull's mask (C1.3)
        case 278: return {-5, 5, -5, 5};
        case 289: return {-9, 9, -4, 4};
        case 324: return {-5, 5, -6, 8}; // Squid retains this mask during hit stun.
        case 335: return {-9, 9, -6, 4}; // sprTurtle's persistent mask
        case 338: return {-6, 6, -6, 6}; // Aquifer spawner's Mohawk probe
        case 343: return {-8, 8, -8, 7};
        case 345: return {-8, 8, -7, 8};
        case 458: return {2, 8, -3, 3};
        case 459: return {-4, 6, -3, 3};
        case 457: return {-4, 4, -4, 4};
        case 460: return {-5, 5, -4, 5};
        case 465: return {-4, 4, -4, 4};
        case 466: return {-2, 2, -4, 4};
        case 461: return {-20, 20, -30, 13};
        case 463: return {-25, 25, -26, 25};
        case 467: return {-3, 3, -3, 3};
        case 470: return {-8, 8, -8, 8};
        case 471: return {-16, 16, -10, 66};
        case 472: return {4, 8, -2, 2};
        case 473: return {4, 9, -3, 3};
        case 485: return {-8, 8, -15, 9};
        case 486: return {-14, 15, -22, 9};
        case 487: return {-12, 15, -15, 9};
        case 496: return {-15, 15, -15, 9};
        case 497: return {-14, 15, -15, 9};
        case 526: return {-5, 6, -13, -1};
        case 539: return {-11, 11, -4, 9};
        case 541: return {-13, 13, -7, 8};
        case 543: return {-13, 13, -7, 9};
        case 545: return {-13, 12, -6, 9};
        case 547: return {-7, 7, -4, 8};
        case 550: return {-6, 6, -1, 8};
        case 568: return {-6, 6, -5, 7};
        case 569: return {-9, 10, -7, 9};
        case 575: return {-4, 4, -4, 4}; // sprCatacombThings (C1.2)
        case 585: return {-8, 8, -8, 8};
        case 586: return {-6, 6, -6, 6}; // mask12: Chain (C1.2)
        case 598: return {-5, 5, -5, 5};
        case 599: return {-7, 7, -8, 0};
        case 625: return {-5, 5, -5, 5};
        case 635: return {-8, 9, 2, 8};
        case 636: return {-12, 12, -3, 8};
        case 637: return {-7, 8, 2, 8};
        case 638: return {-10, 10, -1, 8};
        case 702: return {-8, 8, -10, 7};
        case 710: return {-2, 2, -2, 2};
        case 722: return {-5, 5, -5, 5};
        case 723: return {-1, 1, -3, -1};
        case 724: return {-2, 2, -2, 2};
        default: return {0, 0, 0, 0};
    }
}
namespace detail {
// A sprite's byte entry index, then each record's edges (all within a
// signed byte): one indexed load instead of a search of the cases per call.
struct ContactSpriteTable {
    static constexpr int sprites = 725;
    unsigned char entry[sprites];
    signed char edges[77][4];
};
constexpr ContactSpriteTable makeContactSpriteTable() {
    ContactSpriteTable table{};
    unsigned entries = 1; // entry 0: no record
    for (int sprite = 0; sprite < ContactSpriteTable::sprites; ++sprite) {
        const ContactBounds b = contactSpriteBoundsReference(sprite);
        if (!b.left && !b.right && !b.top && !b.bottom) continue;
        table.edges[entries][0] = static_cast<signed char>(b.left);
        table.edges[entries][1] = static_cast<signed char>(b.right);
        table.edges[entries][2] = static_cast<signed char>(b.top);
        table.edges[entries][3] = static_cast<signed char>(b.bottom);
        table.entry[sprite] = static_cast<unsigned char>(entries++);
    }
    return table;
}
inline constexpr ContactSpriteTable contactSpriteTable = makeContactSpriteTable();
}
inline ContactBounds contactSpriteBounds(int sprite) {
    using Table = detail::ContactSpriteTable;
    if (static_cast<unsigned>(sprite) >= static_cast<unsigned>(Table::sprites)) return {0, 0, 0, 0};
    const signed char* e = detail::contactSpriteTable.edges[detail::contactSpriteTable.entry[sprite]];
    return {e[0], e[1], e[2], e[3]};
}

inline int enemyContactMask(int object, int sprite,int explicitMask=-1) {
    switch (object) {
        case 111: return sprite;
        case 116: return explicitMask>=0?explicitMask:sprite;
        case 112: return 186; // Create: mask_index = sprite_index
        case 113: return 166; // serialized explicit mask
        case 115: return 174; // serialized explicit masks, unchanged by hit art
        case 114: return 289; // Create: mask_index = normalSpr
        case 118: case 173: return 153;
        case 117: return 177;
        case 119: return 278;
        case 120: return 208; // Explicit mask: unchanged by throw/hit artwork.
        case 121: return sprite;
        case 122: return explicitMask>=0?explicitMask:625;
        case 123: case 124: return explicitMask>=0?explicitMask:226;
        case 126: return 243; // Create: mask_index = sprJumpySkull
        case 128: return 338;
        case 129: return 335;
        case 130: return 343; // Create sets mask_index to the normal sprite.
        case 131: return 345;
        case 132: return 324;
        default: return -1;
    }
}

struct ContactActor {
    long x, y; // Q8 precise state, rounded like the source x/y assignments
    int scaleX, scaleY; // supported active states use unit flips only
    int mask;
};

inline bool contactBoundsOverlap(const ContactBounds& a,const ContactBounds& b) {
    return a.left<a.right && a.top<a.bottom && b.left<b.right && b.top<b.bottom &&
        a.left<b.right && b.left<a.right && a.top<b.bottom && b.top<a.bottom;
}

inline ContactBounds contactWorldBounds(const ContactActor& actor) {
    ContactBounds bounds = contactSpriteBounds(actor.mask);
    if (actor.scaleX < 0) {
        const int left = bounds.left;
        bounds.left = -bounds.right; bounds.right = -left;
    }
    if (actor.scaleY < 0) {
        const int top = bounds.top;
        bounds.top = -bounds.bottom; bounds.bottom = -top;
    }
    const int x = (int)roundGameMakerQ8(actor.x);
    const int y = (int)roundGameMakerQ8(actor.y);
    bounds.left += x; bounds.right += x;
    bounds.top += y; bounds.bottom += y;
    return bounds;
}

// contactWorldBounds for an actor at whole pixels (Q8 x*256, y*256), which
// round to themselves: the motion scripts' solid tests.
inline ContactBounds contactPixelBounds(int x, int y, int scaleX, int scaleY, int mask) {
    ContactBounds bounds = contactSpriteBounds(mask);
    if (scaleX < 0) {
        const int left = bounds.left;
        bounds.left = -bounds.right; bounds.right = -left;
    }
    if (scaleY < 0) {
        const int top = bounds.top;
        bounds.top = -bounds.bottom; bounds.bottom = -top;
    }
    bounds.left += x; bounds.right += x;
    bounds.top += y; bounds.bottom += y;
    return bounds;
}

enum class EnemyContact { none, stomp, damage };
// stompY is the Q8 value compared with global.ply. Families whose private yy
// is not on the Q8 lattice pass its exact ceiling: yy > p+2 <=> ceil > p+512.
inline EnemyContact classifyEnemyContact(const ContactActor& player,
    const ContactActor& enemy, int object, long playerStartY, long stompY) {
    const ContactBounds a = contactWorldBounds(player);
    const ContactBounds b = contactWorldBounds(enemy);
    if (a.left == a.right || b.left == b.right ||
        a.left >= b.right || b.left >= a.right ||
        a.top >= b.bottom || b.top >= a.bottom) return EnemyContact::none;
    const bool stompable = object == 111 || object == 112 || object == 113 ||
        object == 114 || object == 115 || object == 116 || object == 121 || object == 124 || object == 126 ||
        (object>=129&&object<=132);
    // typStompable compares enemy yy, not rounded y, to global.ply published
    // by scrPlMovement BEFORE the player's integration in this frame.
    return stompable && stompY > playerStartY + 2 * 256
        ? EnemyContact::stomp : EnemyContact::damage;
}
// enmSkeleton 120's own Collision with objPlayer_n (C1.4), not
// typStompable: with y > global.ply an airborne, falling player stomps; then
// a grounded player, or one below its origin (global.ply > y), is damaged.
// Rising onto its head does neither. y is the whole published pixel and
// global.ply the frame-start Q8 position, so the comparisons are exact.
inline EnemyContact classifySkeletonContact(const ContactActor& player,
    const ContactActor& enemy, long playerStartY, int enemyY, bool grounded, bool falling) {
    const ContactBounds a = contactWorldBounds(player);
    const ContactBounds b = contactWorldBounds(enemy);
    if (a.left == a.right || b.left == b.right ||
        a.left >= b.right || b.left >= a.right ||
        a.top >= b.bottom || b.top >= a.bottom) return EnemyContact::none;
    const long y = long(enemyY) * 256;
    if (y > playerStartY && !grounded && falling) return EnemyContact::stomp;
    return grounded || playerStartY > y ? EnemyContact::damage : EnemyContact::none;
}
inline EnemyContact classifyEnemyContact(const ContactActor& player,
    const ContactActor& enemy, int object, long playerStartY) {
    return classifyEnemyContact(player, enemy, object, playerStartY, enemy.y);
}

} // namespace downwell
#endif
