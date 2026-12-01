#ifndef DOWNWELL_CORE_GAMEPLAY_LIMITS_H
#define DOWNWELL_CORE_GAMEPLAY_LIMITS_H

namespace downwell {
// Simulation storage must not depend on the target's hardware sprite count.
constexpr unsigned gameplayBulletCapacity = 16;
// W1.19: the original has no bullet limit. A gem-high SHOTGUN shot is
// sixteen bulletRanged pellets living up to about 30 Steps (Laser Sight's
// decTimer 6, nine 0.8 decelerations below speed 3, six frames at image_speed
// 0.4) against its rof of 15, so a stomp-recharged flight keeps three volleys
// (48) alive; Drone shots and Gunpowder Blocks box chains add bulletDrones
// that the gun table does not bound. 64 covers both and the measured peak
// (40 over 300 Gunpowder Blocks slices); a birth into a full pool is dropped
// (GameplayWorld::allocateBullet), an explicit approximation. The shared
// collision routing (GameplayCollisionView, 4 KiB) allows about 71.
constexpr unsigned gameplayCompactBulletCapacity = 64;
constexpr unsigned gameplayGemCapacity = 64;
// Background cells repainted after one update: boxes broken this update,
// the player's head break, and scenery whose builder art changed. Boxes in
// view, not bullets, bound the first (a world-one level holds 3 to 65 boxes
// in all), so W1.19's larger bullet pool leaves it at 32. GameplayFrame
// carries these arrays by value and the Amiga task stack is 8 KB.
constexpr unsigned gameplayBoxRepaintCapacity = 32;
constexpr unsigned gameplaySceneryRepaintCapacity = 32;
constexpr unsigned gameplayRepaintCapacity = gameplayBoxRepaintCapacity + 1 + gameplaySceneryRepaintCapacity;
// Compact scrEffectSpawn (219) and emitMovingFx (220) records per room. A
// gem-high SHOTGUN burst alone spawns one 602 per pellet (sixteen).
constexpr unsigned gameplayCompactNoLoopCapacity = 32, gameplayCompactMovingCapacity = 48;
// Compact object-370 debris (two per box, scenery bursts). W1.9: a
// Gunpowder Blocks chain breaks a whole cluster of boxes within a second.
constexpr unsigned gameplayCompactDebrisCapacity = 48;
// Compact objDeadBody 263 (W1.6): world-one enemy corpses live 180 updates
// unless they leave the view first.
constexpr unsigned gameplayCompactCorpseCapacity = 16;
// Compact bulletBlast 276, bulletExplosion1 272 and explosionSmall 274 (W1.9):
// one Rest in Pieces corpse makes four, a popped balloon six; each lives
// 14 to 48 updates.
constexpr unsigned gameplayCompactBlastCapacity = 24;
// Compact fxBlood 223 (W1.9 Knife and Fork): five per eaten body, each
// living until a wall or 120 updates; a full store drops the drop.
constexpr unsigned gameplayCompactBloodCapacity = 20;
// Compact fxTimeShard 238: shardLimit 20 plus one Begin Step's two bursts.
constexpr unsigned gameplayCompactShardCapacity = 32;
// Beyond rmMain's serialized 300000-pixel height, but safe when multiplied
// by Q8 on a 32-bit 68000. Absence of terrain must not create a local floor.
constexpr int gameplayNoLanding = 1000000;
}

#endif
