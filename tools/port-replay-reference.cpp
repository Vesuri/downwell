#include "core/PortReplay.h"
#include "core/Replay.h"
#include "verify/GemVerification.h"
#include "verify/MotionBinary64Verification.h"
#include "verify/PlayerDeathVerification.h"
#include "verify/MachineGunVerification.h"
#include "core/GameplayWorld.h"
#include "verify/RunnerSpatialVerification.h"
#include "verify/CorpseVerification.h"
#include "verify/DamageNumberVerification.h"
#include "verify/PlayerPreciseVerification.h"
#include "core/ReplayFrameTrace.h"

#include <cinttypes>
#include <cstdio>
#include <cstring>

int main(int argc,char** argv) {
    if(argc>2||(argc==2&&std::strcmp(argv[1],"--no-frame-trace")))return 20;
    const bool frameTrace=argc==1;
    const downwell::ReplayReader replay(downwell::portReplayBytes,
                                        downwell::portReplaySize);
    if (!replay.valid()||replay.frameCount()>downwell::ReplayFrameTrace::capacity)
        return 1;

    GameplayWorld runtime(300);
    runtime.configureOpenSpaceContacts();
    for (std::uint32_t frame = 0; frame < replay.frameCount(); ++frame) {
        downwell::Input input;
        if (!replay.frame(frame, input))
            return 2;
        runtime.step(downwell::packReplayInput(input));
        // The Amiga loop stops on lost effects; so does its reference.
        if(!runtime.effectsSucceeded()||!runtime.generationSucceeded())return 14;
        if(frameTrace){
            std::uint32_t trace[downwell::ReplayFrameTrace::words];
            downwell::ReplayFrameTrace::capture(runtime,trace);
            std::printf("FRAME %u",unsigned(frame+1));
            for(auto word:trace)std::printf(" %08" PRIx32,word);
            std::putchar('\n');
        }
    }

    const std::uint64_t digest = runtime.trajectoryDigest();
    const auto gems = downwell::verifyGemSimulation();
    if (gems.coverage != downwell::gemVerificationCoverage) return 3;
    const auto death = downwell::verifyPlayerDeath();
    if (death.coverage != downwell::playerDeathVerificationCoverage) return 4;
    const auto weapon = downwell::verifyMachineGun();
    if (weapon.coverage != downwell::machineGunVerificationCoverage) return 5;
    std::printf("%" PRIu32 " %08" PRIx32 " %08" PRIx32 " 400 %08" PRIx32 " %08" PRIx32 " %02x 480 %08" PRIx32 " %08" PRIx32 " %03x 64 %08" PRIx32 " %08" PRIx32 " %02x\n",
                replay.frameCount(), (std::uint32_t)(digest >> 32),
                (std::uint32_t)digest, (std::uint32_t)(gems.digest >> 32),
                (std::uint32_t)gems.digest, gems.coverage,
                (std::uint32_t)(death.digest >> 32), (std::uint32_t)death.digest, death.coverage,
                (std::uint32_t)(weapon.digest >> 32), (std::uint32_t)weapon.digest, weapon.coverage);
    const auto motion = downwell::verifyMotionBinary64();
    const auto bench = downwell::benchmarkMotionBinary64();
    if (motion.failures || bench.failures) return 6;
    std::printf("MOTION %u %08x %u %08x %u\n", motion.updates, motion.digest, motion.failures, bench.digest, bench.failures);
    const auto bones = downwell::verifyBoneMotion(), boneBench = downwell::verifyBoneMotion(true);
    if (bones.failures || boneBench.failures) return 7;
    std::printf("BONE %u %08x %u %08x %u\n", bones.updates, bones.digest, bones.failures, boneBench.digest, boneBench.failures);
    const auto createdBones = downwell::verifyBoneCreate();
    if (createdBones.failures) return 8;
    std::printf("BONE_CREATE %u %08x %u\n",createdBones.updates,createdBones.digest,createdBones.failures);
    const auto animatedBones=downwell::verifyBoneAnimation();
    if(animatedBones.failures) return 9;
    std::printf("BONE_ANIMATION %u %08x %u\n",animatedBones.updates,animatedBones.digest,animatedBones.failures);
    const auto spatial=downwell::verifyRunnerSpatialMutations();
    if(spatial.failures) return 10;
    std::printf("SPATIAL %u %08x %u\n",spatial.checks,spatial.digest,spatial.failures);
    const auto corpses=downwell::verifyCorpses();
    if(corpses.failures)return 11;
    std::printf("CORPSE %u %08x %u\n",corpses.checks,corpses.digest,corpses.failures);
    const auto numbers=downwell::verifyDamageNumbers();
    if(numbers.failures)return 12;
    std::printf("DAMAGE_NUMBER %u %08x %u\n",numbers.checks,numbers.digest,numbers.failures);
    const auto precise=downwell::verifyPlayerPrecise();
    if(precise.failures)return 13;
    std::printf("PLAYER_PRECISE %u %08x %u\n",precise.checks,precise.digest,precise.failures);
    return 0;
}
