#ifndef DOWNWELL_CORE_ENEMY_CREATE_PROFILE_H
#define DOWNWELL_CORE_ENEMY_CREATE_PROFILE_H
namespace downwell {
struct EnemyCreateProfile {
    int health, reward;
    unsigned animationRate; // twentieths of one image frame
};
// Area-one Create-event constants. Checked against pinned VM assembly by
// verify-enemy-create.py; no platform-specific copies of these rules.
constexpr EnemyCreateProfile enemyCreateProfile(int object) {
    switch (object) {
        case 111: return {5, 6, 5};
        case 112: return {5, 14, 3};
        case 113: return {35, 20, 0};
        case 114: return {15, 6, 4};
        case 116: return {15, 12, 4};
        case 117: return {20, 24, 2};
        case 119: return {3, 6, 2};
        // enmJumpySkull (C1.3): its 0.175 rate is in fortieths, set by its Step.
        case 126: return {10, 4, 7};
        // enmSkeleton (C1.4): ehp 60, money 10, imgSp 0 until its first Step.
        case 120: return {60, 10, 0};
        default: return {0, 0, 0};
    }
}
// The layer depth the compatibility instance_create gives each area-one
// enemy family (their OBJT depth is 0); its Draw joins that layer. The
// world-one replay test checks it against the object pack.
constexpr int enemyDrawDepth(int object) {
    switch (object) {
        case 111: case 119: return -20000;
        case 116: case 126: return -19000;
        case 120: return 14000; // enmSkeleton: behind gems (10000) and shots
        case 121: return -10500;
        case 122: case 123: return -11000;
        case 124: return -10000;
        case 115: return -18000;
        case 113: return -15000;
        case 118: return -11000;
        case 112: case 117: return -10000;
        case 114: case 173: return -100000;
        case 128: return -14000;
        case 129: return -10000;
        case 130: case 131: return -12000;
        case 132: return -13000;
        default: return 0;
    }
}
// Transitional SDL instance adapter; target simulation keeps the integer rate.
template<class Instance>
void applyEnemyCreateStats(Instance& instance, int object) {
    const auto profile = enemyCreateProfile(object);
    instance.health = profile.health;
    instance.reward = profile.reward;
    instance.imageSpeed = profile.animationRate / 20.0F;
}
} // namespace downwell
#endif
