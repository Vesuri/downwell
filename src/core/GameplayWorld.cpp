#include "GameplayWorld.h"
#include "TitleSmoke.h"
#include "core/GardenGround.h"
#include "PlayerBoxContact.h"
#include "PlayerHorizontalBinary64.h"
#include "DivideBinary64.h"
#include "NarrowAtan.h"
#include "UnitSequenceFrames.h"
#include "GameplayPlayerStep.h"
#include "core/MainRoomLifetime.h"
#include "core/MainRoomActivation.h"
#include "Profile.h"

#include "core/PortCheckpoint.h"
#include "core/GameMakerRounding.h"
#include "core/EnemyPresentation.h"
#include "core/EnemyCreateProfile.h"
#include "core/EnemyStepPresentation.h"
#include "core/EnemyContact.h"
#include "core/EnemyContactResponse.h"
#include "core/CurrencyReward.h"
#include "core/CurrencyStep.h"
#include "core/LaserColumnScan.h"
#include "core/EnemyAlarmEvents.h"
#include "core/AlarmBank.h"
#include "core/FrogBehavior.h"
#include "core/FrogMotion.h"
#include "core/FrogSourceStep.h"
#include "core/StandardBulletStep.h"
#include "core/StandardBulletImpact.h"
#include "core/PlayerLifeRules.h"
#include "core/StableInstanceSlots.h"
#include "core/FrogVerticalMotion.h"
#include "core/BatMotion.h"
#include "core/Replay.h"
#include "core/SolidCollision.h"
#include "core/NarrowArithmetic.h"
#include "PlacementNew.h"
#include "core/ProjectilePublication.h"
#include "core/BoxDestructionScript.h"
#include "core/CurrencyCollisionBounds.h"
#include "core/BoneViewRetirement.h"
namespace {
// W3.20: binary64 producers of the Q16 effect owners convert at the call;
// these go as stages 3 and 4 convert the producers themselves.
bool q16(downwell::MotionBinary64 v,downwell::Fixed16& out){return downwell::Fixed16::fromBinary64(v,out);}
// A shot's published builtin x or y (binary32, ProjectilePublication) as
// the nearest Q16.
bool publishedQ16(downwell::MachineGunTrajectory::Coordinate c,int origin,downwell::Fixed16& out){
    downwell::RunnerImageValue value;
    return downwell::ProjectilePublication::coordinate(c,origin,value)&&downwell::Fixed16::fromBinary32(value.bits,out);
}
// A Q20 shot coordinate plus its room origin as the nearest Q16, halves to
// even (the wall hit's exact pixel + fraction / 2^20).
bool shotQ16(downwell::MachineGunTrajectory::Coordinate c,int origin,downwell::Fixed16& out){
    static_assert(downwell::MachineGunTrajectory::unit==1<<20,"Q20 shot fractions");
    const std::int32_t pixel=c.pixel+origin;
    if(pixel< -32767||pixel>32767||c.fraction>=unsigned(downwell::MachineGunTrajectory::unit))return false;
    const std::uint32_t rest=c.fraction&15u;std::int32_t q=pixel*65536+std::int32_t(c.fraction>>4);
    if(rest>8||(rest==8&&(q&1)))++q;
    out=downwell::Fixed16::raw(q);return true;
}
// Image speeds stay binary32 (the source's image_speed), so the animation
// timeline is unchanged: 0.5, 0.4, 0.3 and 1.
constexpr downwell::RunnerImageValue half{0x3f000000u},fourTenths{0x3ecccccdu},threeTenths{0x3e99999au},unitSpeed{0x3f800000u};
}

downwell::ResultsDestination GameplayWorld::restartFromResults(
        downwell::DeathMenuSequence::Action action, std::uint32_t seed, unsigned initialRingOrigin) {
    const auto destination = downwell::resultsDestination(action);
    if (destination == downwell::ResultsDestination::none) return destination;
    if(!runAudio_.reset()){run_.effectsSucceeded=false;return downwell::ResultsDestination::none;}
    const auto runAudio=runAudio_;
    const auto encounterUpdateOwner=encounterUpdateOwner_;
    const auto encounterCollision=collisionPass_;
    auto* const encounterCollisionContext=collisionPassContext_;
    auto* const encounterInput=encounterInput_;
    if(encounterInput)encounterInput->resetPublication();
    if(levelNumbers_&&!levelNumbers_->clear()){run_.effectsSucceeded=false;return downwell::ResultsDestination::none;}
    if(limboShards_&&!limboShards_->clear()){run_.effectsSucceeded=false;return downwell::ResultsDestination::none;}
    if(registeredFlash_&&!registeredFlash_->clear()){run_.effectsSucceeded=false;return downwell::ResultsDestination::none;}
    if(resultInstance_&&!resultInstance_->clear()){run_.effectsSucceeded=false;return downwell::ResultsDestination::none;}
    if(!clearRoomTimeChanges()||!clearRoomTimeShards())return downwell::ResultsDestination::none;
    if(entryDithers_&&!entryDithers_->clear()){run_.effectsSucceeded=false;return downwell::ResultsDestination::none;}
    compactEntryLive_=false;
    if(ditherAbove_&&!ditherAbove_->clear()){run_.effectsSucceeded=false;return downwell::ResultsDestination::none;}
    if(builderController_&&!builderController_->clear()){run_.effectsSucceeded=false;return downwell::ResultsDestination::none;}
    if(playerControllers_&&!playerControllers_->clear()){run_.effectsSucceeded=false;return downwell::ResultsDestination::none;}
    if(scattered_&&!scattered_->clear()){run_.effectsSucceeded=false;return downwell::ResultsDestination::none;}
    if(spawners_&&!spawners_->clear()){run_.effectsSucceeded=false;return downwell::ResultsDestination::none;}
    if(whiteJellies_&&!whiteJellies_->clear()){run_.effectsSucceeded=false;return downwell::ResultsDestination::none;}
    if(redBalls_&&!redBalls_->clear()){run_.effectsSucceeded=false;return downwell::ResultsDestination::none;}
    if(shopInstances_&&!shopInstances_->clear()){run_.effectsSucceeded=false;return downwell::ResultsDestination::none;}
    if(movingEffects_&&!movingEffects_->clear()){run_.effectsSucceeded=false;return downwell::ResultsDestination::none;}
    if(droneBullets_&&!droneBullets_->clear()){run_.effectsSucceeded=false;return downwell::ResultsDestination::none;}
    if(bones_&&!bones_->clear()){run_.effectsSucceeded=false;return downwell::ResultsDestination::none;}
    if(registeredExpiry_&&!registeredExpiry_->clear()){run_.effectsSucceeded=false;return downwell::ResultsDestination::none;}
    if(registeredSmoke_&&!registeredSmoke_->clear()){run_.effectsSucceeded=false;return downwell::ResultsDestination::none;}
    if(registeredBlasts_&&!registeredBlasts_->clear()){run_.effectsSucceeded=false;return downwell::ResultsDestination::none;}
    if(registeredCorpses_&&!registeredCorpses_->clear()){run_.effectsSucceeded=false;return downwell::ResultsDestination::none;}
    if(consumptionParticles_&&!consumptionParticles_->clear()){run_.effectsSucceeded=false;return downwell::ResultsDestination::none;}
    if(skeletons_&&!skeletons_->clear()){run_.effectsSucceeded=false;return downwell::ResultsDestination::none;}
    if(blood_&&!blood_->clear()){run_.effectsSucceeded=false;return downwell::ResultsDestination::none;}
    if(currencyInstances_&&!currencyInstances_->clear()){run_.effectsSucceeded=false;return downwell::ResultsDestination::none;}
    if(!clearRoomDebris())return downwell::ResultsDestination::none;
    if(!clearRoomScriptEffects())return downwell::ResultsDestination::none;
    if(!run_.effectsSucceeded||!clearBulletOwnership())return downwell::ResultsDestination::none;
    if (!run_.effectsSucceeded || !clearEnemyOwnership() || !clearBreakableOwnership() || !retirePlayerOwnership()) return downwell::ResultsDestination::none;
    if(!run_.timeFields.clear()||!run_.sideCameraLockers.clear()){run_.effectsSucceeded=false;return downwell::ResultsDestination::none;}
    if(!goalFieldInstances_.clear()){run_.effectsSucceeded=false;return downwell::ResultsDestination::none;}
    if(!exitControllers_.clear()){run_.effectsSucceeded=false;return downwell::ResultsDestination::none;}
    if(terrainInstances_&&!terrainInstances_->clear()){run_.effectsSucceeded=false;return downwell::ResultsDestination::none;}
    const auto terrainInstances=terrainInstances_;
    if(nativeTerrainInstances_&&!nativeTerrainInstances_->clear()){run_.effectsSucceeded=false;return downwell::ResultsDestination::none;}
    const auto nativeTerrainInstances=nativeTerrainInstances_;
    const auto nativeTerrainBinding=nativeTerrainBinding_;
    const auto entryRooms=entryRooms_;
    const auto playerBirthTiming=playerBirthTiming_;
    const auto scriptSpawnInstances=scriptSpawnInstances_;
    const auto registeredExpiry=registeredExpiry_;
    const auto registeredSmoke=registeredSmoke_;
    const auto registeredBlasts=registeredBlasts_;
    const auto registeredCorpses=registeredCorpses_;
    const auto consumptionParticles=consumptionParticles_;
    const auto debrisInstances=debrisInstances_;
    const auto timeChangeInstances=timeChangeInstances_;
    const auto timeShardInstances=timeShardInstances_;
    const auto entryDithers=entryDithers_;
    const auto ditherAbove=ditherAbove_;
    const auto builderController=builderController_;
    const auto playerControllers=playerControllers_;
    const auto scattered=scattered_;
    const auto spawners=spawners_;
    const auto whiteJellies=whiteJellies_;
    const auto redBalls=redBalls_;
    const auto shopInstances=shopInstances_;
    const auto movingEffects=movingEffects_;
    const auto runControllers=runControllers_;
    const auto resultInstance=resultInstance_;
    const auto levelNumbers=levelNumbers_;
    const auto limboShards=limboShards_;
    const auto areaTitles=compactAreaTitles_;const auto areaTitleCount=compactAreaTitleCount_;
    const auto language=compactLanguage_;
    const auto shopSpeechText=shopSpeechText_;
    const auto registeredFlash=registeredFlash_;
    const auto controllerRoomSpeed=controllerRoomSpeed_;
    const auto droneBullets=droneBullets_;
    const auto bones=bones_;
    const auto skeletons=skeletons_;
    const auto blood=blood_;
    const auto currencyInstances=currencyInstances_;
    const auto currencyOrderCapture=currencyOrderCapture_;void* const currencyOrderContext=currencyOrderContext_;
    const auto currencyStepEligible=currencyStepEligible_;
    const auto phaseBoundary=phaseBoundary_;
    const auto roomAnimation=roomAnimation_;
    const auto actorEndStep=registeredActorEndStep_;void* const actorEndStepContext=registeredActorEndStepContext_;
    const bool actorEndStepOwnsOrdinary=registeredOrdinaryEndStep_;
    const auto roomAlarms=roomAlarms_;void* const roomAlarmsContext=roomAlarmsContext_;
    const bool roomAlarmsOrderScenery=roomAlarmsOrderScenery_;
    const auto resultRoomAlarms=resultRoomAlarms_;void* const resultRoomAlarmsContext=resultRoomAlarmsContext_;
    void* const roomAnimationContext=roomAnimationContext_;
    const auto roomActorDraw=roomActorDraw_;
    const auto roomActorReadOnlyDraw=roomActorReadOnlyDraw_;
    const auto roomActorDrawContext=roomActorDrawContext_;
    const auto enemyOrderCapture=enemyOrderCapture_;
    const auto enemyOrderRevision=enemyOrderRevision_;
    const auto debrisOrderCapture=debrisOrderCapture_;void* const debrisOrderContext=debrisOrderContext_;
    void* const enemyOrderContext=enemyOrderContext_;
    void* const phaseBoundaryContext=phaseBoundaryContext_;
    const auto playerLifecycle=playerLifecycle_;
    const auto nextPlayerIdentity=nextPlayerLifetimeId_;
    const auto enemyLifecycle=enemyLifecycle_;
    const auto breakableLifecycle=breakableLifecycle_;
    const auto nextBreakableIdentity=nextBreakableLifetimeId_;
    const auto records = run_.records();
    const int backgroundMusic=run_.backgroundMusicId;
    const auto controllerRise=run_.gemStreakRise;
    const auto nextBulletIdentity=nextBulletLifetimeId_;
    const auto bulletLifecycle=bulletLifecycle_;
    const auto nextEnemyIdentity=nextEnemyLifetimeId_;
    const auto nextGemIdentity=nextGemLifetimeId_;
    const auto fieldBirths=run_.timeFields.birthSequence();
    const auto fieldLifecycle=run_.timeFields.lifecycle();
    const auto lockerBirths=run_.sideCameraLockers.birthSequence();
    const auto lockerLifecycle=run_.sideCameraLockers.lifecycle();
    const auto goalBirths=goalFieldInstances_.birthSequence();
    const auto goalLifecycle=goalFieldInstances_.binding();
    const auto exitBirths=exitControllers_.birthSequence();
    const auto exitLifecycle=exitControllers_.binding();
    const auto numberBirths=run_.damageNumbers.birthSequence();
    const auto expiryBirths=run_.corpseExpiryEffects.birthSequence();
    const auto scriptBirths=ownedScriptEffects_.birthSequence();
    const auto debrisBirths=ownedDebrisEffects_.birthSequence();
    const auto smokeBirths=run_.smokeEffects.birthSequence();
    const auto bloodBirths=run_.bloodEffects.birthSequence();
    const auto flashBirths=run_.flashEffects.birthSequence();
    const auto foregroundBirth=run_.nextForegroundBirth;
    this->~GameplayWorld();
    new (this) GameplayWorld(initialRingOrigin, false, 1201 - 176, true, enemyLifecycle,breakableLifecycle,{},terrainInstances,entryRooms,playerBirthTiming);
    runAudio_=runAudio;
    // The split frame's borrowed environment survives in-place Retry, just
    // like its input publication. No device/resource is copied into the world.
    if(encounterUpdateOwner){
        encounterUpdateOwner_=encounterUpdateOwner;
        collisionPass_=encounterCollision;collisionPassContext_=encounterCollisionContext;
    }
    bindEncounterInput(encounterInput);
    run_.backgroundMusicId=backgroundMusic;
    nativeTerrainInstances_=nativeTerrainInstances;
    nativeTerrainBinding_=nativeTerrainBinding;
    run_.gemStreakRise=controllerRise; // Persistent controller survives Retry.
    nextBreakableLifetimeId_=nextBreakableIdentity;
    scriptSpawnInstances_=scriptSpawnInstances;
    registeredExpiry_=registeredExpiry;
    registeredSmoke_=registeredSmoke;
    registeredBlasts_=registeredBlasts;
    registeredCorpses_=registeredCorpses;
    consumptionParticles_=consumptionParticles;
    debrisInstances_=debrisInstances;
    timeChangeInstances_=timeChangeInstances;
    timeShardInstances_=timeShardInstances;
    entryDithers_=entryDithers;
    ditherAbove_=ditherAbove;
    builderController_=builderController;
    playerControllers_=playerControllers;
    scattered_=scattered;
    spawners_=spawners;
    whiteJellies_=whiteJellies;
    redBalls_=redBalls;
    shopInstances_=shopInstances;
    movingEffects_=movingEffects;
    runControllers_=runControllers;
    resultInstance_=resultInstance;
    levelNumbers_=levelNumbers;
#ifndef DOWNWELL_WORLD_ONE_ONLY
    limboShards_=limboShards;
#endif
    configureCompactAreaTitles(areaTitles,areaTitleCount,language);
    shopSpeechText_=shopSpeechText;
    registeredFlash_=registeredFlash;
    controllerRoomSpeed_=controllerRoomSpeed;
    droneBullets_=droneBullets;
    bones_=bones;
#ifndef DOWNWELL_WORLD_ONE_ONLY
    skeletons_=skeletons;
#endif
    blood_=blood;
    currencyInstances_=currencyInstances;
    configureCurrencyStepOrder(currencyOrderCapture,currencyOrderContext,currencyStepEligible);
    configurePhaseBoundary(phaseBoundary,phaseBoundaryContext);
    configureRoomAnimation(roomAnimation,roomAnimationContext);
    configureRegisteredActorEndStep(actorEndStep,actorEndStepContext,actorEndStepOwnsOrdinary);
    configureRoomAlarms(roomAlarms,roomAlarmsContext,roomAlarmsOrderScenery);
    configureResultRoomAlarms(resultRoomAlarms,resultRoomAlarmsContext);
    configureRoomActorDraw(roomActorDraw,roomActorDrawContext,roomActorReadOnlyDraw);
    configureEnemyStepOrder(enemyOrderCapture,enemyOrderContext,enemyOrderRevision);
    configureDebrisStepOrder(debrisOrderCapture,debrisOrderContext);
    nextBulletLifetimeId_=nextBulletIdentity;
    bulletLifecycle_=bulletLifecycle;
    nextEnemyLifetimeId_=nextEnemyIdentity;
    nextGemLifetimeId_=nextGemIdentity;
    // Construction above has no bound player owner. Recreate its lifetime
    // only after restoring the run and the preserved monotonic key sequence.
    playerLifecycle_=playerLifecycle;
    playerInstance_.lifetimeId=0;
    nextPlayerLifetimeId_=nextPlayerIdentity;
    run_.restart(action, records);
    if(!run_.timeFields.restoreEmptyBirthSequence(fieldBirths))run_.effectsSucceeded=false;
    if(!run_.timeFields.bindLifecycle(fieldLifecycle))run_.effectsSucceeded=false;
    if(!run_.sideCameraLockers.restoreEmptyBirthSequence(lockerBirths)||!run_.sideCameraLockers.bindLifecycle(lockerLifecycle))run_.effectsSucceeded=false;
    if(!goalFieldInstances_.restoreEmptyBirthSequence(goalBirths)||!goalFieldInstances_.bind(goalLifecycle))run_.effectsSucceeded=false;
    if(!exitControllers_.restoreEmptyBirthSequence(exitBirths)||!exitControllers_.bind(exitLifecycle))run_.effectsSucceeded=false;
    if(!run_.smokeEffects.restoreEmptyBirthSequence(smokeBirths)||
       !run_.bloodEffects.restoreEmptyBirthSequence(bloodBirths)||
       !run_.flashEffects.restoreEmptyBirthSequence(flashBirths))run_.effectsSucceeded=false;
    if(!run_.damageNumbers.restoreEmptyBirthSequence(numberBirths)||
       !run_.corpseExpiryEffects.restoreEmptyBirthSequence(expiryBirths))run_.effectsSucceeded=false;
    if(!ownedScriptEffects_.restoreEmptyBirthSequence(scriptBirths))run_.effectsSucceeded=false;
    if(!ownedDebrisEffects_.restoreEmptyBirthSequence(debrisBirths))run_.effectsSucceeded=false;
    run_.nextForegroundBirth=foregroundBirth;
    enemyRandom_.setSeed(seed);
    // The temporary owner-free construction prepared a presentation frame.
    // Restore pre-Step camera state before publishing the real room birth.
    cameraMotion_.reset(240,176);
    cameraShakeAlarm_=-1;
    cameraY_=cameraPixelY_=cameraPixelX_=cameraSteadyX_=0;
    ringOrigin_=initialRingOrigin%ringHeight;
    // ResetPlayer: audio_resume_all, audio_stop_all, then the confirm sound.
    // The rebuilt run starts an empty ring and voice model; the backend must
    // drain the old ring before this call.
    run_.resumeAllSounds();
    run_.audio().stopAll();
    run_.soundPlayOL(321,90,false,true,"UI");
    if(playerBirthPending_)return destination;
    if(!birthPlayerOwnership())return downwell::ResultsDestination::none;
    initializeMainCameraFrame();
    return destination;
}

bool GameplayWorld::bindTimeChangeInstances(downwell::NativeTimeChangeRegistration& registry){
    if(timeChangeInstances_||!registry.valid()||registry.size())return false;
    timeChangeInstances_=&registry;return true;
}
bool GameplayWorld::bindTimeShardInstances(downwell::NativeTimeShardRegistration& registry){
    if(timeShardInstances_||!registry.valid()||registry.size())return false;
    timeShardInstances_=&registry;return true;
}
bool GameplayWorld::createTimeShard(downwell::TimeShardEffects<64>& effects,downwell::MotionBinary64 x,
                                   downwell::MotionBinary64 y,bool lowSpec){
    if(!run_.effectsSucceeded)return false;
    if(!timeShardInstances_||!effects.phasesBoundTo(*timeShardInstances_)||
       (timeShardInstances_->size()&&timeShardEffects_!=&effects))return run_.effectsSucceeded=false;
    timeShardEffects_=&effects;
    return run_.effectsSucceeded=effects.create(x,y,lowSpec,enemyRandom_)!=0;
}
bool GameplayWorld::advanceTimeShardRoomAlarm(downwell::InstanceHandle key,unsigned index){
    if(!run_.effectsSucceeded)return false;
    auto* record=timeShardInstances_?timeShardInstances_->schedulerRecord(key):nullptr;
    if(!record||!timeShardEffects_||index>2)return run_.effectsSucceeded=false;
    if(!record->active||record->destroyRequested)return true;
    if(!record->alarms.advanceOne(index))return true;
    return run_.effectsSucceeded=timeShardInstances_->dispatchAlarm(key,*timeShardEffects_,index);
}
bool GameplayWorld::advanceTimeShardRoomAnimation(downwell::InstanceHandle key){
    return run_.effectsSucceeded=run_.effectsSucceeded&&timeShardInstances_&&timeShardEffects_&&
        timeShardInstances_->dispatchAnimation(key,*timeShardEffects_);
}
bool GameplayWorld::retireTimeShardRoomEffect(downwell::InstanceHandle key){
    return run_.effectsSucceeded=run_.effectsSucceeded&&timeShardInstances_&&timeShardEffects_&&
        timeShardInstances_->retireMarked(key,*timeShardEffects_);
}
bool GameplayWorld::collideTimeShardRoomEffect(downwell::InstanceHandle key){
    // Collision 2081 reads only sign(other.xsp/ysp), not engine hspeed/vspeed.
    // The private fixed-point numerators preserve those signs exactly.
    return run_.effectsSucceeded=run_.effectsSucceeded&&timeShardInstances_&&timeShardEffects_&&
        timeShardInstances_->dispatchContact(key,*timeShardEffects_,
            downwell::MotionBinary64::fromInteger(player_.speedXFixed()),
            downwell::MotionBinary64::fromInteger(player_.speedYFifths()),enemyRandom_);
}
bool GameplayWorld::clearRoomTimeShards(){
    if(!run_.effectsSucceeded)return false;
    if(timeShardInstances_&&timeShardInstances_->size()&&(!timeShardEffects_||!timeShardEffects_->clear()))
        return run_.effectsSucceeded=false;
    timeShardEffects_=nullptr;return true;
}
bool GameplayWorld::advanceTimeChangeRoomAlarm(downwell::InstanceHandle key,unsigned index){
    if(!run_.effectsSucceeded)return false;
    auto* record=timeChangeInstances_?timeChangeInstances_->schedulerRecord(key):nullptr;
    if(!record||!timeChangeEffects_||!timeChangeSpeed_||index>1)return run_.effectsSucceeded=false;
    if(!record->active||record->destroyRequested)return true;
    if(!record->alarms.advanceOne(index))return true;
    return run_.effectsSucceeded=timeChangeInstances_->dispatchAlarm(key,*timeChangeEffects_,index,*timeChangeSpeed_);
}
bool GameplayWorld::retireTimeChangeRoomEffect(downwell::InstanceHandle key){
    return run_.effectsSucceeded=run_.effectsSucceeded&&timeChangeInstances_&&timeChangeEffects_&&
        timeChangeInstances_->retireMarked(key,*timeChangeEffects_);
}
bool GameplayWorld::clearRoomTimeChanges(){
    if(!run_.effectsSucceeded)return false;
    if(timeChangeInstances_&&timeChangeInstances_->size()&&
       (!timeChangeEffects_||!timeChangeEffects_->clear()))return run_.effectsSucceeded=false;
    timeChangeEffects_=nullptr;timeChangeSpeed_=nullptr;return true;
}

bool GameplayWorld::retireGameplayRoom() {
    // Retire registered room-local lifetimes at departure, before Result
    // Create. Persistent controllers and run globals deliberately survive.
    // This also handles explicit test/adaptor births made before the next
    // room load; an already retired lifetime must not receive a second callback.
    if(levelNumbers_&&!levelNumbers_->clear())return run_.effectsSucceeded=false;
    compactTitle_={};for(auto& r:compactRewards_)r={};liveRewards_=0;
    for(auto& r:shopSpeech_)r={};shopSpeechLive_=0;
    if(limboShards_&&!limboShards_->clear())return run_.effectsSucceeded=false;
    if(registeredFlash_&&!registeredFlash_->clear())return run_.effectsSucceeded=false;
    if(resultInstance_&&!resultInstance_->clear())return run_.effectsSucceeded=false;
    if(!clearRoomTimeChanges()||!clearRoomTimeShards())return false;
    if(entryDithers_&&!entryDithers_->clear())return run_.effectsSucceeded=false;
    compactEntryLive_=false;
    if(ditherAbove_&&!ditherAbove_->clear())return run_.effectsSucceeded=false;
    if(builderController_&&!builderController_->clear())return run_.effectsSucceeded=false;
    if(playerControllers_&&!playerControllers_->clear())return run_.effectsSucceeded=false;
    if(scattered_&&!scattered_->clear())return run_.effectsSucceeded=false;
    if(spawners_&&!spawners_->clear())return run_.effectsSucceeded=false;
    if(whiteJellies_&&!whiteJellies_->clear())return run_.effectsSucceeded=false;
    if(redBalls_&&!redBalls_->clear())return run_.effectsSucceeded=false;
    if(shopInstances_&&!shopInstances_->clear())return run_.effectsSucceeded=false;
    if(movingEffects_&&!movingEffects_->clear())return run_.effectsSucceeded=false;
    if(droneBullets_&&!droneBullets_->clear())return run_.effectsSucceeded=false;
    if(bones_&&!bones_->clear())return run_.effectsSucceeded=false;
    if(registeredExpiry_&&!registeredExpiry_->clear())return run_.effectsSucceeded=false;
    if(registeredSmoke_&&!registeredSmoke_->clear())return run_.effectsSucceeded=false;
    if(registeredBlasts_&&!registeredBlasts_->clear())return run_.effectsSucceeded=false;
    if(registeredCorpses_&&!registeredCorpses_->clear())return run_.effectsSucceeded=false;
    if(consumptionParticles_&&!consumptionParticles_->clear())return run_.effectsSucceeded=false;
    if(skeletons_&&!skeletons_->clear())return run_.effectsSucceeded=false;
    if(blood_&&!blood_->clear())return run_.effectsSucceeded=false;
    if(currencyInstances_&&!currencyInstances_->clear())return run_.effectsSucceeded=false;
    if(!clearRoomDebris())return false;
    if(!clearRoomScriptEffects())return false;
    if (!run_.effectsSucceeded || !clearEnemyOwnership() || !clearBreakableOwnership() || !retirePlayerOwnership()) return false;
    if(!clearBulletOwnership())return false;
    if(!goalFieldInstances_.clear()){run_.effectsSucceeded=false;return false;}
    if(!exitControllers_.clear()){run_.effectsSucceeded=false;return false;}
    if(terrainInstances_&&!terrainInstances_->clear()){run_.effectsSucceeded=false;return false;}
    roomTerrainLoaded_=false;
    if(nativeTerrainInstances_&&!nativeTerrainInstances_->clear())return run_.effectsSucceeded=false;
    if(!run_.timeFields.clear())return run_.effectsSucceeded=false;
    if(!run_.sideCameraLockers.clear())return run_.effectsSucceeded=false;
    if(!resetCompactScenery())return false;
    resetCompactSpawning();
    water_.reset();
    oxygen_.reset(run_.hardMode);
    aquifer_.reset();
    player_.setWaterContact(false);
    run_.inWater=false;
    enemyCount_=0;
    return true;
}

bool GameplayWorld::checkAquiferWater(PlayerMotion& player,bool dead){
    bool wet;
    int rise;
    if(!water_.playerContact(player.offsetXFixed(),player.offsetYFixed(),player.inWater(),wet,rise))return false;
    if(wet==player.inWater())return true;
    // Enter sets gInWater before the splash and sound. Exit clears it after
    // the sound, so both requests observe the underwater sound environment.
    if(wet)run_.inWater=true;
    water_.splash(player.offsetXFixed(),player.offsetYFixed(),rise,player.speedYFifths(),wet,
                  nextBulletLifetimeId_,enemyRandom_);
    if(wet||!dead)run_.soundPlayOL(wet?307:1,85,false,true,"waterThings");
    player.setWaterContact(wet);
    run_.inWater=wet;
    if(wet&&player.speedYFifths()>640)player.setVerticalSpeedFifths(640);
    return run_.effectsSucceeded;
}

bool GameplayWorld::advanceAquiferOxygenAlarms(){
    using Air=downwell::AquiferOxygen;
    const auto breath=oxygen_.advanceBreath(run_.oxygen,run_.inWater&&!dead()&&!run_.goalStopped);
    if(breath!=Air::Breath::none){
        if(!createAquiferBubble(playerInstance_.x,playerInstance_.y,false))return false;
        if(breath!=Air::Breath::bubble){
            run_.soundPlayOL(breath==Air::Breath::breathe?306:310,80,false,true,"waterThings");
            if(breath==Air::Breath::breathe){
                // random_range(0.7, 1) on the voice just requested.
                const auto pitch=45875+enemyRandom_.randomIntegerSmall(19661);
                run_.setSoundPitch(run_.soundCaller.sndsnd,downwell::AudioLevel::raw(pitch));
            }else if(breath==Air::Breath::urgent)
                run_.setSoundPitch(run_.soundCaller.sndsnd,downwell::AudioLevel::raw(78643));
        }
    }
    // The compact contact pass will retire the last tick of immunity. Alarm 1
    // precedes Alarm 9 in the source, so a remaining 1 no longer shields it.
    const bool immune=run_.playerDamaged||invulnerability_>1;
    if(!oxygen_.advanceDepletion(run_.oxygen,run_.hardMode,run_.inWater,stopped(),immune)||
       dead()||health_<=0)return run_.effectsSucceeded;

    --health_;
    const int x=playerInstance_.x,y=playerInstance_.y;
    const long px=player_.frameStartXFixed(),py=player_.frameStartYFixed();
    if(!run_.contactDamageNumber(px,py,x-240,y-176,240,176)||!playPlayerHurt())
        return run_.effectsSucceeded=false;
    run_.setPlayerHit();
    compactDamageSlowdown();
    invulnerability_=241; // Alarm 1's 240 steps, after this tick's contact pass.
    player_.forceJump(0,-128); // scrFjump(0, 0.5), including recharge.
    run_.startRechargeSounds(player_);
    if(!applyRechargeEffects())return false;
    // Surviving hits create spPlayerDamageSpark at the old player globals.
    return playerDamageSpark();
}

#include "GameplayWorldAquifer.inc"

bool GameplayWorld::stopBeforeNextArea() {
    if (!run_.effectsSucceeded || !run_.levelClearActive || !run_.nextLevelRequested ||
        run_.stage.area < 1 || run_.stage.area > 3 || run_.stage.level != 3) return false;
    if (!retireGameplayRoom()) return false;
    // scrNextLevel advances globals before room_goto. Do not create the
    // next area's builder, player, title instance or audio voice here: those
    // belong to the next room and levelBeginCue, outside the caller's slice.
    return run_.advanceAfterLevelClear();
}

bool GameplayWorld::prepareNextLevel(const downwell::Input& input, unsigned initialRingOrigin) {
    if (!run_.levelClearActive || !run_.nextLevelRequested ||
        run_.stage.level < 1 || run_.stage.level > 3 ||
        run_.stage.area < 1 || run_.stage.area > 3 ||
        (run_.stage.area == 3 && run_.stage.level == 3)) return false;
    if(!retireGameplayRoom())return false;
    if (!run_.advanceAfterLevelClear()) return false;
    // Do not reconstruct this large runtime or copy RunSession onto the task
    // stack: its run globals remain in place while old world ownership retires.
    run_.shops.reset();
    run_.flashEffects.clear();
    run_.smokeEffects.clear();
    run_.bloodEffects.clear();
    run_.clearCorpseExpiry();
    run_.clearDamageNumbers();
    player_.enterRoom(input.fire, 1201 - 176);
    emitter_.reset(run_.upgrades.levels[12] != 0);
    run_.ammoHud.previousShots = run_.ammoHud.previousRecharges = 0;
    currencyAccount_.playerCreated();
    death_ = {};
    invulnerability_ = 0;
    prepareBreakableSlotsForReuse();
    enemyCount_ = breakableCount_ = blocksDestroyed_ = 0;
    bulletSlotEnd_ = gemSlotEnd_ = 0;
    for (unsigned i = 0; i < bulletCapacity; ++i) bullets_[i].active = false;
    for (unsigned i = 0; i < enemyCapacity; ++i) {
        enemies_[i].active = false;
        enemies_[i].identitySlot = 0xffffu;
        enemySlotIndex_[i] = 0;
    }
    for (unsigned i = 0; i < gemCapacity; ++i) gems_[i].active = false;
    generationStep_ = nullptr; generationContext_ = nullptr;
    generationSucceeded_ = true;
    solidResolver_ = nullptr; solidCorners_=nullptr; solidResolverContext_ = nullptr; wallContactResolver_ = nullptr; platformContactResolver_ = nullptr; solidContactResolver_ = nullptr;
    solidCells_ = {};
    segmentResolver_ = nullptr;
    maskResolver_ = nullptr;
    landingResolver_ = nullptr; landingResolverContext_ = nullptr;
    breakableIndexReady_ = false;
    followCamera_ = true;
    cameraMotion_.reset(240, 176);
    cameraShakeAlarm_=-1;
    cameraY_ = cameraPixelY_ = cameraPixelX_ = cameraSteadyX_ = activationY_ = 0;
    ringOrigin_ = initialRingOrigin % ringHeight;
    playerBirthPending_=playerBirthTiming_==PlayerBirthTiming::authoredRoom;
    return playerBirthPending_||birthPlayerOwnership();
}

bool GameplayWorld::gardenSolid(void*,int x,int y){return downwell::GardenGround::solid(x+240,y+176);}
// The garden's wall instances answer contacts and lines as the shaft's
// resolvers do, rather than the point resolver's pixel scans.
bool GameplayWorld::gardenWalls(void*,const downwell::ContactBounds& b,unsigned limit,unsigned& count){
    count=downwell::GardenGround::contacts(b.left,b.right,b.top,b.bottom,limit);return true;
}
bool GameplayWorld::gardenSegment(void*,const downwell::ProjectileSegment& path){
    return downwell::GardenGround::segmentWall(path,-1)>=0;
}
int GameplayWorld::gardenLanding(void*,int x,int minimumY){
    return downwell::GardenGround::landing(x+240,minimumY+176)-176;
}

bool GameplayWorld::enterGardenRoom(int x,int y,int facing,const downwell::CompactGrassRecord* grass,unsigned count){
    if(!run_.effectsSucceeded||gardenRoom_||count>downwell::CompactScenery::grassCapacity||(count&&!grass))
        return run_.effectsSucceeded=false;
    gardenRoom_=gardenNapping_=true;gardenHidden_=false;gardenNapFrame_=0;
    gardenLockerY_=downwell::GardenGround::lockerY*256L;
    // rmMenu's walls reach x -24..439: the rmMain shaft limits do not apply.
    horizontalLimit_=1000;
    player_=PlayerMotion(true,0);
    player_.place(long(x-240)*256,long(y-176)*256);
    player_.face(facing);
    configureSolidResolver(&GameplayWorld::gardenSolid,this,&GameplayWorld::gardenSegment,nullptr,&GameplayWorld::gardenWalls);
    configureLandingResolver(&GameplayWorld::gardenLanding,this);
    generationStep_=nullptr;generationContext_=nullptr;
    scenery_.clear();
    for(unsigned i=0;i<count;++i)scenery_.grass[i]=grass[i];
    scenery_.grassEnd=count;
    // camMain Create at the player (scrSpawnCamera, then roomEndSetter).
    followCamera_=true;
    cameraMotion_.resetFree(x,y,downwell::GardenGround::roomWidth,downwell::GardenGround::roomEnd);
    cameraShakeAlarm_=-1;
    cameraPixelX_=cameraSteadyX_=cameraMotion_.pixelX()-240;
    cameraY_=(cameraMotion_.y-176L*4096)/16;
    cameraPixelY_=cameraMotion_.pixelY()-176;
    presentedPose_={12,0,player_.facing(),player_.offsetXFixed(),player_.offsetYFixed()};
    return publishPlayerPosition(x,y)||(run_.effectsSucceeded=false);
}

bool GameplayWorld::emitGardenTitleSmoke(bool burst,int x,int y){
    if(!run_.effectsSucceeded||!gardenRoom_)return run_.effectsSucceeded=false;
    const auto emit=[&](downwell::Fixed16 px,downwell::Fixed16 py,int sprite,downwell::Fixed16 image,downwell::Fixed16 speed){
        downwell::RunnerImageValue rate;
        if(!rate.assignQ16(image.v))return run_.effectsSucceeded=false;
        return compactEffects_.spawnMoving(px,py,sprite,rate,downwell::Fixed16::fromInteger(90),speed)||
            (run_.effectsSucceeded=false);
    };
    const auto px=downwell::Fixed16::fromInteger(x),py=downwell::Fixed16::fromInteger(y);
    return burst?downwell::TitleSmoke::burst(enemyRandom_,px,py,emit):
        downwell::TitleSmoke::rise(enemyRandom_,px,py,emit);
}
bool GameplayWorld::wakeGardenPlayer(bool fireHeld){
    if(!run_.effectsSucceeded||!gardenRoom_||!gardenNapping_)return run_.effectsSucceeded=false;
    gardenNapping_=false;
    const long x=player_.offsetXFixed(),y=player_.offsetYFixed();
    const int facing=player_.facing();
    player_=PlayerMotion(true,0);
    player_.place(x,y);
    player_.face(facing);
    player_.initializeEntryInput(fireHeld);
    configureSolidResolver(&GameplayWorld::gardenSolid,this,&GameplayWorld::gardenSegment,nullptr,&GameplayWorld::gardenWalls);
    configureLandingResolver(&GameplayWorld::gardenLanding,this);
    run_.soundLand(enemyRandom_,playerFloorMaterial(),dead());
    // ...and instance_create(xx, yy, objJumpSmallerFx) with emitTo 0: the
    // puff and its mirrored copy where the player slept.
    const auto px=downwell::Fixed16::fromInteger(240+int(downwell::roundGameMakerQ8(x)));
    const auto py=downwell::Fixed16::fromInteger(176+int(downwell::roundGameMakerQ8(y)));
    if(!compactCosmeticEffect(px,py,94,half,0)||!compactCosmeticEffect(px,py,62094,half,0))return false;
    return run_.effectsSucceeded;
}

// soundBullet(thatWall) for a garden line: the floor's objWall_n (foliage)
// precede the objInvisWall (rock) in rmMenu's instance order.
int GameplayWorld::gardenWallMaterial(const downwell::ProjectileSegment& path)const{
    return downwell::GardenGround::segmentWall(path,downwell::GardenGround::foliage)>=0?2:3;
}

// objGrass Step (313, after Torch 296): laid down once objHp <= 0.
bool GameplayWorld::stepGardenGrass(){
    for(unsigned i=0;i<scenery_.grassEnd;++i){auto& r=scenery_.grass[i];
        if(r.live&&r.birth!=tick_)r.step();}
    return true;
}

GameplayWorld::GameplayWorld(unsigned initialRingOrigin,
                                   bool startsGrounded,
                                   int landingOffset,
                                   bool followCamera, const EnemyLifecycleBinding& enemyLifecycle,
                                   const BreakableLifecycleBinding& breakableLifecycle,
                                   const PlayerLifecycleBinding& playerLifecycle,
                                   downwell::GameplayTerrainInstances* terrainInstances,
                                   const downwell::RoomPack* entryRooms,PlayerBirthTiming playerBirthTiming)
    : enemyLifecycle_(enemyLifecycle), breakableLifecycle_(breakableLifecycle), playerLifecycle_(playerLifecycle),
#ifndef DOWNWELL_WORLD_ONE_ONLY
      terrainInstances_(terrainInstances),
#endif
      player_(startsGrounded, landingOffset), tick_(0),
      ringOrigin_(initialRingOrigin % ringHeight),
      followCamera_(followCamera), cameraY_(0), cameraPixelY_(0),
      cameraPixelX_(0), cameraSteadyX_(0), activationY_(0),
      enemyCount_(0), enemyRandom_(2),
      health_(4), invulnerability_(0),
      solidResolver_(0),
      solidResolverContext_(0),
      breakableCount_(0), blocksDestroyed_(0), checkpoint_(0)
{
    unsigned index;
    run_.reset();
#ifdef DOWNWELL_WORLD_ONE_ONLY
    // The shipping world holds no reference terrain store.
    if(terrainInstances)run_.effectsSucceeded=false;
#endif
    enemyRandom_.prepareLookahead(randomLookahead_);
    entryRooms_=entryRooms;
    playerBirthTiming_=playerBirthTiming;
    playerBirthPending_=playerBirthTiming==PlayerBirthTiming::authoredRoom;
    if(playerBirthPending_&&!entryRooms_){run_.effectsSucceeded=false;return;}
    // The selected runner copies serialized views before instance events.
    // This adapter enters rmMain; following the camera is a separate phase.
    if(entryRooms_&&!roomEntryViews_.load(*entryRooms_,11)){
        run_.effectsSucceeded=false;return;
    }
    run_.stage.advance(1); // This runtime starts at the confirmed scrNextLevel(1) entry.
    currencyAccount_.playerCreated();
    for (index = 0; index < bulletCapacity; ++index) {
        bullets_[index].x = 0;
        bullets_[index].y = 0;
        bullets_[index].active = false;
    }
    for (index = 0; index < enemyCapacity; ++index) {
        enemies_[index].objectId = -1;
        enemies_[index].spriteId = -1;
        enemies_[index].x = 0;
        enemies_[index].y = 0;
        enemies_[index].health = 0;
        enemies_[index].reward = 0;
        enemies_[index].facing = 1;
        enemies_[index].preciseX = 0;
        enemies_[index].preciseY = 0;
        enemies_[index].speedX = 0;
        enemies_[index].speedY = 0;
        enemies_[index].gravityRemainder = 0;
        enemies_[index].gravityPositionRemainder = 0;
        enemies_[index].motionState = 0;
        enemies_[index].auxiliaryState = 0;
        enemies_[index].alarm0 = -1;
        enemies_[index].alarm1 = -1;
        enemies_[index].direction = 0;
        enemies_[index].moveSpeed = 0;
        enemies_[index].imagePhase = 0;
        enemies_[index].imageSpeed = 0;
        enemies_[index].imageRemainder = 0;
        enemies_[index].imageFrame = 0;
        enemies_[index].active = false;
        enemies_[index].awake = false;
        enemies_[index].grounded = false;
        enemies_[index].frogLanded = true;
        enemies_[index].activationPending = false;
    }
    for (index = 0; index < gemCapacity; ++index) {
        gems_[index].x = 0;
        gems_[index].y = 0;
        gems_[index].amount = 0;
        gems_[index].age = 0;
        gems_[index].preciseX = 0;
        gems_[index].preciseY = 0;
        gems_[index].speedX = 0;
        gems_[index].speedY = 0;
        gems_[index].large = false;
        gems_[index].attracted = false;
        gems_[index].active = false;
    }
    if(!playerBirthPending_&&birthPlayerOwnership())initializeMainCameraFrame();
}

void GameplayWorld::initializeMainCameraFrame(){
    if(followCamera_){
        // Compatibility entry snapshot includes camMain's first ordinary Step,
        // but creation callbacks must observe the preceding, unadvanced state.
        cameraMotion_.step(240 * 256L,176 * 256L);
        cameraY_=(cameraMotion_.y-176L*4096)/16;
        cameraPixelY_=cameraMotion_.pixelY()-176;
        ringOrigin_=(ringOrigin_+(unsigned)cameraPixelY_)%ringHeight;
    }
    boneViewLeft_=160+cameraPixelX_;
    boneViewTopQ8_=34L*256+viewCameraYQ8();
}

bool GameplayWorld::birthPlayerOwnership() {
    if(!run_.effectsSucceeded||!nextPlayerLifetimeId_) {
        run_.effectsSucceeded=false;return false;
    }
    std::uint32_t sourceId=0;
    if(entryRooms_){
        downwell::PackedRoom room;
        if(!entryRooms_->findRoom(11,room))return run_.effectsSucceeded=false;
        for(unsigned i=0;i<room.instanceCount;++i){
            downwell::PackedRoomInstance instance;
            if(!entryRooms_->roomInstance(room,i,instance))return run_.effectsSucceeded=false;
            if(instance.objectId!=35)continue;
            if(sourceId||!instance.instanceId)return run_.effectsSucceeded=false;
            sourceId=instance.instanceId;
        }
        if(!sourceId)return run_.effectsSucceeded=false;
    }
    playerInstance_={240+int(downwell::roundGameMakerQ8(player_.offsetXFixed())),
                     176+int(downwell::roundGameMakerQ8(player_.offsetYFixed())),
                     true,nextPlayerLifetimeId_++};
    // Authored room identity precedes the birth callback. This does not
    // allocate a dynamic ID or stand in for the remaining room Create order.
    playerInstance_.sourceInstanceId=sourceId;
    playerChildrenStarted_=false;
    depthMeterY_=playerInstance_.y;
    if(!playerLifecycle_.birth(playerHandle(),playerInstance_)) {
        run_.effectsSucceeded=false;return false;
    }
    run_.playerCreated();
    oxygen_.reset(run_.hardMode);
    resetCompactAfterImages(playerInstance_.x,playerInstance_.y);
    return createCompactCompanions(playerInstance_.x,playerInstance_.y);
}

bool GameplayWorld::retirePlayerOwnership() {
    if(!playerInstance_.lifetimeId)return true;
    if(!playerLifecycle_.retire(playerHandle(),playerInstance_)) {
        run_.effectsSucceeded=false;return false;
    }
    playerInstance_.lifetimeId=0;playerInstance_.active=false;return true;
}

bool GameplayWorld::publishPlayerPosition(int x,int y) {
    if(!playerInstance_.lifetimeId||!playerLifecycle_.integerPosition(playerHandle(),playerInstance_,x,y)) {
        run_.effectsSucceeded=false;return false;
    }
    playerInstance_.x=x;playerInstance_.y=y;return true;
}

void GameplayWorld::spawnReward(const EnemyState& enemy, bool attracted)
{
    (void)spawnCompactCurrency(enemy.reward,enemy.x,enemy.y,attracted);
}

unsigned GameplayWorld::gemCount() const
{
    unsigned count = 0;
    for (unsigned index = 0; index < gemSlotEnd_; ++index)
        if (gems_[index].active)
            ++count;
    return count;
}

const GameplayWorld::GemState&
GameplayWorld::gemAt(unsigned index) const
{
    return gems_[index < gemCapacity ? index : 0];
}

bool GameplayWorld::publishOwnedEnemyTransform(const EnemyState& enemy,downwell::RunnerTransformField field,int value) {
    if(enemyLifecycle_.integerTransform({enemy.identitySlot,enemy.lifetimeId},enemy,field,value,
                                        {0x3f800000u},0xffffffu))return true;
    run_.effectsSucceeded=false;return false;
}

bool GameplayWorld::publishEnemySprite(EnemyState& enemy,int sprite) {
    // The owner then holds the record's sprite: an unchanged one plans no change.
    if(enemyLifecycle_.recordOwnsAppearance()&&sprite==enemy.spriteId)return true;
    if(!enemyLifecycle_.sprite({enemy.identitySlot,enemy.lifetimeId},enemy,sprite)){
        run_.effectsSucceeded=false;return false;
    }
    enemy.spriteId=sprite;return true;
}

bool GameplayWorld::publishOwnedEnemyImage(const EnemyState& enemy,unsigned phase) {
    if(enemyLifecycle_.phaseIndex({enemy.identitySlot,enemy.lifetimeId},enemy,phase))return true;
    run_.effectsSucceeded=false;return false;
}

bool GameplayWorld::publishEnemyActivation(const EnemyState& enemy, bool active) {
    if (enemyLifecycle_.activation({enemy.identitySlot,enemy.lifetimeId},enemy,active)) return true;
    run_.effectsSucceeded=false;
    return false;
}

bool GameplayWorld::retireEnemyOwnership(EnemyState& enemy) {
    releaseSteering(enemy);
    if (enemy.identitySlot>=enemyCapacity) return true;
    if (!enemyLifecycle_.retire({enemy.identitySlot,enemy.lifetimeId},enemy)) {
        run_.effectsSucceeded=false;
        return false;
    }
    enemySlotIndex_[enemy.identitySlot]=0;
    enemy.identitySlot=0xffffu;
    return true;
}

bool GameplayWorld::clearEnemyOwnership() {
    for(unsigned i=0;i<enemyCount_;++i)
        if(!retireEnemyOwnership(enemies_[i])) return false;
    return true;
}

bool GameplayWorld::retireBulletOwnership(BulletState& bullet){
    if(bullet.identitySlot>=bulletCapacity)return true;
    if(!bulletLifecycle_.retire({bullet.identitySlot,bullet.lifetimeId},bullet))return run_.effectsSucceeded=false;
    bulletIdentitySlots_[bullet.identitySlot]=false;
    bullet.identitySlot=0xffffu;bullet.active=false;return true;
}
bool GameplayWorld::clearBulletOwnership(){
    for(unsigned i=0;i<bulletSlotEnd_;++i)if(!retireBulletOwnership(bullets_[i]))return false;
    return true;
}
bool GameplayWorld::retireMarkedBullet(downwell::InstanceHandle h){
    auto* bullet=const_cast<BulletState*>(resolveBulletLifetime(h));
    if(!run_.effectsSucceeded||!bullet||!bullet->destroyRequested)return run_.effectsSucceeded=false;
    return retireBulletOwnership(*bullet);
}
bool GameplayWorld::markBulletDestroyed(downwell::InstanceHandle h){
    auto* bullet=const_cast<BulletState*>(resolveBulletLifetime(h));
    if(!run_.effectsSucceeded||!bullet)return run_.effectsSucceeded=false;
    if(bullet->destroyRequested)return true;
    if(!bulletLifecycle_.markDestroyed(h,*bullet))return run_.effectsSucceeded=false;
    bullet->destroyRequested=true;bullet->active=false;return true;
}
bool GameplayWorld::publishBulletCollisionPosition(downwell::InstanceHandle h,
    downwell::RunnerImageValue x,downwell::RunnerImageValue y){
    const auto* bullet=resolveBulletLifetime(h);
    if(!run_.effectsSucceeded||!bullet||!downwell::RunnerSpatialSplit::valid(x)||
       !downwell::RunnerSpatialSplit::valid(y)||!bulletLifecycle_.publishedPosition(h,*bullet,x,y))
        return run_.effectsSucceeded=false;
    // Source setters may run after birth but before the first Step admits
    // source motion. Keep their absolute binary32 values even in that window.
    auto* current=const_cast<BulletState*>(resolveBulletLifetime(h));if(!current)return run_.effectsSucceeded=false;
    current->sourceMotion.x=x;current->sourceMotion.y=y;
    if(current->sourceOwned){
        std::int32_t px,py;
        if(!x.roundPixel(px)||!y.roundPixel(py))return run_.effectsSucceeded=false;
        current->x=px-240;current->y=py-176;
    }
    return true;
}
bool GameplayWorld::publishBulletAngle(downwell::InstanceHandle h,downwell::RunnerImageValue angle){
    const auto* bullet=resolveBulletLifetime(h);
    if(!run_.effectsSucceeded||!bullet||!downwell::RunnerSpatialSplit::valid(angle)||
       !bulletLifecycle_.transform(h,*bullet,downwell::RunnerTransformField::angle,angle,{0x3f800000u},0xffffffu))
        return run_.effectsSucceeded=false;
    return true;
}

bool GameplayWorld::configureEnemy(unsigned index, int objectId,
                                      int spriteId, int x, int y,
                                      int speedX, int speedY,
                                      int health, int reward,
                                      int motionState, int auxiliaryState,
                                      int alarm0, int alarm1,
                                      int direction, int moveSpeed,
                                      bool active, bool grounded, bool awake,std::uint32_t sourceId,int maskId)
{
    if (index >= enemyCapacity || !run_.effectsSucceeded)
        return false;
    if(sourceId>0x7fffffffu)return run_.effectsSucceeded=false;
    for(unsigned i=0;sourceId&&i<enemyCount_;++i)
        if(i!=index&&enemies_[i].lifetimeId&&enemies_[i].sourceId==sourceId)return run_.effectsSucceeded=false;
    if (!nextEnemyLifetimeId_) {
        run_.effectsSucceeded = false;
        return false;
    }
    EnemyState& enemy = enemies_[index];
    unsigned slot=enemy.identitySlot;
    if(index<enemyCount_ && !retireEnemyOwnership(enemy))return false;
    if(index>=enemyCount_ || slot>=enemyCapacity){
        slot=0;
        while(slot<enemyCapacity&&enemySlotIndex_[slot])++slot;
    }
    if(slot==enemyCapacity){run_.effectsSucceeded=false;return false;}
    enemySlotIndex_[slot]=static_cast<unsigned short>(index+1);
    enemy.identitySlot=static_cast<unsigned short>(slot);
    enemy.lifetimeId = nextEnemyLifetimeId_++;
    enemy.sourceId = sourceId;
    enemy.objectId = objectId;
    enemy.spriteId = spriteId;
    enemy.maskId=maskId;
    enemy.x = x;
    enemy.y = y;
    enemy.health = health;
    enemy.reward = reward;
    enemy.facing = speedX < 0 ? -1 : 1;
    enemy.preciseX = (long)x * 256L;
    enemy.frogHorizontal.position = (long)x * 65536L;
    enemy.frogHorizontal.velocity = (long)speedX * 256L;
    enemy.frogHit = {};
    enemy.crawler.initialize(x, y);
    enemy.crawler.latched = grounded;
    enemy.snail.initialize(x, y, speedY >= 0);
    enemy.snailHit = {};
    enemy.batHit = {};
    enemy.batDirectionFraction = 0;
    enemy.batActivity = {};
    enemy.walker.initialize(x, y, speedX * 5L, speedY * 5L, grounded);
    enemy.preciseY = (long)y * 256L;
    enemy.speedX = speedX;
    enemy.speedY = speedY;
    enemy.gravityRemainder = 0;
    enemy.gravityPositionRemainder = 0;
    enemy.motionState = motionState;
    enemy.auxiliaryState = auxiliaryState;
    enemy.alarm0 = alarm0;
    enemy.alarm1 = alarm1;
    enemy.alarm2 = -1;
    enemy.alarm3 = -1;
    enemy.hitStun = false;
    enemy.direction = direction;
    enemy.moveSpeed = moveSpeed;
    enemy.imagePhase = 0;
    enemy.imageRemainder = 0;
    enemy.imageSpeed = downwell::enemyCreateProfile(objectId).animationRate;
    enemy.imageFrame = 0;
    enemy.active = active;
    enemy.activatedTick = tick_;
    enemy.destroyRequested = false;
    enemy.takenImpactDamage = 0;
    enemy.awake = awake;
    enemy.grounded = grounded;
    enemy.frogLanded = true;
    enemy.frogPresentation = {};
    enemy.activationPending = !active;
    if (enemyCount_ <= index)
        enemyCount_ = index + 1;
    if(!enemyLifecycle_.birth({enemy.identitySlot,enemy.lifetimeId},enemy)) {
        run_.effectsSucceeded=false;
        return false;
    }
    return true;
}

const GameplayWorld::EnemyState&
GameplayWorld::enemyAt(unsigned index) const
{
    return enemies_[index < enemyCount_ ? index : 0];
}

unsigned GameplayWorld::bulletCount() const
{
    unsigned count = 0;
    unsigned index;
    for (index = 0; index < bulletSlotEnd_; ++index)
        if (bullets_[index].active)
            ++count;
    return count;
}

const GameplayWorld::BulletState&
GameplayWorld::bulletAt(unsigned index) const
{
    return bullets_[index < bulletCapacity ? index : 0];
}

int GameplayWorld::bulletX() const
{
    unsigned index;
    for (index = 0; index < bulletSlotEnd_; ++index)
        if (bullets_[index].active)
            return bullets_[index].x;
    return 0;
}

int GameplayWorld::bulletY() const
{
    unsigned index;
    for (index = 0; index < bulletSlotEnd_; ++index)
        if (bullets_[index].active)
            return bullets_[index].y;
    return 0;
}

// W3.14: Laser Sight's ray, tested against only the breakables and enemies
// inside the box of its tested segments (LaserSightRay::testedBounds), found
// once per ray. Each of its about 40 steps used to walk every breakable and
// enemy (8.4 ms an update on upgrade-12-v17); the walls, shop walls and
// terrain queries are unchanged, so the endpoint is the same.
// traceLaserSightReference keeps the per-step scan as the oracle
// (AmigaSceneRuntimeTest compares them at every beam).
downwell::LaserSightRay GameplayWorld::traceLaserSight(
    downwell::LaserSightRay::Coordinate x, downwell::LaserSightRay::Coordinate y,
    downwell::LaserSightRay::Coordinate bottom, std::uint32_t speedTurns,
    std::uint32_t aimTurns) const {
    using downwell::ProjectileSegment;
    using Ray = downwell::LaserSightRay;
    struct Box { int left, right, top, bottom; };
    constexpr unsigned candidateCapacity = 32;
    Box blocks[candidateCapacity], foes[candidateCapacity], shopWalls[candidateCapacity];
    unsigned blockCount = 0, foeCount = 0, shopWallCount = 0;
    auto box = Ray::testedBounds(x, y, bottom, speedTurns, aimTurns);
    // A3.4: shop solids are in room coordinates; keep those inside the box
    // once, instead of visiting every shop's solids at each step.
    bool shopOverflow = false;
    run_.shops.visitPlayerSolids([&](const downwell::ShopWorld::Rectangle& r) {
        if (r.left > box.right || r.right + 1 <= box.left || r.top > box.bottom || r.bottom + 1 <= box.top) return;
        if (shopWallCount == candidateCapacity) { shopOverflow = true; return; }
        shopWalls[shopWallCount++] = {r.left, r.right + 1, r.top, r.bottom + 1};
    });
    if (shopOverflow) return traceLaserSightReference(x, y, bottom, speedTurns, aimTurns);
    // Local coordinates, as the queries below use.
    box.left -= 240; box.right -= 240; box.top -= 176; box.bottom -= 176;
    const auto near = [&](int left, int right, int top, int bottom) {
        return left <= box.right && right > box.left && top <= box.bottom && bottom > box.top;
    };
    for (unsigned i = 0; i < breakableCount_; ++i) {
        const auto& block = breakables_[i];
        if (!block.active || block.destroyRequested ||
            !near(block.x-8, block.x+8, block.y-8, block.y+8)) continue;
        if (blockCount == candidateCapacity) return traceLaserSightReference(x, y, bottom, speedTurns, aimTurns);
        blocks[blockCount++] = {block.x-8, block.x+8, block.y-8, block.y+8};
    }
    for (unsigned i = 0; i < enemyCount_; ++i) {
        const auto& enemy = enemies_[i];
        if (!enemy.active) continue;
        const auto b = downwell::contactWorldBounds({enemy.x*256L, enemy.y*256L,
            enemy.objectId == 117 ? enemy.motionState : enemy.facing,
            enemy.imageScaleY(), downwell::enemyContactMask(enemy.objectId, enemy.spriteId,enemy.maskId)});
        if (!near(b.left, b.right, b.top, b.bottom)) continue;
        if (foeCount == candidateCapacity) return traceLaserSightReference(x, y, bottom, speedTurns, aimTurns);
        foes[foeCount++] = {b.left, b.right, b.top, b.bottom};
    }
    const auto local = [](const ProjectileSegment& path) {
        auto px = path.x, py = path.y;
        px.pixel -= 240; py.pixel -= 176;
        return ProjectileSegment(px, py, path.dx, path.dy);
    };
    return Ray::trace(x, y, bottom, speedTurns,
        [&](const ProjectileSegment& roomPath) {
            for (unsigned i = 0; i < shopWallCount; ++i)
                if (roomPath.intersects(shopWalls[i].left, shopWalls[i].right, shopWalls[i].top, shopWalls[i].bottom))
                    return true;
            const auto path = local(roomPath);
            for (unsigned i = 0; i < blockCount; ++i)
                if (path.intersects(blocks[i].left, blocks[i].right, blocks[i].top, blocks[i].bottom)) return true;
            if (segmentResolver_) return segmentResolver_(solidResolverContext_, path);
            if (!solidResolver_) return false;
            const int left = path.x.pixel < path.endX.pixel ? path.x.pixel : path.endX.pixel;
            const int right = path.x.pixel > path.endX.pixel ? path.x.pixel : path.endX.pixel;
            const int top = path.y.pixel < path.endY.pixel ? path.y.pixel : path.endY.pixel;
            const int bottom = path.y.pixel > path.endY.pixel ? path.y.pixel : path.endY.pixel;
            for (int py = top; py <= bottom; ++py) for (int px = left; px <= right; ++px)
                if (solidResolver_(solidResolverContext_, px, py) && path.intersects(px,px+1,py,py+1))
                    return true;
            return false;
        }, [&](const ProjectileSegment& roomPath) {
            const auto path = local(roomPath);
            for (unsigned i = 0; i < foeCount; ++i)
                if (path.intersects(foes[i].left, foes[i].right, foes[i].top, foes[i].bottom)) return true;
            return false;
        }, aimTurns);
}

downwell::LaserSightRay GameplayWorld::traceLaserSightReference(
    downwell::LaserSightRay::Coordinate x, downwell::LaserSightRay::Coordinate y,
    downwell::LaserSightRay::Coordinate bottom, std::uint32_t speedTurns,
    std::uint32_t aimTurns) const {
    using downwell::ProjectileSegment;
    const auto local = [](const ProjectileSegment& path) {
        auto x = path.x, y = path.y;
        x.pixel -= 240; y.pixel -= 176;
        return ProjectileSegment(x, y, path.dx, path.dy);
    };
    return downwell::LaserSightRay::trace(x, y, bottom, speedTurns,
        [&](const ProjectileSegment& roomPath) {
            if (run_.shops.rayWallIntersects(roomPath)) return true;
            const auto path = local(roomPath);
            for (unsigned i = 0; i < breakableCount_; ++i) {
                const auto& block = breakables_[i];
                if (block.active && !block.destroyRequested && path.intersects(block.x-8, block.x+8, block.y-8, block.y+8))
                    return true;
            }
            if (segmentResolver_) return segmentResolver_(solidResolverContext_, path);
            if (!solidResolver_) return false;
            const int left = path.x.pixel < path.endX.pixel ? path.x.pixel : path.endX.pixel;
            const int right = path.x.pixel > path.endX.pixel ? path.x.pixel : path.endX.pixel;
            const int top = path.y.pixel < path.endY.pixel ? path.y.pixel : path.endY.pixel;
            const int bottom = path.y.pixel > path.endY.pixel ? path.y.pixel : path.endY.pixel;
            for (int y = top; y <= bottom; ++y) for (int x = left; x <= right; ++x)
                if (solidResolver_(solidResolverContext_, x, y) && path.intersects(x,x+1,y,y+1))
                    return true;
            return false;
        }, [&](const ProjectileSegment& roomPath) {
            const auto path = local(roomPath);
            for (unsigned i = 0; i < enemyCount_; ++i) {
                const auto& enemy = enemies_[i];
                if (!enemy.active) continue;
                const downwell::ContactActor contact{enemy.x*256L, enemy.y*256L,
                    enemy.objectId == 117 ? enemy.motionState : enemy.facing,
                    enemy.imageScaleY(), downwell::enemyContactMask(enemy.objectId, enemy.spriteId,enemy.maskId)};
                if (path.intersects(contact)) return true;
            }
            return false;
        }, aimTurns);
}

void GameplayWorld::configureBreakables(const int* x, const int* y,
                                            unsigned count)
{
    if(!run_.effectsSucceeded)return;
    if (x == 0 || y == 0)
        return;
    if (count > breakableCapacity) {run_.effectsSucceeded=false;return;}
    if(!clearBreakableOwnership())return;
    prepareBreakableSlotsForReuse();
    breakableCount_ = 0;
    breakableIndexReady_ = true;
    for (auto& cell : breakableIndex_) cell = 0;
    blocksDestroyed_ = 0;
    if(!appendBreakables(x, y, count))run_.effectsSucceeded=false;
}

bool GameplayWorld::retireBreakable(unsigned index) {
    auto& box=breakables_[index];
    if(!box.lifetimeId)return true;
    if(!breakableLifecycle_.retire({index,box.lifetimeId},box)) {
        run_.effectsSucceeded=false;return false;
    }
    box.lifetimeId=0;box.active=false;return true;
}

bool GameplayWorld::markEnemyDestroyed(downwell::InstanceHandle handle) {
    auto* enemy=const_cast<EnemyState*>(resolveEnemyLifetime(handle));
    if(!run_.effectsSucceeded||!enemy){run_.effectsSucceeded=false;return false;}
    if(enemy->destroyRequested)return true;
    if(!enemyLifecycle_.markDestroyed(handle,*enemy)){run_.effectsSucceeded=false;return false;}
    enemy->destroyRequested=true;return true;
}

bool GameplayWorld::markBreakableDestroyed(downwell::InstanceHandle handle) {
    auto* box=const_cast<Breakable*>(findBreakable(handle));
    if(!run_.effectsSucceeded||!box){run_.effectsSucceeded=false;return false;}
    if(box->destroyRequested)return true;
    if(breakableLifecycle_.hasOwner()&&!breakableLifecycle_.markDestroyed(handle,*box)){run_.effectsSucceeded=false;return false;}
    box->destroyRequested=true;return true;
}

bool GameplayWorld::retireMarkedEnemy(downwell::InstanceHandle handle) {
    auto* enemy=const_cast<EnemyState*>(resolveEnemyLifetime(handle));
    if(!run_.effectsSucceeded||!enemy||!enemy->destroyRequested){run_.effectsSucceeded=false;return false;}
    const unsigned index=unsigned(enemy-enemies_);
    if(!retireEnemyOwnership(*enemy))return false;
    for(unsigned next=index+1;next<enemyCount_;++next){
        enemies_[next-1]=enemies_[next];
        if(enemies_[next-1].identitySlot<enemyCapacity)
            enemySlotIndex_[enemies_[next-1].identitySlot]=static_cast<unsigned short>(next);
    }
    --enemyCount_;
    enemies_[enemyCount_].identitySlot=0xffffu;
    enemies_[enemyCount_].lifetimeId=0;
    enemies_[enemyCount_].active=false;
    return true;
}

bool GameplayWorld::retireMarkedBreakable(downwell::InstanceHandle handle) {
    const auto* box=findBreakable(handle);
    if(!run_.effectsSucceeded||!box||!box->destroyRequested){run_.effectsSucceeded=false;return false;}
    return retireBreakable(handle.slot);
}

bool GameplayWorld::clearBreakableOwnership() {
    for(unsigned i=0;i<breakableCount_;++i)
        if(!retireBreakable(i))return false;
    return true;
}

void GameplayWorld::prepareBreakableSlotsForReuse(){
    for(unsigned i=0;i<breakableCount_;++i)boxRewards_[i]={};
    // Append-only slots are constructed once before gameplay. Reused slots
    // are reset here, at the room/configuration boundary after retirement,
    // never in a live generation burst. Individual retirement keeps its
    // observable dead record intact until that boundary.
    static const Breakable initial{0,0,false,0};
    for(unsigned i=0;i<breakableCount_;++i)breakables_[i]=initial;
}

bool GameplayWorld::appendBreakables(const int* x, const int* y, unsigned count,
    const downwell::CompactBoxState* creation,const std::uint32_t* sourceIds)
{
    if(!run_.effectsSucceeded)return false;
    if (count > breakableCapacity - breakableCount_ || (count && (!x || !y)))
        return false;
    if(count&&(!nextBreakableLifetimeId_||count-1>0xffffffffu-nextBreakableLifetimeId_))return false;
    if(sourceIds)for(unsigned i=0;i<count;++i){
        if(!sourceIds[i]||sourceIds[i]>0x7fffffffu)return run_.effectsSucceeded=false;
        for(unsigned j=0;j<i;++j)if(sourceIds[j]==sourceIds[i])return run_.effectsSucceeded=false;
        for(unsigned j=0;j<breakableCount_;++j)
            if(breakables_[j].lifetimeId&&breakables_[j].sourceId==sourceIds[i])return run_.effectsSucceeded=false;
    }
    for (unsigned source = 0; source < count; ++source) {
        const unsigned index = breakableCount_++;
        breakables_[index].sourceId=sourceIds?sourceIds[source]:0;
        // The unused pool slot already holds default script state. Only
        // actual Create inputs and its new identity are live work.
        auto& record=breakables_[index];
        record.x=x[source];record.y=y[source];record.active=true;
        if(creation)record.state=creation[source];
        observeBoxHealth(record);
        record.lifetimeId=nextBreakableLifetimeId_++;
        auto* allocation=breakableLifecycle_.nativeAllocation();
        if(!(allocation?allocation->publish(record.nativeRegistration,index):
             breakableLifecycle_.birth({index,record.lifetimeId},record))) {
            run_.effectsSucceeded=false;return false;
        }
        if ((x[source] & 15) || (y[source] & 15) || x[source] < -breakableIndexLeft ||
            x[source] >= breakableIndexLeft || y[source] < 0 || y[source] >= 8192) {
            breakableIndexReady_ = false;
        } else if (breakableIndexReady_) {
            auto& cell = breakableIndex_[(y[source] >> 4) * breakableIndexColumns + ((x[source] + breakableIndexLeft) >> 4)];
            if (cell) breakableIndexReady_ = false;
            cell = index + 1;
        }
    }
    return true;
}

bool GameplayWorld::appendGeneratedBreakable(int x,int y,const downwell::GeneratedBreakableCreate& creation,
    std::uint32_t sourceId){
    if(auto* allocation=breakableLifecycle_.nativeAllocation()){
        if(!run_.effectsSucceeded||breakableCount_==breakableCapacity||!nextBreakableLifetimeId_)return false;
        if(sourceId){
            if(sourceId>0x7fffffffu)return run_.effectsSucceeded=false;
            for(unsigned i=0;i<breakableCount_;++i)
                if(breakables_[i].lifetimeId&&breakables_[i].sourceId==sourceId)return run_.effectsSucceeded=false;
        }
        const unsigned index=breakableCount_++;
        auto& record=breakables_[index];
        record.x=x;record.y=y;record.active=true;
        record.sourceId=sourceId;
        record.state.breakSound=static_cast<unsigned short>(creation.sound);
        record.state.haveGem=static_cast<unsigned char>(creation.gems);
        record.lifetimeId=nextBreakableLifetimeId_++;
        if(!allocation->publish(record.nativeRegistration,index)){
            run_.effectsSucceeded=false;return false;
        }
        if((x&15)||(y&15)||x < -breakableIndexLeft||x>=breakableIndexLeft||y<0||y>=8192)breakableIndexReady_=false;
        else if(breakableIndexReady_){
            auto& cell=breakableIndex_[(y>>4)*breakableIndexColumns+((x+breakableIndexLeft)>>4)];
            if(cell)breakableIndexReady_=false;
            cell=index+1;
        }
        return true;
    }
    // The retained family's bindings may read the builder; the native
    // allocation above runs no observer.
    publishPendingBuilderPosition();
    downwell::CompactBoxState state;
    state.breakSound=static_cast<unsigned short>(creation.sound);
    state.haveGem=static_cast<unsigned char>(creation.gems);
    return appendBreakables(&x,&y,1,&state,sourceId?&sourceId:nullptr);
}

bool GameplayWorld::breakableActiveAt(int x, int y) const
{
    if (breakableIndexReady_) {
        const int index = indexedBreakable(x, y);
        return index >= 0 && breakables_[index].x == x && breakables_[index].y == y &&
               breakables_[index].active&&!breakables_[index].destroyRequested;
    }
    DW_PROFILE_COUNT(counterBreakableFallback);
    unsigned index;
    for (index = 0; index < breakableCount_; ++index)
        if (breakables_[index].x == x && breakables_[index].y == y)
            return breakables_[index].active&&!breakables_[index].destroyRequested;
    return false;
}

int GameplayWorld::indexedBreakable(int x, int y) const {
    x += breakableIndexLeft + 8;
    y += 8;
    if (x < 0 || x >= 2 * breakableIndexLeft || y < 0 || y >= 8192) return -1;
    return (int)breakableIndex_[(y >> 4) * breakableIndexColumns + (x >> 4)] - 1;
}

void GameplayWorld::applyFrogAlarm(EnemyState& enemy, const downwell::FrogAlarmEffect& effect)
{
    if (effect.preparation >= 0) enemy.auxiliaryState = effect.preparation;
    if (effect.setJumpSpeed) enemy.motionState = effect.jumpSpeed;
    if (effect.setX) {
        enemy.frogHorizontal.velocity = effect.xQ16;
        enemy.speedX = downwell::FrogHorizontalMotion::toQ8(effect.xQ16);
    }
    if (effect.setY) {
        enemy.speedY = downwell::FrogVerticalMotion::floorDivide(effect.yFifthsQ8, 5);
        enemy.gravityRemainder = static_cast<unsigned char>(effect.yFifthsQ8 - enemy.speedY * 5);
    }
    if (effect.alarm == 0) enemy.alarm0 = effect.ticks;
    else enemy.alarm1 = effect.ticks;
    // Alarm 0's jump (116) or Alarm 1's prepare (113), from the frog itself.
    if (effect.sound >= 0) playEnemySound(effect.sound, enemy.y + 176);
}

// enmFrog Collision with enmFrog: of two overlapping frogs, the lower id (the
// earlier one in step order) acts, once per overlapping frog. If grounded it
// jumps as Alarm 0 does (ysp = -jumpsp, xsp = nsp, soundPlayOL(116, 50, 0, 1,
// "enemymove")); prepare = 0 and alarm[1] = 90 either way. No RNG.
void GameplayWorld::bumpCompactFrogs()
{
    // One pass collects the live frogs in step order with their bounds (the
    // serialized mask 166 for every frog); a jump changes speeds, not
    // positions, so the bounds hold for the whole pass. Owner-resident, never
    // a 68000 stack array.
    static EnemyState* frog[enemyCapacity];
    static downwell::ContactBounds box[enemyCapacity];
    unsigned frogs = 0;
    for (unsigned i = 0; i < enemyStepOrder_.size(); ++i) {
        auto* enemy = const_cast<EnemyState*>(resolveEnemyLifetime(enemyStepOrder_.handle(i)));
        if (!enemy || enemy->objectId != 113 || !enemy->active || enemy->destroyRequested) continue;
        frog[frogs] = enemy;
        box[frogs++] = downwell::contactWorldBounds({enemy->x * 256L, enemy->y * 256L, enemy->facing,
            enemy->imageScaleY(), 166});
    }
    for (unsigned i = 0; i + 1 < frogs; ++i)
        for (unsigned j = i + 1; j < frogs; ++j) {
            if (!downwell::contactBoundsOverlap(box[i], box[j])) continue;
            auto effect = downwell::frogJumpAlarm(frog[i]->grounded, frog[i]->motionState);
            effect.alarm = 1;
            effect.ticks = 90;
            applyFrogAlarm(*frog[i], effect);
        }
}

// ---- enmJumpySkull 126 (C1.3) ----------------------------------------------
// Record fields: frogHorizontal holds xx/xsp (Q16), preciseY/speedY with
// their fifth remainders hold yy/ysp (fifths of Q8), auxiliaryState is
// leapState (0 until the first Step), motionState the jump sound chosen at
// Create, hitStun the Alarm-0-cleared stun, frogHit the queued bullet hit.
downwell::JumpySkullMotion GameplayWorld::jumpySkullMotion(const EnemyState& enemy)const{
    downwell::JumpySkullMotion m{};
    m.x=std::int32_t(enemy.frogHorizontal.position);m.xsp=std::int32_t(enemy.frogHorizontal.velocity);
    m.y=std::int32_t(enemy.preciseY*5+enemy.gravityPositionRemainder);
    m.ysp=std::int32_t(enemy.speedY*5+enemy.gravityRemainder);
    m.grounded=enemy.grounded;m.active=enemy.auxiliaryState!=0;m.hitStun=enemy.hitStun;
    m.leapState=enemy.auxiliaryState;m.alarm0=enemy.alarm0;m.alarm1=enemy.alarm1;m.facing=enemy.facing;
    return m;
}

void GameplayWorld::storeJumpySkullMotion(EnemyState& enemy,const downwell::JumpySkullMotion& m){
    enemy.frogHorizontal.position=m.x;enemy.frogHorizontal.velocity=m.xsp;
    enemy.preciseX=downwell::FrogHorizontalMotion::toQ8(m.x);
    enemy.speedX=downwell::FrogHorizontalMotion::toQ8(m.xsp);
    enemy.preciseY=downwell::FrogVerticalMotion::floorDivide(m.y,5);
    enemy.gravityPositionRemainder=static_cast<unsigned char>(m.y-enemy.preciseY*5);
    enemy.speedY=downwell::FrogVerticalMotion::floorDivide(m.ysp,5);
    enemy.gravityRemainder=static_cast<unsigned char>(m.ysp-enemy.speedY*5);
    enemy.grounded=m.grounded;enemy.hitStun=m.hitStun;enemy.auxiliaryState=m.leapState;
    enemy.alarm0=m.alarm0;enemy.alarm1=m.alarm1;
}

// Mask 243 at room offsets: x in Q16, y in fifths of Q8 (as the frog's).
bool GameplayWorld::jumpySkullMeeting(int object,std::int32_t x,std::int32_t y,bool& hit){
    std::int32_t whole=y/1280,fraction=y%1280;
    if(fraction<0){fraction+=1280;--whole;}
    downwell::ContactBounds bounds;
    if(!downwell::CurrencyCollisionBounds::calculateMaskQ16(243,x+240*65536,
           (whole+176)*65536+fraction*256/5,bounds))
        return run_.effectsSucceeded=false;
    if(object==57)return steeringWallContact(bounds,hit);
    if(object==56)return solidContact(bounds,true,hit);
    if(object!=87||!currencyOnlyPlatforms_)return run_.effectsSucceeded=false;
    hit=false;
    return !platformContactResolver_||platformContactResolver_(solidResolverContext_,bounds,hit)||
        (run_.effectsSucceeded=false);
}

struct GameplayWorld::JumpySkullOps {
    GameplayWorld& world;downwell::GameMakerRandom& random;
    bool meeting(int object,std::int32_t x,std::int32_t y,bool& hit){return world.jumpySkullMeeting(object,x,y,hit);}
    std::uint32_t randomWord(){return random.nextU32();}
    std::uint32_t irandom(unsigned upper){return random.irandomSmall(upper);}
    std::uint32_t chooseIndex(unsigned count){return random.chooseIndexSmall(count);}
};

// The Step's last part, stopped or not: x = round(xx), y = round(yy), the
// facing, then the pose (hit stun, idle or the jump's held frames).
bool GameplayWorld::publishJumpySkull(EnemyState& enemy,const downwell::JumpySkullMotion& m){
    const int publishedX=int(downwell::frogPublishedPixel(m.x,65536));
    const int publishedY=int(downwell::frogPublishedPixel(m.y,1280));
    if(!enemyLifecycle_.recordOwnsAppearance()&&
       !enemyLifecycle_.integerPosition({enemy.identitySlot,enemy.lifetimeId},enemy,publishedX+240,publishedY+176))
        return run_.effectsSucceeded=false;
    enemy.x=publishedX;enemy.y=publishedY;
    if(m.facing!=enemy.facing){
        if(!publishEnemyTransform(enemy,downwell::RunnerTransformField::scaleX,m.facing))return false;
        enemy.facing=m.facing;
    }
    const auto pose=m.pose(enemy.imagePhase);
    if(pose.holdImage)enemy.imageSpeed=0;
    if(!publishEnemySprite(enemy,pose.sprite))return false;
    enemy.spriteId=pose.sprite;
    const unsigned cycle=downwell::enemySpriteFrameCount(pose.sprite)*256u;
    while(enemy.imagePhase>=cycle)enemy.imagePhase-=cycle;
    if(!publishEnemyImage(enemy,enemy.imagePhase))return false;
    enemy.imageFrame=enemy.imagePhase>>8;
    return true;
}

bool GameplayWorld::stepJumpySkull(EnemyState& enemy,int publishedCameraX,long generationCameraY){
    const bool frozen=compactTimeStop()&&stopped();
    enemy.frozen=frozen;
    auto m=jumpySkullMotion(enemy);
    if(frozen){
        // image_speed = 0 (frozen), alarms held, the hit flag kept.
        if(m.alarm0>0)++m.alarm0;
        if(m.alarm1>0)++m.alarm1;
        if(enemy.frogHit.ready)enemy.frogHit.pending=true;
    }else{
        enemy.imageSpeed=7; // image_speed = imgSp
        const bool inView=downwell::frogMotionVisible(enemy.x*256L,enemy.y*256L,
            (publishedCameraX-80)*256L,generationCameraY-142*256L,
            (publishedCameraX+80)*256L,generationCameraY+142*256L);
        const bool hit=enemy.frogHit.consume();
        enemy.frogHit.remaining=0;
        JumpySkullOps ops{*this,enemyRandom_};
        const auto effects=m.step(hit,inView,ops);
        if(!effects.succeeded||!run_.effectsSucceeded)return run_.effectsSucceeded=false;
        if(effects.hitSound){
            playEnemySound(136,enemy.y+176); // soundPlayOL(136, ..., "enemymove")
            enemy.imagePhase=0;enemy.imageRemainder=0;
        }
    }
    storeJumpySkullMotion(enemy,m);
    return publishJumpySkull(enemy,m);
}

bool GameplayWorld::jumpySkullAlarm(EnemyState& enemy,bool alarm0Fired,bool alarm1Fired){
    if(alarm0Fired)enemy.hitStun=false;
    if(!alarm1Fired)return true;
    auto m=jumpySkullMotion(enemy);
    JumpySkullOps ops{*this,enemyRandom_};
    const bool leapt=m.alarmLeap(ops);
    storeJumpySkullMotion(enemy,m);
    if(leapt){
        enemy.imagePhase=0;enemy.imageRemainder=0;
        if(!publishEnemyImage(enemy,0))return false;
        playEnemySound(enemy.motionState,enemy.y+176); // jumpySound
    }
    return run_.effectsSucceeded;
}

// Each skull's Collision with every other overlapping skull, in step order:
// with the other grounded, a grounded skull leaps (no sound) and an airborne
// one waits leapTimer. Positions do not change in the pass.
bool GameplayWorld::bumpCompactSkulls(){
    static EnemyState* skull[enemyCapacity];
    static downwell::ContactBounds box[enemyCapacity];
    unsigned skulls=0;
    for(unsigned i=0;i<enemyStepOrder_.size();++i){
        auto* enemy=const_cast<EnemyState*>(resolveEnemyLifetime(enemyStepOrder_.handle(i)));
        if(!enemy||enemy->objectId!=126||!enemy->active||enemy->destroyRequested)continue;
        skull[skulls]=enemy;
        box[skulls++]=downwell::contactWorldBounds({enemy->x*256L,enemy->y*256L,enemy->facing,1,243});
    }
    if(skulls<2)return true;
    JumpySkullOps ops{*this,enemyRandom_};
    for(unsigned i=0;i<skulls;++i)
        for(unsigned j=0;j<skulls;++j){
            if(i==j||!skull[j]->grounded||!downwell::contactBoundsOverlap(box[i],box[j]))continue;
            auto m=jumpySkullMotion(*skull[i]);
            const bool leapt=m.bumpLeap(ops);
            storeJumpySkullMotion(*skull[i],m);
            if(leapt){
                skull[i]->imagePhase=0;skull[i]->imageRemainder=0;
                if(!publishEnemyImage(*skull[i],0))return false;
            }
        }
    return run_.effectsSucceeded;
}

// ---- enmSkeleton 120 (C1.4) -------------------------------------------------
// Record fields: spriteId is sprite_index, auxiliaryState imgSp (twentieths),
// facing image_xscale, motionState eShotDelay, hitStun the Alarm-1-cleared
// stun, alarm0..alarm3 its alarms and frogHit the queued bullet hit. It never
// moves: x and y stay on the snapped birth cell.
downwell::SkeletonThrower GameplayWorld::skeletonThrower(const EnemyState& enemy)const{
    downwell::SkeletonThrower t;
    t.sprite=enemy.spriteId;t.rate=unsigned(enemy.auxiliaryState);t.facing=enemy.facing;
    t.hitStun=enemy.hitStun;t.shot=enemy.motionState!=0;
    t.alarm[0]=enemy.alarm0;t.alarm[1]=enemy.alarm1;t.alarm[2]=enemy.alarm2;t.alarm[3]=enemy.alarm3;
    return t;
}

void GameplayWorld::storeSkeletonThrower(EnemyState& enemy,const downwell::SkeletonThrower& t){
    enemy.auxiliaryState=int(t.rate);enemy.hitStun=t.hitStun;enemy.motionState=t.shot?1:0;
    enemy.alarm0=t.alarm[0];enemy.alarm1=t.alarm[1];enemy.alarm2=t.alarm[2];enemy.alarm3=t.alarm[3];
}

bool GameplayWorld::publishSkeleton(EnemyState& enemy,const downwell::SkeletonThrower& t){
    if(t.facing!=enemy.facing){
        if(!publishEnemyTransform(enemy,downwell::RunnerTransformField::scaleX,t.facing))return false;
        enemy.facing=t.facing;
    }
    if(!publishEnemySprite(enemy,t.sprite))return false;
    enemy.spriteId=t.sprite;
    const unsigned cycle=downwell::SkeletonThrower::frames(t.sprite)*256u;
    while(enemy.imagePhase>=cycle)enemy.imagePhase-=cycle;
    if(!publishEnemyImage(enemy,enemy.imagePhase))return false;
    enemy.imageFrame=enemy.imagePhase>>8;
    return true;
}

// myBone = instance_create(x, y - 10, bulletEnmBone) (its Create draws three
// words), soundPlayOL(134), yarc = choose(-3, -3.1, -3.2), then
// xarc = image_xscale * choose(1, 0.8, 1.2) unless sign(global.plx - x) is 0
// (precise plx against the whole pixel), when it is 1. A full store still
// draws and plays the throw; only the bone is missing.
bool GameplayWorld::throwSkeletonBone(const EnemyState& enemy,int facing){
    unsigned slot=0;
    while(slot<compactBoneEnd_&&compactBones_[slot].live)++slot;
    downwell::BoneShot spare;
    downwell::BoneShot& shot=slot<compactBoneCapacity?compactBones_[slot].shot:spare;
    shot.create(enemy.x,enemy.y-10,enemyRandom_);
    playEnemySound(134,enemy.y+176);
    static const int arc[]={-30,-31,-32},side[]={10,8,12};
    const int yarc=arc[enemyRandom_.chooseIndexSmall(3)];
    const bool separated=player_.frameStartXFixed()!=enemy.x*256L;
    const int xarc=separated?facing*side[enemyRandom_.chooseIndexSmall(3)]:10;
    shot.launch(xarc,yarc);
    if(slot<compactBoneCapacity){
        compactBones_[slot].birth=tick_;compactBones_[slot].live=true;
        if(slot==compactBoneEnd_)++compactBoneEnd_;
    }
    return run_.effectsSucceeded;
}

bool GameplayWorld::stepSkeleton(EnemyState& enemy){
    const bool frozen=compactTimeStop()&&stopped();
    enemy.frozen=frozen;
    auto t=skeletonThrower(enemy);
    if(frozen){
        // image_speed = 0; only Alarm 0 is held. The hit flag waits.
        if(t.alarm[0]>0)++t.alarm[0];
        if(enemy.frogHit.ready)enemy.frogHit.pending=true;
        storeSkeletonThrower(enemy,t);
    }else{
        enemy.imageSpeed=t.rate; // image_speed = imgSp
        const bool hit=enemy.frogHit.consume();
        enemy.frogHit.remaining=0;
        const auto effects=t.step(hit,enemy.x*256L>player_.frameStartXFixed(),enemy.imagePhase);
        if(effects.resetImage)enemy.imageRemainder=0;
        if(effects.hitSound)playEnemySound(133,enemy.y+176);
        storeSkeletonThrower(enemy,t);
        if(effects.throwBone&&!throwSkeletonBone(enemy,t.facing))return false;
    }
    // Every Step ends with takenImpact = 0, then the stunned pose.
    enemy.takenImpactDamage=0;
    if(t.hitStun)enemy.imageRemainder=0;
    t.finish(enemy.imagePhase);
    return publishSkeleton(enemy,t);
}

bool GameplayWorld::skeletonAlarm(EnemyState& enemy,unsigned alarm){
    auto t=skeletonThrower(enemy);
    t.alarmEvent(alarm,enemy.imagePhase);
    storeSkeletonThrower(enemy,t);
    if(alarm==2){
        enemy.imageRemainder=0;
        if(!publishEnemyImage(enemy,enemy.imagePhase))return false;
    }
    return run_.effectsSucceeded;
}

// ---- bulletEnmBone 269 (C1.4) ---------------------------------------------
// scrFxNol(85, 0.3) at the bone.
bool GameplayWorld::boneImpact(int x,int y){
    return compactEffects_.spawnNoLoop(downwell::Fixed16::fromInteger(x+240),downwell::Fixed16::fromInteger(y+176),
        85,threeTenths,{})||(run_.effectsSucceeded=false);
}

void GameplayWorld::advanceCompactBoneAnimation(){
    for(unsigned i=0;i<compactBoneEnd_;++i)if(compactBones_[i].live)compactBones_[i].shot.advanceImage();
}

// Step: under pTimeStop only image_speed = 0; otherwise the motion and the
// objHp check (blasts lower it). scrInView(0, 0, 0) follows either way, on
// the published pixel and the view at the update's start.
bool GameplayWorld::stepCompactBones(){
    const bool frozen=compactTimeStop()&&stopped();
    for(unsigned i=0;i<compactBoneEnd_;++i){
        auto& b=compactBones_[i];
        if(!b.live||b.birth==tick_)continue;
        if(frozen)b.shot.speed=0;
        else if(b.shot.step()){
            b.live=false;
            if(!boneImpact(b.shot.x,b.shot.y))return false;
            continue;
        }
        bool visible;
        if(!downwell::boneInPublishedViewQ8(b.shot.x+240,b.shot.y+176,boneViewLeft_,boneViewTopQ8_,160,284,visible))
            return run_.effectsSucceeded=false;
        if(!visible)b.live=false;
    }
    while(compactBoneEnd_&&!compactBones_[compactBoneEnd_-1].live)--compactBoneEnd_;
    return true;
}

// Its Collision events in event order: parentWall (destroy, then the
// impact), then objPlayer_n while active (scrTypicalDamage(1, 3, 2) unless
// time is stopped, the impact, destroy). A destroyed bone has no further
// events. Mask sprSkeletonBone 460 at the published pixel.
bool GameplayWorld::collideCompactBones(){
    if(!compactBoneEnd_)return true;
    const bool frozen=compactTimeStop()&&stopped();
    const auto player=downwell::contactWorldBounds({240L*256+player_.offsetXFixed(),176L*256+player_.offsetYFixed(),1,1,31});
    const auto mask=downwell::contactSpriteBounds(460);
    for(unsigned i=0;i<compactBoneEnd_;++i){
        auto& b=compactBones_[i];
        if(!b.live)continue;
        const int x=b.shot.x+240,y=b.shot.y+176;
        const downwell::ContactBounds bounds{x+mask.left,x+mask.right,y+mask.top,y+mask.bottom};
        bool wall;
        if(!steeringWallContact(bounds,wall))return false;
        if(wall){
            b.live=false;
            if(!boneImpact(b.shot.x,b.shot.y))return false;
            continue;
        }
        if(dead()||!b.shot.active||!downwell::contactBoundsOverlap(bounds,player))continue;
        if(!frozen&&!spikeTrapDamage(x,y))return false;
        if(!boneImpact(b.shot.x,b.shot.y))return false;
        b.live=false;
    }
    return run_.effectsSucceeded;
}

bool GameplayWorld::captureEnemyStepOrder(){
    // The unbound order is a function of the active records' slot, lifetime,
    // activation tick and object, in array order: if none changed, the
    // captured and sorted order stands.
    if(!enemyOrderCapture_&&unboundOrderKnown_){
        unsigned n=0;bool same=true;
        for(unsigned i=0;i<enemyCount_&&same;++i){
            const auto& e=enemies_[i];
            if(!e.active)continue;
            same=n<unboundOrderKeys_&&unboundOrderKey_[n].matches(e);++n;
        }
        if(same&&n==unboundOrderKeys_)return true;
    }
    unboundOrderKnown_=false;
    const auto revision=enemyOrderRevision_?enemyOrderRevision_(enemyOrderContext_):0xffffffffu;
    if(enemyOrderCapture_&&enemyOrderValid_&&revision!=0xffffffffu&&
       revision==enemyOrderCapturedRevision_)return true;
    enemyOrderValid_=false;
    enemyStepOrder_.clear();
    if(enemyOrderCapture_){
        if(!enemyOrderCapture_(enemyOrderContext_,enemyStepOrder_))return run_.effectsSucceeded=false;
    }else{
        // Unbound component worlds have no external registration owner. The
        // runner appends an instance to its object's list on Create and again
        // on instance_activate, so step active records by their last entry
        // (activatedTick), then by creation order. The array is compacted in
        // creation order, and activation sweeps it in that order.
        unsigned short order[enemyCapacity];unsigned count=0;
        for(unsigned i=0;i<enemyCount_;++i){
            if(!enemies_[i].active)continue;
            const auto tick=enemies_[i].activatedTick;unsigned at=count++;
            while(at&&enemies_[order[at-1]].activatedTick>tick){order[at]=order[at-1];--at;}
            order[at]=static_cast<unsigned short>(i);
        }
        for(unsigned n=0;n<count;++n){const auto& e=enemies_[order[n]];
            if(!enemyStepOrder_.append(e.identitySlot,e.lifetimeId,e.objectId))return run_.effectsSucceeded=false;
        }
        unboundOrderKeys_=0;
        for(unsigned i=0;i<enemyCount_;++i)if(enemies_[i].active)unboundOrderKey_[unboundOrderKeys_++].take(enemies_[i]);
        unboundOrderKnown_=true;
    }
    enemyStepOrder_.sort();
    enemyOrderCapturedRevision_=revision;enemyOrderValid_=true;return true;
}

void GameplayWorld::advanceEnemyAlarms()
{
    DW_PROFILE_PHASE(profileEnemyAlarms);
    // hardSpikeController (C1.2, hard mode in area 2) is object 38, the
    // first at alarm index 0. Its Step's alarmStop(0) never holds it: at
    // x 0 checkTimeStopArea is true, so TimeStopBound is too.
    if(hardSpikeAlarm_>0&&--hardSpikeAlarm_==0){
        hardSpikeActivate_=!hardSpikeActivate_;
        hardSpikeAlarm_=hardSpikeActivate_?1:150;
    }
    for (unsigned enemyIndex = 0; enemyIndex < enemyCount_; ++enemyIndex) {
        EnemyState& enemy = enemies_[enemyIndex];
        if (!enemy.active)
            continue;
        if (enemy.objectId == 113) enemy.frogHit.advanceFrame();
        if (enemy.objectId == 117) enemy.snailHit.advanceFrame();
        if (enemy.objectId == 116) enemy.batHit.advanceFrame();
        if (enemy.objectId == 126 || enemy.objectId == 120) enemy.frogHit.advanceFrame();
    }
    // objControlerN 37 is the first object at alarm index 0.
    advanceCompactControllerAlarm();
    advanceCompactHudAlarms();
    if(roomAlarms_){
        const bool sceneryOrdered=orderedSceneryAlarmColumns()!=0;
        if(!roomAlarms_(roomAlarmsContext_)){run_.effectsSucceeded=false;return;}
        // Compact time effects and corpses draw no RNG. In the Catacombs
        // and Aquifer, gemChunk can consume RNG before the next column's
        // enemy alarms. The room walk interleaves scenery by index.
        if(timeStop_.changes.size()||timeStop_.shards.size()){
            const auto changePhase=timeStop_.changes.beginPhase();
            const auto shardPhase=timeStop_.shards.beginPhase();
            for(unsigned alarm=0;alarm<3;++alarm)if(!advanceTimeEffectAlarm(changePhase,shardPhase,alarm))return;
        }
        // Compact objDeadBody 263 (Alarms 0-3) likewise draws no RNG.
        if(compactCorpses_.size())
            for(unsigned alarm=0;alarm<4;++alarm)if(!advanceCompactCorpseAlarm(alarm))return;
        if(!sceneryOrdered&&(scenery_.gemChunkEnd||scenery_.trapEnd||compactDebris_.size()))
            for(unsigned alarm=0;alarm<3;++alarm)if(!advanceCompactSceneryAlarm(alarm))return;
        return;
    }
    // Match the runner's global alarm-index order. Dispatch each event before
    // counting down later slots: frog Alarm 0 writes Alarm 1, for example.
    // Object order within each index: boxes 92, enemies 111-119, then the
    // compact gemChunk 293 and breakablesDebris 370, with fxTimeChange 211
    // and fxTimeShard 238 then objDeadBody 263 between the enemies and the
    // scenery. Corpses, skeletons and wander skulls have an Alarm 3.
    const bool timeEffects=timeStop_.changes.size()||timeStop_.shards.size();
    const auto changePhase=timeStop_.changes.beginPhase();
    const auto shardPhase=timeStop_.shards.beginPhase();
    unsigned alarms=compactCorpses_.size()?4:scenery_.gemChunkEnd||compactDebris_.size()||timeStop_.shards.size()?3:2;
    bool lateEnemyAlarms=false;
    if(run_.stage.area==2)
        for(unsigned i=0;i<enemyCount_&&!lateEnemyAlarms;++i){
            const auto& enemy=enemies_[i];
            lateEnemyAlarms=enemy.active&&(enemy.objectId==120||enemy.objectId==123||enemy.objectId==124);
        }
    if(lateEnemyAlarms)alarms=4;
    const bool aquiferAlarms=run_.stage.area==3;
    if(aquiferAlarms&&alarms<3)alarms=3;
    // Every enemy alarm event acts on its own enemy (its state, alarms, RNG
    // draws, sounds and spawned effects). The unbound step order (activation
    // tick, then object) therefore decides only the order of events due at
    // the same index: with at most one due, the others merely count down and
    // the order is neither captured nor sorted. Births during the index wait.
    const bool unorderedAlarms=!enemyOrderCapture_;
    bool ordered=false;
    const unsigned enemyEnd=enemyCount_;
    for (unsigned alarm = 0; alarm < alarms; ++alarm) {
      if(alarm==0){
        if(!run_.effectsSucceeded)return;
        // A slot's own handle always resolves: no lookup per box.
        for(unsigned i=0;i<breakableCount_;++i){
            auto& box=breakables_[i];
            if(box.alarm0<0||!box.lifetimeId||!box.active||box.destroyRequested)continue;
            if(downwell::AlarmBank::advanceValue(box.alarm0)){
                box.state.alarmZero();observeBoxHealth(box);
                if(!run_.effectsSucceeded)return;
            }
        }
      }
      if(alarm<2||lateEnemyAlarms||(aquiferAlarms&&alarm==2)){
        unsigned due=0;
        if(unorderedAlarms&&!ordered)
            for(unsigned i=0;i<enemyEnd&&due<2;++i){
                const auto& enemy=enemies_[i];
                if(!enemy.active||enemy.destroyRequested||
                   !((downwell::enemyAlarmEvents(enemy.objectId)>>alarm)&1u))continue;
                due+=(alarm==0?enemy.alarm0:alarm==1?enemy.alarm1:alarm==2?enemy.alarm2:enemy.alarm3)==1;
            }
        if(unorderedAlarms&&!ordered&&due<2){
            if(!run_.effectsSucceeded)return;
            for(unsigned i=0;i<enemyEnd;++i){
                auto& enemy=enemies_[i];
                if(!enemy.active||enemy.destroyRequested)continue;
                if(!advanceEnemyAlarm(enemy,alarm))return;
            }
        }else{
            if(!ordered){if(!captureEnemyStepOrder())return;ordered=true;}
            for (unsigned i=0;i<enemyStepOrder_.size();++i) {
                if(!resolveEnemyLifetime(enemyStepOrder_.handle(i)))continue;
                if(!advanceEnemyRoomAlarm(enemyStepOrder_.handle(i),alarm))return;
            }
        }
      }
      if(timeEffects&&alarm<3&&!advanceTimeEffectAlarm(changePhase,shardPhase,alarm))return;
      if(compactCorpses_.size()&&!advanceCompactCorpseAlarm(alarm))return;
      if(!advanceCompactSceneryAlarm(alarm))return;
    }
}

// The shards' three alarms run in one pass at index 0 (W1.41): no other
// object reads them, and none of their events draws RNG.
bool GameplayWorld::advanceTimeEffectAlarm(TimeChangePhase changePhase,TimeShardPhase shardPhase,unsigned alarm){
    if(alarm<2)timeStop_.changes.advanceAlarm(changePhase,alarm,timeStop_.roomSpeed);
    if(alarm==0)timeStop_.shards.advanceAlarms(shardPhase,2);
    if(!timeStop_.changes.succeeded()||!timeStop_.shards.succeeded())return run_.effectsSucceeded=false;
    return true;
}

bool GameplayWorld::advanceBoxRoomAlarm(downwell::InstanceHandle key,unsigned alarm){
    if(!run_.effectsSucceeded||!findBreakable(key)||alarm>=downwell::AlarmBank::count)
        return run_.effectsSucceeded=false;
    auto& box=breakables_[key.slot];
    if(!box.active||box.destroyRequested||alarm!=0)return true;
    if(downwell::AlarmBank::advanceValue(box.alarm0)){box.state.alarmZero();observeBoxHealth(box);}
    return true;
}

bool GameplayWorld::advanceEnemyRoomAlarm(downwell::InstanceHandle key,unsigned alarm){
        auto* live=const_cast<EnemyState*>(resolveEnemyLifetime(key));
        if(!run_.effectsSucceeded||!live||alarm>=downwell::AlarmBank::count)return run_.effectsSucceeded=false;
        return advanceEnemyAlarm(*live,alarm);
}

bool GameplayWorld::advanceEnemyAlarm(EnemyState& enemy,unsigned alarm){
        if (!enemy.active||enemy.destroyRequested) return true;
        const unsigned events = downwell::enemyAlarmEvents(enemy.objectId);
        const bool alarm0Fired = alarm == 0 && downwell::AlarmBank::advanceValue(enemy.alarm0, (events & 1) != 0);
        const bool alarm1Fired = alarm == 1 && downwell::AlarmBank::advanceValue(enemy.alarm1, (events & 2) != 0);
        if (enemy.objectId == 120) {
            const bool fired = alarm0Fired || alarm1Fired ||
                (alarm == 2 && downwell::AlarmBank::advanceValue(enemy.alarm2, (events & 4) != 0)) ||
                (alarm == 3 && downwell::AlarmBank::advanceValue(enemy.alarm3, (events & 8) != 0));
            return !fired || skeletonAlarm(enemy, alarm);
        }

        if (enemy.objectId>=128 && enemy.objectId<=132) {
            const bool fired=alarm0Fired||alarm1Fired||
                (alarm==2&&downwell::AlarmBank::advanceValue(enemy.alarm2,(events&4)!=0));
            return !fired||advanceSteeringAlarm(enemy,alarm);
        } else if (enemy.objectId == 112 && alarm1Fired) {
            enemy.auxiliaryState = -enemy.auxiliaryState;
            enemy.alarm1 = 120 + (int)enemyRandom_.irandomSmall(180);
        } else if (enemy.objectId == 113) {
            if (alarm0Fired)
                applyFrogAlarm(enemy, downwell::frogJumpAlarm(enemy.grounded, enemy.motionState));
            if (alarm1Fired) {
                const int direction = downwell::frogPreparationDirection(
                    enemy.grounded, enemy.x * 256L, enemy.y * 256L,
                    player_.frameStartXFixed(), (cameraPixelX_ - 80) * 256L,
                    viewCameraYQ8() - 142 * 256L, (cameraPixelX_ + 80) * 256L,
                    viewCameraYQ8() + 142 * 256L);
                applyFrogAlarm(enemy, downwell::frogPreparationAlarm(direction));
            }
        } else if (enemy.objectId == 126) {
            if ((alarm0Fired || alarm1Fired) && !jumpySkullAlarm(enemy, alarm0Fired, alarm1Fired)) return false;
        } else if (enemy.objectId == 116 && alarm0Fired) {
            enemy.batHit.alarm();
        } else if (enemy.objectId == 119 && alarm0Fired) {
            updateCrawler(enemy, true, cameraPixelX_, viewCameraYQ8());
            enemy.alarm0 = 2;
        } else if (downwell::catacombFlier(enemy.objectId)) {
            const bool fired=alarm0Fired||alarm1Fired||
                (alarm==2&&downwell::AlarmBank::advanceValue(enemy.alarm2,(events&4)!=0))||
                (alarm==3&&downwell::AlarmBank::advanceValue(enemy.alarm3,(events&8)!=0));
            return !fired||advanceSteeringAlarm(enemy,alarm);
        } else if ((enemy.objectId == 115 || enemy.objectId == 118 || enemy.objectId == 173) && (alarm0Fired || alarm1Fired)) {
            return advanceSteeringAlarm(enemy, alarm0Fired ? 0 : 1);
        }
        return run_.effectsSucceeded;
}

void GameplayWorld::updateCrawler(EnemyState& enemy, bool alarm, int cameraX, long cameraYQ8)
{
    // Only a latched alarm and an unlatched Step read the view.
    bool visible = false;
    if (alarm == enemy.crawler.latched) {
        const long cx = cameraX * 4096L;
        const long cy = cameraYQ8 * 16;
        visible = downwell::CrawlerMotion::inView(enemy.x, enemy.y,
            cx - 80L * 4096, cy - 142L * 4096, cx + 80L * 4096, cy + 142L * 4096,
            alarm ? 0 : 64);
    }
    using Math=EnemyMotionMath;
    using Crawler=decltype(enemy.crawler);
    const auto move = [&](auto solid) {
        const auto meeting = [&solid](Math::Number x, Math::Number y) { return Crawler::meetsTiles(x, y, solid); };
        if (alarm) enemy.crawler.alarm(enemy.motionState > 0, visible, meeting);
        else enemy.crawler.step(enemy.motionState > 0, visible, meeting);
    };
    if (nativeSolidCells()) move(solidCells());
    else move([this](int px, int py) { return solidResolver_ && solidResolver_(solidResolverContext_, px, py); });
    enemy.preciseX = Math::truncatedQ8(enemy.crawler.x);
    enemy.preciseY = Math::truncatedQ8(enemy.crawler.y);
    enemy.speedX = Math::truncatedQ8(enemy.crawler.vx);
    enemy.speedY = Math::truncatedQ8(enemy.crawler.vy);
    enemy.grounded = enemy.crawler.latched;
}

bool GameplayWorld::advanceEnemyRoomAnimation(downwell::InstanceHandle key){
    auto* enemy=const_cast<EnemyState*>(resolveEnemyLifetime(key));
    if(!run_.effectsSucceeded||!enemy)return run_.effectsSucceeded=false;
    if(enemy->objectId==132)return advanceAquiferSquidImage(*enemy);
    // Step under pTimeStop set image_speed 0: this advance holds.
    if(!enemy->frozen)enemy->advanceImage();
    return publishEnemyImage(*enemy,enemy->imagePhase);
}
bool GameplayWorld::advanceBulletRoomAnimation(downwell::InstanceHandle key){
    auto* bullet=const_cast<BulletState*>(resolveBulletLifetime(key));
    if(!run_.effectsSucceeded||!bullet)return run_.effectsSucceeded=false;
    return run_.effectsSucceeded=advanceBulletAnimation(*bullet);
}

bool GameplayWorld::boneInView(downwell::InstanceHandle bone,bool& visible){
    if(!run_.effectsSucceeded||!bones_||!bones_->valid())return run_.effectsSucceeded=false;
    const auto* caller=bones_->find(bone);
    if(!caller)return run_.effectsSucceeded=false;
    auto top=downwell::MotionBinary64::fromInteger(boneViewTopQ8_);
    if(!top.zero())top.high-=8u<<20; // Exact Q8 conversion, including fixture camera tracks.
    return run_.effectsSucceeded=downwell::boneInPublishedView(caller->x.promoted(),caller->y.promoted(),
        downwell::MotionBinary64::fromInteger(boneViewLeft_),top,
        downwell::MotionBinary64::fromInteger(160),downwell::MotionBinary64::fromInteger(284),visible);
}

bool GameplayWorld::timeShardOutsideView(downwell::RunnerImageValue publishedY,bool& retire){
    if(!run_.effectsSucceeded)return false;
    // GameplayWorld owns rmMain. outOfView(0,320) reads the published camera
    // cache captured at frame entry, not camMain's subsequently updated y.
    // Keep the caller's old published y, including fractional birth positions.
    auto top=downwell::MotionBinary64::fromInteger(boneViewTopQ8_/256);
    int order;
    if(!downwell::compareRunnerReal(publishedY.promoted(),top,order))return run_.effectsSucceeded=false;
    if(order<0){retire=true;return true;}
    if(!top.add(downwell::MotionBinary64::fromInteger(320))||
       !downwell::compareRunnerReal(publishedY.promoted(),top,order))return run_.effectsSucceeded=false;
    retire=order>0;return true;
}

// The compact shards' published y is a whole pixel; the view top is
// boneViewTopQ8_/256 as above, and the comparisons are exact.
bool GameplayWorld::timeShardOutsideView(std::int32_t publishedY,bool& retire)const{
    if(!run_.effectsSucceeded)return false;
    const long top=boneViewTopQ8_/256;
    retire=publishedY<top||publishedY>top+320;return true;
}

bool GameplayWorld::stepEnemyRoomEffect(downwell::InstanceHandle key,int publishedCameraX,long generationCameraY)
{
    auto* live=const_cast<EnemyState*>(resolveEnemyLifetime(key));
    if(!live)return true;
    EnemyState& enemy = *live;
    if (!enemy.active||enemy.destroyRequested)
        return true;
    // Steering families and the eyefish step whenever active; they have no
    // awake gate.
    if (enemy.objectId == 115 || enemy.objectId == 118 || (enemy.objectId>=128&&enemy.objectId<=132) ||
        enemy.objectId == 173 || downwell::catacombFlier(enemy.objectId))
        return stepSteeringEnemy(enemy);
    if (enemy.objectId == 114)
        return stepEyefish(enemy);
    if (enemy.objectId == 126)
        return stepJumpySkull(enemy, publishedCameraX, generationCameraY);
    if (enemy.objectId == 120)
        return stepSkeleton(enemy);
    // Each family's Step body is inside if (!global.pTimeStop); the
    // presentation after it still runs, on the unchanged motion state.
    const bool frozen=compactTimeStop()&&stopped();
    enemy.frozen=frozen;
    if (frozen && !freezeEnemyStep(enemy)) return false;
    if (!frozen && enemy.objectId == 113)
        enemy.imageSpeed = enemy.frogPresentation.beginStepRate();
    if (!frozen && !enemy.awake && enemy.y - cameraPixelY_ <= 254)
        enemy.awake = true;
    if ((!enemy.awake && enemy.objectId != 113 && enemy.objectId != 111 && enemy.objectId != 112 && enemy.objectId != 116) || solidResolver_ == 0)
        return true;
    if (frozen) {
    } else if (enemy.objectId == 111 || enemy.objectId == 112) {
        const bool turtle = enemy.objectId == 112;
        DW_PROFILE_SCOPE(profileEnemyWalker);
        const long cx = publishedCameraX * 4096L;
        const long cy = generationCameraY * 16;
        const bool visible = downwell::CrawlerMotion::inView(enemy.x, enemy.y,
            cx - 80L * 4096, cy - 142L * 4096, cx + 80L * 4096, cy + 142L * 4096,
            turtle ? 64 : 32);
        const auto presentation=[this,&enemy](int sprite,int scale){
            enemy.grounded=enemy.walker.grounded;
            if(!publishEnemySprite(enemy,sprite))return false;
            if(scale){
                if(!publishEnemyTransform(enemy,downwell::RunnerTransformField::scaleX,scale))return false;
                enemy.facing=scale;
            }
            return true;
        };
        const auto walk=[&](auto solid,EnemyMotionMath::Number floorLimit){
            return enemy.walker.step(turtle, downwell::groundTurtleWalking(enemy.auxiliaryState), visible,
                [&](EnemyMotionMath::Number x, EnemyMotionMath::Number y) {
                    return enemy.walker.meetsTiles(x, y, turtle, solid);
                },presentation,floorLimit);
        };
        // The cell grid ends the terrain (W1.12); a resolver has no end, so
        // its count stops 4,096 pixels down.
        if(!(nativeSolidCells() ?
             walk(solidCells(),EnemyMotionMath::pixels(int(solidCells_.height)-solidCells_.originY+32)) :
             walk(downwell::SolidCornerQuery{solidResolver_,solidResolverContext_,solidCorners_},
                  enemy.walker.y+EnemyMotionMath::pixels(4096))))return false;
        using Math=EnemyMotionMath;
        enemy.preciseX = Math::floorQ8(enemy.walker.x);
        enemy.preciseY = Math::floorQ8(enemy.walker.y);
        enemy.speedX = Math::floorQ8(enemy.walker.vx);
        enemy.speedY = Math::floorQ8(enemy.walker.vy);
        enemy.gravityPositionRemainder = static_cast<unsigned char>(Math::floorQ8Remainder(enemy.walker.y));
        enemy.gravityRemainder = static_cast<unsigned char>(Math::floorQ8Remainder(enemy.walker.vy));
        enemy.grounded = enemy.walker.grounded;
    } else if (enemy.objectId == 116) {
        downwell::BatMotion bat{enemy.preciseX, enemy.preciseY, enemy.speedX, enemy.speedY,
            enemy.direction, (enemy.moveSpeed * 40 + 128) / 256, enemy.facing,
            enemy.batDirectionFraction};
        DW_PROFILE_SCOPE(profileEnemyBat);
        bat.collisionMask=downwell::enemyContactMask(enemy.objectId,enemy.spriteId,enemy.maskId);
        const auto effects = downwell::stepBatBehavior(bat, enemy.batHit, enemy.batActivity,
            enemy.x, enemy.y, bat.collisionMask,
            balloonHeld()?(balloon_.x-240)*256L:player_.frameStartXFixed(),
            balloonHeld()?(balloon_.y-176)*256L:player_.frameStartYFixed(),
            player_.frameStartYFixed(), enemyRandom_,
            downwell::SolidCornerQuery{solidResolver_,solidResolverContext_,solidCorners_},[this,&enemy](int scale){
                if(!publishEnemyTransform(enemy,downwell::RunnerTransformField::scaleX,scale))return false;
                enemy.facing=scale;return true;
            });
        enemy.preciseX = bat.x;
        enemy.preciseY = bat.y;
        enemy.speedX = bat.speedX;
        enemy.speedY = bat.speedY;
        enemy.direction = bat.direction;
        enemy.batDirectionFraction = bat.directionFraction;
        enemy.facing = bat.facing;
        enemy.moveSpeed = (bat.speedFortieths * 256 + 20) / 40;
        if(!effects.succeeded)return false;
        // enmBat Step: the hit's sfxBatHit, then a sfxBatFly per wake test.
        if (effects.hit) playEnemySound(112, enemy.y + 176);
        for (unsigned n = 0; n < effects.wakeSounds; ++n) playEnemySound(110, enemy.y + 176);
        if (effects.hit) {
            enemy.alarm0 = 3;
            if(!publishEnemyImage(enemy,0))return false;
            enemy.imagePhase = 0;
            enemy.imageRemainder = 0;
        }
    } else if (enemy.objectId == 113) {
        const bool integrate = downwell::frogMotionVisible(enemy.x * 256L, enemy.y * 256L,
            (publishedCameraX - 80) * 256L, generationCameraY - 142 * 256L,
            (publishedCameraX + 80) * 256L, generationCameraY + 142 * 256L);
        DW_PROFILE_SCOPE(profileEnemyFrog);
        downwell::FrogVerticalMotion vertical{
            enemy.preciseY * 5 + enemy.gravityPositionRemainder,
            enemy.speedY * 5 + enemy.gravityRemainder, enemy.grounded};
        struct FrogOps {
            GameplayWorld& world;EnemyState& enemy;
            // Mask 166 (symmetric, so image_xscale does not move it) at room
            // offsets: x in Q16, y in fifths of Q8, whose fraction maps to
            // Q16 exactly at whole pixels and halves.
            bool meeting(int object,std::int32_t x,std::int32_t y,bool& hit){
                std::int32_t whole=y/1280,fraction=y%1280;
                if(fraction<0){fraction+=1280;--whole;}
                downwell::ContactBounds bounds;
                if(!downwell::CurrencyCollisionBounds::calculateMaskQ16(
                       downwell::enemyContactMask(113,enemy.spriteId),x+240*65536,
                       (whole+176)*65536+fraction*256/5,bounds))
                    return world.run_.effectsSucceeded=false;
                if(object==57)return world.steeringWallContact(bounds,hit);
                if(object==56)return world.solidContact(bounds,true,hit);
                // parentThinwall 87: rmMain's only thin walls are the
                // generated platforms; worlds without the platform resolver
                // (host fixtures) have none, as solidContact assumes.
                if(object!=87||!world.currencyOnlyPlatforms_)return world.run_.effectsSucceeded=false;
                hit=false;
                return !world.platformContactResolver_||
                    world.platformContactResolver_(world.solidResolverContext_,bounds,hit)||
                    (world.run_.effectsSucceeded=false);
            }
            bool hit(){
                enemy.auxiliaryState = 0;
                enemy.alarm0 = 0;
                enemy.alarm1 = 60;
                enemy.speedX = downwell::FrogHorizontalMotion::toQ8(enemy.frogHorizontal.velocity);
                if(!world.publishEnemyImage(enemy,0))return false;
                enemy.imagePhase = 0;
                enemy.imageRemainder = 0;
                return true;
            }
            bool scale(int sign){
                if(!world.publishEnemyTransform(enemy,downwell::RunnerTransformField::scaleX,sign))return false;
                enemy.facing=sign;return true;
            }
            void landing(bool grounded){
                if(downwell::frogLandingEdge(grounded,enemy.frogLanded))enemy.alarm1=60;
            }
        } ops{*this,enemy};
        downwell::FrogSourceStep source;
        const auto effects = source.step(enemy.frogHorizontal, vertical, enemy.frogHit, integrate, ops);
        enemy.preciseY = downwell::FrogVerticalMotion::floorDivide(vertical.position, 5);
        enemy.gravityPositionRemainder = static_cast<unsigned char>(vertical.position - enemy.preciseY * 5);
        enemy.speedY = downwell::FrogVerticalMotion::floorDivide(vertical.velocity, 5);
        enemy.gravityRemainder = static_cast<unsigned char>(vertical.velocity - enemy.speedY * 5);
        enemy.grounded = vertical.grounded;
        enemy.preciseX = downwell::FrogHorizontalMotion::toQ8(enemy.frogHorizontal.position);
        enemy.speedX = downwell::FrogHorizontalMotion::toQ8(enemy.frogHorizontal.velocity);
        if(!effects.succeeded)return false;
        if (effects.hit) playEnemySound(115, enemy.y + 176); // sfxFrogHit
    } else if (enemy.objectId == 117) {
        DW_PROFILE_SCOPE(profileEnemySnail);
        const int hitAlarm = enemy.snailHit.consume(enemyRandom_);
        if (hitAlarm >= 0) {
            playEnemySound(120, enemy.y + 176); // sfxSlugHit
            if(!publishEnemyImage(enemy,0))return false;
            enemy.imagePhase = 0; enemy.imageRemainder = 0;
            enemy.alarm0 = 0; enemy.alarm1 = hitAlarm;
        }
        const auto transform=[this,&enemy](downwell::RunnerTransformField field,int value){return publishEnemyTransform(enemy,field,value);};
        const bool alive = nativeSolidCells() ? enemy.snail.step(solidCells(),false,transform) :
            enemy.snail.step([this](int x, int y) {
                return solidResolver_(solidResolverContext_, x, y);
            },false,transform);
        if(!run_.effectsSucceeded)return false;
        if (!alive && !publishEnemyActivation(enemy,false)) return false;
        enemy.active = alive;
        if (!enemy.active)
            return true;
        enemy.preciseX = EnemyMotionMath::truncatedQ8(enemy.snail.x);
        enemy.preciseY = EnemyMotionMath::truncatedQ8(enemy.snail.y);
        enemy.speedY = EnemyMotionMath::truncatedQ8(enemy.snail.vy);
        enemy.motionState = enemy.facing = enemy.snail.facing;
    } else if (enemy.objectId == 119) {
        DW_PROFILE_SCOPE(profileEnemyCrawler);
        updateCrawler(enemy, false, publishedCameraX, generationCameraY);
    }
    DW_PROFILE_SCOPE(profileEnemyFinalize);
    // World origins (240,176) are even integers, so ties-to-even is
    // unchanged by storing these positions relative to the origin.
    int publishedX, publishedY;
#ifndef DOWNWELL_REFERENCE_ENEMY_UPDATES
    // Only the bat publishes its rounded Q8 position; the others replace it.
    if (enemy.objectId == 113 || enemy.objectId == 111 || enemy.objectId == 112 ||
        enemy.objectId == 119 || enemy.objectId == 117) publishedX = publishedY = 0; else
#endif
    {
        publishedX = (int)downwell::roundGameMakerQ8(enemy.preciseX);
        publishedY = (int)downwell::roundGameMakerQ8(enemy.preciseY);
    }
    if (enemy.objectId == 113) {
        publishedX = (int)downwell::frogPublishedPixel(enemy.frogHorizontal.position,65536);
        publishedY = (int)downwell::frogPublishedPixel(
            enemy.preciseY*5+enemy.gravityPositionRemainder,1280);
    }
    if (enemy.objectId == 111 || enemy.objectId == 112) {
        publishedX = enemy.walker.publishedX;
        publishedY = enemy.walker.publishedY;
    }
    if (enemy.objectId == 119) {
        publishedX = enemy.crawler.pixelX();
        publishedY = enemy.crawler.pixelY();
    }
    if (enemy.objectId == 117) {
        publishedX = EnemyMotionMath::roundPixel(enemy.snail.x);
        publishedY = EnemyMotionMath::roundPixel(enemy.snail.y);
    }
    { DW_PROFILE_SCOPE(profileEnemyPositionPublish);
    if(!enemyLifecycle_.recordOwnsAppearance()&&
       !enemyLifecycle_.integerPosition({enemy.identitySlot,enemy.lifetimeId},enemy,
                                       publishedX+240,publishedY+176)) {
        run_.effectsSucceeded=false;return false;
    }
    }
    enemy.x=publishedX;enemy.y=publishedY;
    if(enemy.objectId==119 &&
       !publishEnemyTransform(enemy,downwell::RunnerTransformField::angle,enemy.crawler.imageDirection*90))return false;
    if (enemy.objectId!=116 && enemy.objectId!=113 && enemy.speedX != 0)
        enemy.facing = enemy.speedX < 0 ? -1 : 1;
    const auto nextSprite = downwell::finishEnemyPresentation(
        {enemy.objectId, enemy.auxiliaryState, enemy.grounded, enemy.speedY < 0,
         enemy.frogHit.remaining != 0, enemy.snailHit.stunned},
        enemy.frogPresentation, enemy.batActivity, enemy.batHit,
        enemy.imagePhase, enemy.imageRemainder);
    { DW_PROFILE_SCOPE(profileEnemyPresentationPublish);
    if(enemy.objectId!=111 && enemy.objectId!=112 && !publishEnemySprite(enemy,nextSprite))return false;
    enemy.spriteId=nextSprite;
    if(enemy.objectId==116 && !downwell::finishBatFields(enemy.batActivity,nextSprite,
        [this,&enemy](int mask){
            if(!enemyLifecycle_.mask({enemy.identitySlot,enemy.lifetimeId},enemy,mask)){
                run_.effectsSucceeded=false;return false;
            }
            enemy.maskId=mask;return true;
        },[this,&enemy](int scale){
            if(!publishEnemyTransform(enemy,downwell::RunnerTransformField::scaleX,scale))return false;
            enemy.facing=scale;return true;
        },[&enemy]{enemy.direction=270;enemy.batDirectionFraction=0;enemy.moveSpeed=512;}))return false;
    if(!publishEnemyImage(enemy,enemy.imagePhase))return false;
    }
    enemy.imageFrame = enemy.imagePhase >> 8;
    return true;
}

bool GameplayWorld::stepBulletRoomEffect(downwell::InstanceHandle key,long generationCameraY,bool& bulletChanged)
{
    auto* bullet=const_cast<BulletState*>(resolveBulletLifetime(key));
    return !bullet||stepBulletEffect(*bullet,generationCameraY,bulletChanged);
}

bool GameplayWorld::stepBulletEffect(BulletState& bullet,long generationCameraY,bool& bulletChanged)
{
    if(!bullet.active||bullet.destroyRequested)return true;
    bulletChanged = true;
#ifndef DOWNWELL_WORLD_ONE_ONLY
    // StartupRuntime's source bullets (withSourceBulletSteps); the shipping
    // world never dispatches them, so it keeps no source motion.
    if(sourceBulletDispatch_){
        if(!bullet.sourceOwned){
            if(bullet.trajectory.initialized||!bullet.sourceMotion.reset(bullet.sourceMotion.x.promoted(),
                bullet.sourceMotion.y.promoted(),bullet.trajectory.zeroSpread))return run_.effectsSucceeded=false;
            bullet.sourceOwned=true;
        }
        const bool ok=sourceBulletDispatch_(sourceBulletContext_,{bullet.identitySlot,bullet.lifetimeId},bullet.sourceMotion);
        return run_.effectsSucceeded=run_.effectsSucceeded&&ok;
    }
#endif
    if(bullet.kind==BulletState::ranged)return stepRangedBullet(bullet,generationCameraY);
    if(bullet.kind==BulletState::laser)return stepLaserBullet(bullet,generationCameraY);
    const long cameraCentreQ12 = 176L * 4096 + generationCameraY * 16;
    bool alive=false;
    if(!downwell::stepMachineGunProjectileChecked(bullet, enemyRandom_,
        [this, &bullet](const downwell::ProjectileSegment& path) {
            bool consumed=false;
            if(!bulletEnemyContact(bullet,path,consumed))return true;
            return consumed;
        }, [this, &bullet](const downwell::ProjectileSegment& path) {
            bool consumed=false;
            if(!bulletSolidContact(bullet,path,consumed))return true;
            return consumed;
        },alive,[this]{return run_.effectsSucceeded;},176,cameraCentreQ12-142L*4096,284,
        [this,&bullet]{
            DW_PROFILE_SCOPE(profileBulletPublication);
            if(!bulletLifecycle_.hasOwner())return true;
            downwell::RunnerImageValue angle;
            if(!downwell::ProjectilePublication::angle(bullet.trajectory.direction,angle)||
                !publishBulletAngle({bullet.identitySlot,bullet.lifetimeId},angle))
                return run_.effectsSucceeded=false;
            return true;
        },!registeredOrdinaryEndStep_))return false;
    if(bulletLifecycle_.hasOwner()){
        DW_PROFILE_SCOPE(profileBulletPublication);
        const downwell::InstanceHandle h{bullet.identitySlot,bullet.lifetimeId};
        downwell::RunnerImageValue x,y;
        if(!downwell::ProjectilePublication::coordinate(bullet.trajectory.x,240,x)||
            !downwell::ProjectilePublication::coordinate(bullet.trajectory.y,176,y)||
            !publishBulletCollisionPosition(h,x,y)){
            run_.effectsSucceeded=false;return false;
        }
    }
    if(!alive){
        const downwell::InstanceHandle h{bullet.identitySlot,bullet.lifetimeId};
        if(bulletLifecycle_.hasOwner()){
            if(!markBulletDestroyed(h))return false;
        }else if(!retireBulletOwnership(bullet))return false;
    }
    return true;
}

GameplayFrame GameplayWorld::step(std::uint8_t packedInput)
{
    if(!sourceBulletDispatch_)for(unsigned i=0;i<bulletSlotEnd_;++i){const auto& b=bullets_[i];
        if(b.identitySlot<bulletCapacity&&b.active&&!b.destroyRequested&&b.sourceOwned){run_.effectsSucceeded=false;return {};}
    }
    if(playerBirthPending_){run_.effectsSucceeded=false;return {};}
    if(collisionPassExecuting_){run_.effectsSucceeded=false;return {};}
    if (run_.levelClearActive || !run_.effectsSucceeded || !generationSucceeded_) return {}; // Result owner uses stepLevelClear.
    advanceCompactHudDraw();
    boneViewLeft_=160+cameraPixelX_;
    boneViewTopQ8_=34L*256+viewCameraYQ8();
    downwell::GameMakerRandom::FrameRefill refill{enemyRandom_};
    if(scriptSpawnInstances_&&scriptSpawnInstances_->size())scriptEffectsBinding_.beginAnimation();
    else scriptEffectsBinding_={};
    if(debrisInstances_&&debrisInstances_->size())debrisBinding_.beginAnimation();
    else debrisBinding_={};
    // Only valid unit-sequence state is admitted through the effect owner.
    {
    DW_PROFILE_SCOPE(profileStandaloneEffectAnimation);
    // Currency has no Animation End callback; only gems present at this
    // boundary participate. Rewards born later in this tick must not advance.
    for(unsigned i=0;i<gemSlotEnd_;++i)
        if(gems_[i].active&&!gems_[i].frozen)gems_[i].motion.animation.advance();
    run_.advanceFlashAnimation();
    run_.advanceSmokeAnimation();
    run_.advanceCorpseExpiryAnimation();
    if(water_.present()){
        for(unsigned i=0;i<aquifer_.clamCount;++i)
            if(aquifer_.clams[i].live)aquifer_.clams[i].advanceAnimation();
        for(unsigned i=0;i<aquifer_.bubbleCount;++i)
            if(aquifer_.bubbles[i].active)aquifer_.bubbles[i].advanceAnimation();
        if(aquifer_.inkCount)aquifer_.advanceInkAnimation();
    }
    sceneryRepaintCount_=catacombRepaintCount_=0;
    (void)advanceCompactSceneryAnimation();
    if(!guns_.empty())(void)advanceCompactGunAnimation();
    // fxTimeShard 238 has no Animation End event.
    if(timeStop_.shards.size()&&!timeStop_.shards.advanceAnimation(timeStop_.shards.beginPhase()))
        run_.effectsSucceeded=false;
    // Nor does objDeadBody 263: its admitted sprites have one frame, so the
    // timeline only wraps within [0, 1) and every draw is frame 0. The
    // compact corpses skip it and keep image_index 0 (W3 fixed point);
    // the registered corpses still advance CorpseAnimation.
    if(blastEnd_)advanceCompactBlastAnimation();
    if(bloodEnd_&&!advanceCompactBloodAnimation())return {};
    advanceCompactDroneAnimation();
    if(balloon_.live&&!advanceCompactBalloonAnimation())return {};
    }
    if(!run_.effectsSucceeded)return {};
    {
    DW_PROFILE_SCOPE(profileRoomAnimation);
    if(roomAnimation_){
        if(!roomAnimation_(roomAnimationContext_)){run_.effectsSucceeded=false;return {};}
    }else{
    for(unsigned i=0;i<bulletSlotEnd_;++i)if(bullets_[i].active){
        if(!advanceBulletAnimation(bullets_[i])){run_.effectsSucceeded=false;return {};}
    }
    // Runner advances existing instances' animation before Begin Step/alarms.
    // In particular, an Alarm/Step frame reset must not then be advanced again.
    for (unsigned i=0;i<enemyCount_;++i) if (enemies_[i].active&&!enemies_[i].frozen) {
        auto& enemy=enemies_[i];
        if(enemy.objectId==132){
            if(!advanceAquiferSquidImage(enemy))return {};
        }else{
            enemy.advanceImage();
            if(!publishEnemyImage(enemy,enemy.imagePhase))return {};
        }
    }
    }
    // Compact bones (C1.4) keep their own animation.
    if(compactBoneEnd_)advanceCompactBoneAnimation();
    }
    DW_PROFILE_PHASE(profilePlayer);
    // Wrappers own a runtime pointer; rebind after any host-side runtime copy.
    if (solidResolver_) configureSolidResolver(solidResolver_, solidResolverContext_, segmentResolver_, maskResolver_,wallContactResolver_,platformContactResolver_,solidCorners_,solidContactResolver_);
    if (landingResolver_) configureLandingResolver(landingResolver_, landingResolverContext_);
    // camera_get_view_y reads the runner's published cache, not camMain.y.
    // Normal following refreshes before Draw; post-Step refresh is dirty-only.
    const long generationCameraY = viewCameraYQ8();
    const int publishedCameraX = cameraPixelX_;
    const int oldAmmo = player_.ammo();
    const int oldAmmoCapacity = player_.ammoCapacity();
    const int oldHealth = health_;
    const int oldHealthMaximum = healthMaximum();
    const unsigned oldHeartPieces = healthReserve().pieces;
    const unsigned oldCurrency = currencyAccount_.currency;
    const unsigned oldGemStreak = currencyAccount_.streak;
    const unsigned oldShots = player_.shots();
    const int ammoBeforeStep=player_.ammo(); // scrShotSound reads stammo before the charge is spent
    bool bulletChanged = false;
    unsigned destroyedBlockCount = 0;
    int destroyedBlockX[destroyedCapacity] = {0};
    int destroyedBlockY[destroyedCapacity] = {0};

    ++tick_;
#ifdef DOWNWELL_INVULNERABLE
    // Debug INVULNERABLE only (never in a shipping build): hits still land
    // and show, but health is restored each tick, so a bot can survey levels.
    if(health_>0&&health_<run_.combo.healthReserve.maximum)health_=run_.combo.healthReserve.maximum;
#endif
    firedThisStep_=false;
    // W2.3: the audio clock of this source step (see SoundVoices).
    run_.soundRequests.setTick(tick_);
    run_.startRechargeSounds(player_);
    if(!applyRechargeEffects())return {};
    run_.voices.advance();
    // objControlerN (37) runs after objPlayer_n (35), so it sees this
    // update's pTimeStop. Apply the previous value here; the player's
    // transition below corrects the streak timer on the frames it changes.
    const auto streakBeforeStep=currencyAccount_.streak;
    const auto streakTimerBeforeStep=currencyAccount_.timer;
    const bool stoppedBeforeStep=stopped();
    currencyAccount_.beginStep(false,stoppedBeforeStep);
    {
        // scrControlBeginstepCheck: sfxGemBoostEnter on reaching gem high,
        // sfxGemBoostEnd on leaving it unless dead.
        const bool wasHigh=run_.gemHigh;
        run_.selectWeaponLevel(currencyAccount_);
        if(run_.gemHigh&&!wasHigh)run_.soundPlay(158,90,false,true);
        else if(!run_.gemHigh&&wasHigh&&!death_.active)run_.soundPlay(160,90,false,true);
    }
    run_.consumables.beginStep(player_, health_, run_.combo.healthReserve);
    if(!checkKnifeAndFork())return {};
    downwell::Input input = downwell::unpackReplayInput(packedInput);
    run_.results.beginStep(input,encounterInput_?&encounterInput_->publication():nullptr);
    run_.playResultsStepSounds();
    // objPlayer_n Begin Step advances activatey once, before gravity/motion.
    // Native camera offsets map to world view bottom 318 + cameraY.
    const auto activation = downwell::advanceMainRoomActivationChecked(activationY_,
        318L * 256L + viewCameraYQ8(), enemyCount_ + aquifer_.bubbleCount,
        [this](unsigned i) {
            if(i>=enemyCount_){
                const auto& b=aquifer_.bubbles[i-enemyCount_];
                return downwell::ActivationInstance{b.objectId(),b.active?downwell::ContactBounds{}:b.bounds(run_.hardMode),
                    b.active,b.live};
            }
            const auto& enemy = enemies_[i];
            if (enemy.active || !enemy.activationPending)
                return downwell::ActivationInstance{enemy.objectId, {}, enemy.active, enemy.activationPending};
            const auto bounds = downwell::contactWorldBounds({(enemy.x + 240L) * 256, (enemy.y + 176L) * 256,
                enemy.objectId == 117 ? enemy.motionState : enemy.facing,
                enemy.imageScaleY(), downwell::enemyContactMask(enemy.objectId, enemy.spriteId,enemy.maskId)});
            return downwell::ActivationInstance{enemy.objectId, bounds,
                                               enemy.active, enemy.activationPending};
        },
        [this](unsigned i) {
            if(i>=enemyCount_){
                aquifer_.activateBubble(aquifer_.bubbles[i-enemyCount_]);
                return true;
            }
            if (!publishEnemyActivation(enemies_[i],true)) return false;
            enemies_[i].active = true;
            enemies_[i].activatedTick = tick_;
            enemies_[i].activationPending = false;
            return true;
        }, true);
    if(!activation.succeeded){run_.effectsSucceeded=false;return {};}
    // scrPlayerShootN captures instance x/y before this Begin Step moves xx/yy.
    const int muzzleX = (int)downwell::roundGameMakerQ8(player_.offsetXFixed());
    const int muzzleY = (int)downwell::roundGameMakerQ8(player_.offsetYFixed()) + 4;
    struct HeadBreakContext {
        GameplayWorld* runtime;
    } headBreak = {this};
    player_.configureBreakBoxResolver([](void* opaque, long x, long y, bool& found) {
        auto& context = *static_cast<HeadBreakContext*>(opaque);
        auto& runtime = *context.runtime;
        downwell::PlayerBoxContact::Bounds bounds;
        if(!downwell::PlayerBoxContact::prepare(x,y,240,176,bounds))return false;
        for (unsigned i = 0; i < runtime.breakableCount_; ++i) {
            Breakable& box = runtime.breakables_[i];
            if(!box.active||box.destroyRequested)continue;
            bool hit=false;
            if(!downwell::PlayerBoxContact::testPrepared(bounds,box.x+240,box.y+176,hit))return false;
            if (hit) {
                box.state.wallHp=0; // scrWallCol leaves destruction to Step.
                runtime.observeBoxHealth(box);
                found=true;
                return true;
            }
        }
        found=false;return true;
    }, &headBreak);
    if(gunsActive_()){
        const auto& gun=currentGun();
        player_.configureGun(gun.consumption,gun.rof,gun.delayKill,gun.recoilFifths);
    }
    // scrPlayerShootN's emitSmoke reads global.plx/ply from before this Step.
    const unsigned emptyShotsBefore=player_.emptyShots(),emptyMessagesBefore=player_.emptyMessages();
    const unsigned landingsBefore=player_.landings();
    const int emptyX=240+int(downwell::roundGameMakerQ8(player_.offsetXFixed()));
    const int emptyY=176+int(downwell::roundGameMakerQ8(player_.offsetYFixed()));
    // scrPlayerInit reads pugRocket at each room's player Create; no grant
    // happens inside a room.
    player_.setRocketJump(run_.upgrades.levels[18]!=0);
    player_.setBallooning(balloonHeld());
    player_.setJetpack(run_.upgrades.levels[22]!=0);
    // objPlayer_n Begin Step: the jetpack loop follows last Step's jetpacking
    // (soundPlay(343, 80, 1, 1) once; stopped and forgotten otherwise).
    if(player_.jetpacking()){if(jetSound_<0)jetSound_=run_.soundPlay(343,80,true,true);}
    else if(jetSound_>=0){run_.stopSound(jetSound_);jetSound_=-1;}
    // The garden's napping or teleported player keeps out of the Step.
    const bool playerSteps=!gardenRoom_||gardenPlayerActive();
    if(water_.present())player_.configureWaterContact([](void* self,PlayerMotion& player,bool dead){
        return static_cast<GameplayWorld*>(self)->checkAquiferWater(player,dead);
    },this);
    PlayerMotionDelta motion = !playerSteps ? PlayerMotionDelta{} : downwell::stepGameplayPlayer(player_, death_, run_,
        currencyAccount_, health_, enemyRandom_, input, 240, 176,
        cameraMotion_.pixelX() - 80, cameraMotion_.pixelY() - 142,gardenControlsLocked_,
        [this](int x,int y){return publishPlayerPosition(x,y);},
        [this](int value){
            if(!playerLifecycle_.integerTransform(playerHandle(),playerInstance_,downwell::RunnerTransformField::scaleX,
                    value,{0x3f800000u},0xffffffu))return false;
            playerInstance_.scaleX=value;return true;
        },[this](downwell::RunSession& run,int x,int y,int facing,bool& hit){
            if(!playerLifecycle_.hasPlaceMeeting())return run.playerGoalContactPixels(x,y,facing,hit);
#ifdef DOWNWELL_WORLD_ONE_ONLY
            // Only the host's registered owner binds this query.
            (void)hit;return false;
#else
            return playerInstance_.lifetimeId&&playerLifecycle_.placeMeeting(playerHandle(),playerInstance_,255,
                downwell::MotionBinary64::fromInteger(playerInstance_.x),
                downwell::MotionBinary64::fromInteger(playerInstance_.y),hit);
#endif
        },[this](const PlayerMotion& motion,int x,int y){
            if(!playerTimeTransition_)return !compactTimeStop()||beginCompactTimeStop(x,y);
            return run_.effectsSucceeded&&
                playerTimeTransition_(playerTimeContext_,playerInstance_,motion,x,y)&&run_.effectsSucceeded;
        },[this](PlayerMotion& motion){
            return run_.playPlayerSounds(motion,enemyRandom_,death_.active,[this]{return playerFloorMaterial();},
                run_.timeStopped||gardenRoom_, // fullStepGain: pTimeStop || groundRoom()
                [this](PlayerMotion& player){
                    return compactRocketJump(240+int(downwell::roundGameMakerQ8(player.rocketX())),
                        176+int(downwell::roundGameMakerQ8(player.rocketY())),
                        240+int(downwell::roundGameMakerQ8(player.frameStartXFixed())),
                        176+int(downwell::roundGameMakerQ8(player.frameStartYFixed())));
                },[this](PlayerMotion&,downwell::GameMakerRandom&){
                    return createAquiferBubble(playerInstance_.x,playerInstance_.y,false)&&
                        createAquiferBubble(playerInstance_.x,playerInstance_.y,false);
                });
        });
    if(water_.present())player_.configureWaterContact(nullptr,nullptr);
    player_.configureBreakBoxResolver(nullptr, nullptr);
    if(!run_.effectsSucceeded)return {};
    if(run_.shops.allocatedCount)createCompactShopSpeech();
    // levelBeginCue at an airborne landing precedes comboDone (scrWallCol).
    if(player_.landings()!=landingsBefore&&!gardenRoom_)compactLevelBeginCue(); // not in ground rooms
    if(run_.combo.completion.rewardCreated&&!createCompactComboReward())return {};
    if(run_.combo.completion.momentDelay)compactMomentDelay(); // comboDone
    // objJumpFx 95 and objJumpSmallerFx 94: image_speed 0.5, destroyed at
    // Animation End, no RNG. The smaller puff draws itself and a mirrored
    // copy (62094) unless emitTo selects one side.
    for(unsigned i=0;playerSteps&&i<player_.dustCount();++i){
        const auto& d=player_.dust(i);
        const auto x=downwell::Fixed16::fromInteger(240+int(downwell::roundGameMakerQ8(d.x)));
        const auto y=downwell::Fixed16::fromInteger(176+int(downwell::roundGameMakerQ8(d.y)));
        if(d.jump){if(!compactCosmeticEffect(x,y,95,half,0))return {};continue;}
        if(d.emitTo!=1&&!compactCosmeticEffect(x,y,94,half,0))return {};
        if(d.emitTo!=-1&&!compactCosmeticEffect(x,y,62094,half,0))return {};
    }
    // The first empty shot since landing: scrRisingText(plx, ply, "EMPTY!").
    // A full notice pool drops the cosmetic text.
    if(player_.emptyMessages()!=emptyMessagesBefore)
        if(auto* n=downwell::CompactGuns::append(guns_.notices,guns_.noticeEnd)){
            *n={};n->live=true;n->empty=true;n->x=emptyX;n->y=long(emptyY)<<16;n->birth=tick_;
        }
    // Empty charge: emitSmoke(plx, ply+4, 315, 4) and (225, 4). The puffs
    // follow the whole player Step here; the shot is its last RNG user.
    if(player_.emptyShots()!=emptyShotsBefore&&compactDamageEffectsAdmitted){
        using Q=downwell::Fixed16;
        const Q x=Q::fromInteger(emptyX),y=Q::fromInteger(emptyY+4);
        static const int directions[]={315,225};
        for(int direction:directions)
            if(!run_.smokeEffects.emitDirected(x,y,Q::fromInteger(direction),Q::fromInteger(4),enemyRandom_))
                {run_.effectsSucceeded=false;return {};}
    }
    if(player_.emptyShots()!=emptyShotsBefore)run_.soundPlay(26,90,false,true); // sfxGunEmpty
    if(!applyRechargeEffects())return {}; // the landing's scrWallCol recharge
    if(stopped()!=stoppedBeforeStep){
        currencyAccount_.streak=streakBeforeStep;currencyAccount_.timer=streakTimerBeforeStep;
        currencyAccount_.beginStep(false,stopped());
    }
    if (player_.shots() != oldShots) firedThisStep_=true; // scrPlayerShootN: pFired = 1
    if (player_.shots() != oldShots && gunsActive_()) {
        playShotSound(ammoBeforeStep);
        if(!firePlayerGun(muzzleX,muzzleY-4,muzzleX,muzzleY))return {};
        // The shot that spends the last charge: soundPlay(26, 90, 0, 1).
        if(player_.ammo()==0)run_.soundPlay(26,90,false,true);
        bulletChanged=true;
    } else if (player_.shots() != oldShots) {
        playShotSound(ammoBeforeStep);
        const int muzzleOffset = emitter_.nextOffset();
        // Marked records remain resolvable until Draw cleanup; never compact
        // them away merely because gameplay/rendering has stopped using them.
        BulletState* allocated=allocateBullet();
        if(!run_.effectsSucceeded)return {};
        if(allocated){ // else dropped from a full pool
        BulletState& bullet=*allocated;
        const unsigned identity=bullet.identitySlot;
        bullet.x = muzzleX + muzzleOffset;
        bullet.y = muzzleY;
        bullet.gemHigh = run_.gemHigh;
        bullet.damage = downwell::machineGunProfile(bullet.gemHigh).damage;
        bullet.sprite = downwell::machineGunProfile(bullet.gemHigh).sprite;
        bullet.animation = {};
        bullet.trajectory.reset(bullet.x, bullet.y, run_.upgrades.levels[12] != 0);
        const downwell::InstanceHandle handle{identity,bullet.lifetimeId};
        if(
#ifndef DOWNWELL_WORLD_ONE_ONLY
            !bullet.sourceMotion.reset(downwell::MotionBinary64::fromInteger(bullet.x+240),
                downwell::MotionBinary64::fromInteger(bullet.y+176),bullet.trajectory.zeroSpread)||
#endif
            !bulletLifecycle_.birth(handle,bullet)||
            !bulletLifecycle_.sprite(handle,bullet,downwell::machineGunProfile(bullet.gemHigh).sprite)){
            run_.effectsSucceeded=false;return {};
        }
        bulletChanged = true;
        }
    }

    // Alarms follow Begin Step movement, before builder Step/Create events.
    // Runner 0x50dc89 reconciles pending room membership after the complete
    // Begin Step dispatcher, not after each individual activation request.
    if(ditherAbove_&&!ditherAbove_->beginStepPublishedPixels(cameraMotion_.pixelX(),[&]{return cameraMotion_.pixelY();},
        ditherLowSpec_,ditherEnding_)){run_.effectsSucceeded=false;return {};}
    if(!reconcilePhase(PhaseBoundary::beginStep))return {};
    const auto damageNumberAlarmPhase=run_.damageNumbers.beginPhase();
    // Object 221 Alarm 0 only destroys itself: no RNG or cross-family effects.
    run_.advanceDamageNumberAlarm(damageNumberAlarmPhase,0);
    if(downwell::AlarmBank::advanceValue(cameraShakeAlarm_))cameraMotion_.stopShake();
    advanceEnemyAlarms();
    if(run_.effectsSucceeded&&gunsActive_()&&!advanceCompactGunAlarms())return {};
    if(drone_.live&&!advanceCompactDroneAlarm())return {};
    // fxRisingText 212 Alarms 0 and 1; no RNG, no cross-family effects.
    if(shopSpeechLive_)for(unsigned index=0;index<2;++index)
        for(auto& r:shopSpeech_)if(r.rise.live&&!r.rise.alarmEvent(index))--shopSpeechLive_;
    if(water_.present()){
        for(unsigned i=0;i<aquifer_.clamCount;++i){
            auto& clam=aquifer_.clams[i];
            if(clam.live&&downwell::AlarmBank::advanceValue(clam.stunAlarm))clam.stunned=false;
        }
        for(unsigned i=0;i<aquifer_.bubbleCount;++i)
            if(aquifer_.bubbles[i].active)++aquifer_.bubbles[i].age;
        if(playerInstance_.lifetimeId&&!advanceAquiferOxygenAlarms())return {};
    }
    if(!reconcilePhase(PhaseBoundary::alarm))return {};
    const auto aquiferStepLastSerial=aquifer_.serial;
    currencyStepOrder_.clear();
    if(currencyInstances_&&currencyInstances_->size()&&(!currencyOrderCapture_||!currencyEventDispatch_||
        !currencyOrderCapture_(currencyOrderContext_,currencyStepOrder_))){run_.effectsSucceeded=false;return {};}
    const auto smokeStepPhase=run_.smokeEffects.beginPhase();
    const auto damageNumberStepPhase=run_.damageNumbers.beginPhase();
    // Original Step takes one creation cutoff before any object handler.
    // Boxes are stable slots with monotonic lifetimes, so a prefix and ceiling
    // exclude both generation births and replacements without a handle array.
    const unsigned boxStepEnd=breakableCount_;
    const std::uint32_t boxStepLastLifetime=nextBreakableLifetimeId_-1;
    const std::uint32_t bulletStepLastLifetime=nextBulletLifetimeId_-1;
    const std::uint32_t gemStepLastLifetime=nextGemLifetimeId_-1;
    const auto compactEffectStepPhase=compactEffects_.beginPhase();
    const auto compactDebrisStepPhase=compactDebris_.beginPhase();
    const bool aquiferCombat=run_.stage.area==3;
    const auto shardStepPhase=timeStop_.shards.beginPhase();
    const auto corpseStepPhase=compactCorpses_.beginPhase();
    const std::uint32_t blastStepLastSerial=blastSerial_;
    if(!captureEnemyStepOrder())return {};
    if(playerChildrenStarted_&&!publishPlayerFallDepth())return {};
    if(skeletonBoneSteps_&&!skeletonBoneSteps_(skeletonBoneContext_,-1)){
        run_.effectsSucceeded=false;return {};
    }
    if(debrisStepDispatch_){
        debrisStepOrder_.clear();debrisStepPhase_=ownedDebrisEffects_.beginPhase();
        if(!debrisOrderCapture_(debrisOrderContext_,debrisStepOrder_)){run_.effectsSucceeded=false;return {};}
        debrisStepOrder_.sort();
    }
    // Capture before ordinary Step: later births must not inherit a turn.
    // This family's monotonic generation is its registration order, not its
    // numeric VM ID. Reused storage slots must not reorder two live covers.
    downwell::InstanceHandle entryStep[downwell::GameplayEntryDithers::capacity]{};
    unsigned entryStepCount=0;
    if(entryDithers_){
        if(!entryDithers_->valid()){run_.effectsSucceeded=false;return {};}
        for(unsigned i=0;i<downwell::GameplayEntryDithers::capacity;++i){
            const auto key=entryDithers_->handle(i);const auto* r=entryDithers_->find(key);
            if(r&&r->active&&!r->destroyRequested)entryStep[entryStepCount++]=key;
        }
        if(entryStepCount==2&&entryStep[0].generation>entryStep[1].generation){
            const auto first=entryStep[0];entryStep[0]=entryStep[1];entryStep[1]=first;
        }
    }
    // objPlayer_n Step (35) runs scrAimControl before camMain (64).
    if(gunsActive_()){
        const auto& gun=currentGun();
        if(input.left){aimAngle_-=gun.aimAcceleration;if(aimAngle_>0)aimAngle_-=gun.aimDeceleration;}
        if(input.right){aimAngle_+=gun.aimAcceleration;if(aimAngle_<0)aimAngle_+=gun.aimDeceleration;}
        if(!input.left&&!input.right){
            if(aimAngle_)aimAngle_-=aimAngle_>0?gun.aimDeceleration:-gun.aimDeceleration;
            if(aimAngle_>-2&&aimAngle_<2)aimAngle_=0;
        }
        if(aimAngle_>gun.aimLimit)aimAngle_=gun.aimLimit;
        if(aimAngle_<-gun.aimLimit)aimAngle_=-gun.aimLimit;
    }
    DW_PROFILE_PHASE(profilePlayer);
    int scrollDelta = 0;
    int cameraXDelta = 0;
    if (followCamera_) {
        const int oldCameraSteadyX = cameraSteadyX_;
        DW_PROFILE_SCOPE(profileCamera);
        const int oldCameraPixelY = cameraPixelY_;
        if (gardenRoom_) {
            // objPlayer_n Begin Step's instance_place(xx, yy, camLocker)
            // sets global.pCamFocus for camMain's Step.
            const int px = 240 + player_.offsetX(), py = 176 + player_.offsetY();
            const long focus[2] = {downwell::GardenGround::lockerX * 256L, gardenLockerY_};
            cameraMotion_.stepFree(240L * 256 + player_.offsetXFixed(), 176L * 256 + player_.offsetYFixed(),
                player_.facing(), player_.speedXFixed() != 0, dead(),
                downwell::GardenGround::inLocker(px, py) ? focus : nullptr);
        } else
        cameraMotion_.step(240L * 256 + player_.offsetXFixed(),
                           176L * 256 + player_.offsetYFixed(), dead(),
                           run_.sideCameraLockers.overlaps(cameraMotion_));
        cameraMotion_.sampleShake(enemyRandom_);
        cameraPixelX_ = cameraMotion_.pixelX() - 240;
        // The frame reports the steady view: a shake moves only the display.
        cameraSteadyX_ = cameraMotion_.steadyPixelX() - 240;
        cameraXDelta = cameraSteadyX_ - oldCameraSteadyX;
        cameraY_ = (cameraMotion_.y - 176L * 4096) / 16;
        cameraPixelY_ = cameraMotion_.pixelY() - 176;
        scrollDelta = cameraPixelY_ - oldCameraPixelY;
        motion.deltaY -= scrollDelta;
    } else if ((tick_ & 1u) == 0) {
        scrollDelta = 1;
    }
    if (scrollDelta != 0) {
        int origin = (int)ringOrigin_ + scrollDelta;
        origin %= (int)ringHeight;
        if (origin < 0) origin += (int)ringHeight;
        ringOrigin_ = (unsigned)origin;
    }

    // Step's object table is ascending: camMain (64), objBuilder (65),
    // objEnterDither (73). All family cutoffs above precede the builder's births.
    if (generationStep_ && generationSucceeded_) {
        DW_PROFILE_SCOPE(profileGeneration);
        const long bottom = generationCameraY + 318L * 256L;
        const int bottomCeiling = bottom >= 0 ? (int)((bottom + 255) / 256)
                                              : -(int)((-bottom) / 256);
        const auto generate=[&]{return generationStep_(generationContext_, *this,
                                                      enemyRandom_, bottomCeiling);};
        generationSucceeded_ = builderController_?builderController_->withGeneration(generate):generate();
        if (!generationSucceeded_) return {};
    }

    // camMain publishes round(xxFinal) to x before this VM read, not its
    // fractional Q12 easing accumulator (nor the view's left edge). Full source camera
    // arithmetic and source-ordered native controller births remain separate.
    for(unsigned i=0;i<entryStepCount;++i){
        const auto key=entryStep[i];
        if(!entryDithers_->find(key))continue;
        if(!entryDithers_->step(key,[&](downwell::RunnerImageValue& x){
            return x.assignInteger(cameraMotion_.pixelX());
        })){run_.effectsSucceeded=false;return {};}
    }
    if(compactEntryLive_&&!compactEntry_.step([&](downwell::RunnerImageValue& x){
        return x.assignInteger(cameraMotion_.pixelX());
    })){run_.effectsSucceeded=false;return {};}

    // Spawner 78 follows builder/entry work and precedes breakable Step.
    if(compactSpawnerLive_&&!stepCompactSpawner(generationCameraY))return {};
    if(skeletonBoneSteps_&&!skeletonBoneSteps_(skeletonBoneContext_,92)){
        run_.effectsSucceeded=false;return {};
    }
    // objBox_n (92) observes health after player Begin Step and before bullet
    // Step (261). A bound source adapter also runs healthy boxes' alarmStop.
    // The unbound path retains the old destruction boundary until all effect,
    // audio and time-stop owners can be supplied by the gameplay scene.
    // Healthy boxes' Step is alarmStop(0): it only matters while stopped.
    if(stopped()&&!boxStepDispatch_.bound()&&!holdStoppedBoxAlarms())return {};
    unsigned boxStepLimit=boxStepEnd;
#ifndef DOWNWELL_REFERENCE_ENEMY_UPDATES
    // Unbound, the Step only destroys exhausted boxes; none has been yet.
    if(!boxStepDispatch_.bound()&&!boxesMayBeExhausted_)boxStepLimit=0;
#endif
    for(unsigned i=0;i<boxStepLimit&&i<breakableCount_;++i){
        auto& box=breakables_[i];
        if(!box.lifetimeId||box.lifetimeId>boxStepLastLifetime||!box.active||box.destroyRequested)continue;
        if(boxStepDispatch_.bound()){
            const downwell::InstanceHandle key{i,box.lifetimeId};
            const bool ok=boxStepDispatch_.step(key);
            const auto* retained=findBreakable(key);
            if(retained&&retained->destroyRequested){
                ++blocksDestroyed_;
                if(destroyedBlockCount==destroyedCapacity){run_.effectsSucceeded=false;return {};}
                destroyedBlockX[destroyedBlockCount]=retained->x;
                destroyedBlockY[destroyedBlockCount++]=retained->y;
            }
            if(!ok||!run_.effectsSucceeded){run_.effectsSucceeded=false;return {};}
            continue;
        }
        if(!box.state.exhausted())continue;
        if(destroyedBlockCount==destroyedCapacity){run_.effectsSucceeded=false;return {};}
        const int boxX=box.x,boxY=box.y;
        // Healthy boxes only ran alarmStop(0) above.
        if(compactRoomEffectsAdmitted){if(!stepCompactBox(i))return {};}
        else if(!markBreakableDestroyed({i,box.lifetimeId}))return {};
        destroyedBlockX[destroyedBlockCount]=boxX;
        destroyedBlockY[destroyedBlockCount++]=boxY;
        ++blocksDestroyed_;
    }

    // spikeTrap (102) follows the boxes (C1.2).
    if(scenery_.trapEnd&&!stepSpikeTraps())return {};
    // GunModule (109) follows the boxes, before the enemies (111-119).
    if(guns_.moduleEnd&&!stepGunModules())return {};
    // Existing native families follow their source object table order. This
    // does not admit the omitted actor/effect handlers or replace legacy
    // bullet contacts with the original Collision event pass.
    DW_PROFILE_PHASE(profileEnemyMotion);
    for (unsigned i=0;i<enemyStepOrder_.size();++i){
        if(skeletonBoneSteps_&&!skeletonBoneSteps_(skeletonBoneContext_,enemyStepOrder_.object(i))){
            run_.effectsSucceeded=false;return {};
        }
        if(!stepEnemyRoomEffect(enemyStepOrder_.handle(i),publishedCameraX,generationCameraY))return {};
    }
    bumpCompactFrogs();
    if(!bumpCompactSkulls())return {};
    // squidInk (133) follows the enemy Steps. Alarm births already have a
    // turn, while children from a death Step wait for the next update.
    for(unsigned i=0;i<aquifer_.inkCount;++i){
        auto& ink=aquifer_.ink[i];
        if(ink.serial>aquiferStepLastSerial)break;
        ink.step(!stopped()||timeStopBound(ink.bounds(),ink.x()));
    }
    // parentMovingFx (220) follows the enemies, before damage numbers (221).
    if(compactEffects_.movingCount()&&!compactEffects_.stepMoving(compactEffectStepPhase,
        [this](const CompactEffects::Effect& fx,bool& moving){
            if(fx.spriteId==119&&fx.turn==1){ // Squid's vertical turn flash, rotated mask 119.
                moving=timeStopBound({fx.x-8,fx.x+9,fx.y-79,fx.y+79},fx.x);
                return true;
            }
            moving=!stopped()||timeStopBound(fx.spriteId,fx.x,fx.y);return true;
        })){
        run_.effectsSucceeded=false;return {};
    }

    // Flush remaining registered enemies and blood before damage numbers.
    if(skeletonBoneSteps_&&!skeletonBoneSteps_(skeletonBoneContext_,221)){
        run_.effectsSucceeded=false;return {};
    }

    DW_PROFILE_PHASE(profileEnemyContact);
    run_.stepDamageNumbers(damageNumberStepPhase);
    // fxBlood 223 follows the damage numbers (221).
    if(bloodEnd_&&!stepCompactBlood())return {};
    if(skeletonBoneSteps_&&!skeletonBoneSteps_(skeletonBoneContext_,226)){
        run_.effectsSucceeded=false;return {};
    }
    run_.stepSmoke(smokeStepPhase,enemyRandom_);
    if(!run_.effectsSucceeded)return {};
    if(timeStop_.shards.size()&&!stepTimeShards(shardStepPhase))return {};
    // Time shards (238) follow all smoke (225), before currency (248).
    if(skeletonBoneSteps_&&!skeletonBoneSteps_(skeletonBoneContext_,248)){
        run_.effectsSucceeded=false;return {};
    }
    for(unsigned i=0;i<currencyStepOrder_.size();++i){
        const auto key=currencyStepOrder_.handle(i);const auto* r=currencyInstances_->find(key);
        if(!r||!r->active||r->destroyRequested)continue;
        bool eligible=false;
        if(!currencyStepEligible_||!currencyStepEligible_(currencyOrderContext_,key,eligible)){
            run_.effectsSucceeded=false;return {};
        }
        if(!eligible)continue;
        if(!currencyEventDispatch_||!currencyEventDispatch_(currencyEventContext_,key,CurrencyPhase::step,0)){
            run_.effectsSucceeded=false;return {};
        }
    }
    DW_PROFILE_PHASE(profileGems);
    for (unsigned gemIndex = 0; gemIndex < gemSlotEnd_; ++gemIndex) {
        GemState& gem = gems_[gemIndex];
        if (!gem.active||gem.lifetimeId>gemStepLastLifetime)
            continue;
        // objCurrency's stopped branch: image_speed 0, alarms held and
        // obtainable set; the dflash toggle still runs. Attracted gems home.
        gem.frozen=!gem.attracted&&!timeStopBound(gem.large?134:133,gem.x+240,gem.y+176);
        if(gem.frozen){
            gem.motion.lifetime.freeze();
            if(run_.collectFrozenCurrency(gem.motion,gem.large,static_cast<unsigned>(gem.amount),player_,currencyAccount_)
               ==downwell::CurrencyStepResult::collected)gem.active=false;
            continue;
        }
        const auto result = run_.collectCurrency(gem.motion, gem.large, static_cast<unsigned>(gem.amount),
            player_, currencyAccount_,
            [this](int x, int y) { return solidResolver_ && solidResolver_(solidResolverContext_, x, y); }, enemyRandom_,
            boneViewTopQ8_-176L*256,water_.point(gem.x+240,gem.y+176));
        if (result != downwell::CurrencyStepResult::alive) {
            gem.active = false;
            continue;
        }
        gem.age = gem.motion.lifetime.age;
        gem.preciseX = downwell::GemMotion::q8(gem.motion.x);
        gem.preciseY = downwell::GemMotion::q8(gem.motion.y);
        gem.speedX = downwell::GemMotion::q8(gem.motion.vx);
        gem.speedY = downwell::GemMotion::q8(gem.motion.vy);
        gem.attracted = gem.motion.attracted;
        gem.x = downwell::GemMotion::rounded(gem.motion.x);
        gem.y = downwell::GemMotion::rounded(gem.motion.y);
    }

    if(!applyRechargeEffects())return {}; // scrGainGem's scrRechargeGem
    // objDrone 249 follows currency (248).
    stepCompactDrone();
    // decoyBalloon 256 follows the Drone, before the usual bullet (261).
    if(balloon_.live&&!stepCompactBalloon())return {};
    // A shot born in player Begin Step is eligible here; one born during this
    // ordinary Step is not. Currency (248) precedes the usual bullet (261).
    const auto stepCompactBullets=[&]{
        DW_PROFILE_PHASE(profileBullets);
        for(unsigned bulletIndex=0;bulletIndex<bulletSlotEnd_;++bulletIndex)
            if(bullets_[bulletIndex].lifetimeId<=bulletStepLastLifetime&&
                !stepBulletEffect(bullets_[bulletIndex],generationCameraY,bulletChanged))return false;
        return true;
    };
    if(!aquiferCombat&&!stepCompactBullets())return {};

    // bulletCasing (267) follows the bullets (260/261).
    if(guns_.casingEnd&&!stepCasings())return {};
    DW_PROFILE_PHASE(profileLifecycle);
    // Corpse/bone/blast (263/269/276) follow usual bullets, before debris 370.
    if(skeletonBoneSteps_&&!skeletonBoneSteps_(skeletonBoneContext_,370)){
        run_.effectsSucceeded=false;return {};
    }
    // Compact objDeadBody 263, then Scattered16/gemChunk/TorchFire/Torch
    // (289-296), then compact debris 370.
    if(compactCorpses_.size()&&!stepCompactCorpses(corpseStepPhase))return {};
    // bulletEnmBone 269 follows objDeadBody 263.
    if(compactBoneEnd_&&!stepCompactBones())return {};
    // bulletExplosion1 272, explosionSmall 274 and bulletBlast 276.
    if(blastEnd_&&!stepCompactBlasts(blastStepLastSerial))return {};
    if(aquifer_.clamCount&&!stepClams(aquiferStepLastSerial))return {};
    if(!scenery_.empty()&&!stepCompactScenery())return {};
    if(compactDebris_.size()&&!stepCompactDebris(compactDebrisStepPhase)){run_.effectsSucceeded=false;return {};}
    if(debrisStepDispatch_)for(unsigned i=0;i<debrisStepOrder_.size();++i){
        const auto key=debrisStepOrder_.handle(i);
        const auto* record=debrisInstances_?debrisInstances_->find(key):nullptr;
        if(!record||!record->active||record->destroyRequested)continue;
        if(!debrisStepDispatch_(debrisStepContext_,key)){run_.effectsSucceeded=false;return {};}
    }
    // moduleText (373) and itemNotif (374) follow debris (370).
    if((guns_.textEnd||guns_.noticeEnd||shopSpeechLive_)&&!stepModuleTexts())return {};
    if(skeletonBoneSteps_&&!skeletonBoneSteps_(skeletonBoneContext_,0x7fffffff)){
        run_.effectsSucceeded=false;return {};
    }
    // Only discard inactive tails; holes stay in creation order until the
    // existing stable compaction at the next birth. Never reorder live slots.
    while (bulletSlotEnd_ && bullets_[bulletSlotEnd_-1].identitySlot>=bulletCapacity) --bulletSlotEnd_;
    while (gemSlotEnd_ && !gems_[gemSlotEnd_-1].active) --gemSlotEnd_;
    run_.exitDither.step(34 + downwell::floorQ8Coordinate(generationCameraY), 284);
    if(aquifer_.bubbleCount&&!stepAquiferBubbles(aquiferStepLastSerial,34+downwell::floorQ8Coordinate(generationCameraY)))
        return {};
    // Moving the followed instance does not dirty the camera cache. End Step
    // still reads the previous Draw's view, including after a Collision snap.
    const long viewTop = 34L * 4096 + generationCameraY * 16;
    if(!reconcilePhase(PhaseBoundary::step))return {};
    if(water_.present()&&!water_.step(run_.hardMode,[this](const auto& bounds,bool& hit){
        return compactCorpseContact(bounds,false,hit);
    })){run_.effectsSucceeded=false;return {};}
    // Collision work follows the complete ordinary Step and membership flush.
    // These retained adapters still need replacement by the mixed source pass.
    run_.collideSmokeWalls([&](const downwell::ContactBounds& bounds,auto emit){
        unsigned count=0;
        if(wallContactResolver_ && !wallContactResolver_(solidResolverContext_,bounds,~0u,count))return false;
        for(unsigned i=0;i<count;++i)if(!emit())return false;
        return true;
    });
    if(!run_.effectsSucceeded)return {};
    // GunModule's Collision with objPlayer_n (object 109 before the enemies).
    if(guns_.moduleEnd&&!collideGunModules())return {};
    if (!downwell::stepEnemyContacts(enemyCount_, player_, health_, invulnerability_,
        run_.kills, run_.combo.state, run_.upgrades.levels[7] != 0,
        [this](unsigned i) -> EnemyState& { return enemies_[i]; },
        [](const EnemyState& enemy) {
            return downwell::EnemyContactLocation{{
            enemy.preciseX, enemy.preciseY,
            enemy.objectId == 117 ? enemy.motionState : enemy.facing,
            enemy.imageScaleY(),
            downwell::enemyContactMask(enemy.objectId, enemy.spriteId,enemy.maskId)}, enemy.x, enemy.y};
        },
        [this](EnemyState& enemy) {
            // scrEnemyStomped's soundPlayOL(122, 50, 0, 1, "footsteps")
            // precedes the death the compact world runs here.
            run_.soundPlayOL(122,50,false,true,"footsteps");
            return compactEnemyDeath(enemy, true);
        },
        [](downwell::EnemyContact) {},
        [this](int x,int y) {
            compactDamageSlowdown();
            return run_.contactDamageNumber(player_.frameStartXFixed(),player_.frameStartYFixed(),
                x,y,240,176)&&playPlayerHurt()&&compactTimeoutField();
        },[this](const EnemyState& enemy){return publishEnemyActivation(enemy,false);})) return {};
    if (steeringPopulation_ && !(aquiferCombat?collideAquiferEnemies():collideSteeringEnemies())) return {};
    run_.startRechargeSounds(player_); // stomps and contact knockback (scrFjump)
    if(!applyRechargeEffects())return {};
    // subparentEnemy's Collision with parentTimeField, then fxTimeShard 238.
    if (compactTimeStop() && (run_.timeFields.size() || run_.levelExitPresent || run_.startFieldPresent) &&
        !collideEnemyTimeFields()) return {};
    if (timeStop_.shards.size() && !collideTimeShards()) return {};
    // goalTimeField 255 (with its child startTimeField) precedes scenery 289.
    if (run_.goalWindPossible() &&
        !run_.collideGoalFieldWind(enemyRandom_,240+int(downwell::roundGameMakerQ8(player_.offsetXFixed())),
            176+int(downwell::roundGameMakerQ8(player_.offsetYFixed())),player_.facing())) return {};
    // Blasts and explosions (272-276) precede scenery 289.
    // Collision events in object order: fxBlood 223, decoyBalloon 256,
    // objDeadBody 263, the blasts 272-276, then the scenery.
    if (bloodEnd_ && !collideCompactBlood()) return {};
    if (balloon_.live && !collideCompactBalloon()) return {}; // decoyBalloon 256
    // Aquifer enemy Collision events precede the shot's subparentEnemy
    // event. Let the compact swept shots resolve after those contacts.
    if(aquiferCombat&&!stepCompactBullets())return {};
    if (!dead() && !eatCompactCorpses()) return {};
    if (compactBoneEnd_ && !collideCompactBones()) return {}; // bulletEnmBone 269
    if (run_.upgrades.levels[8] && guns_.casingEnd && !collideHotCasings()) return {};
    if (blastEnd_ && !collideCompactBlasts()) return {};
    if (!scenery_.empty() && !collideCompactScenery()) return {};
    if(water_.present()&&!collideAquiferScenery())return {};
    run_.collideLevelExit(240 + downwell::roundGameMakerQ8(player_.offsetXFixed()),
        176 + downwell::roundGameMakerQ8(player_.offsetYFixed()), death_.active);
    if(collisionPass_){
        collisionPassExecuting_=true;
        const bool passed=collisionPass_(collisionPassContext_);
        collisionPassExecuting_=false;
        if(!passed||!run_.effectsSucceeded){run_.effectsSucceeded=false;return {};}
    }
    if (followCamera_ && run_.sideCameraLockers.count) {
        if(run_.sideCameraLockers.collide(cameraMotion_))run_.easter=0;
        const int collisionScroll = cameraMotion_.pixelY() - 176 - cameraPixelY_;
        cameraY_ = (cameraMotion_.y - 176L * 4096) / 16;
        cameraPixelY_ += collisionScroll;
        scrollDelta += collisionScroll;
        motion.deltaY -= collisionScroll;
        if (collisionScroll) {
            int origin = (int(ringOrigin_) + collisionScroll) % int(ringHeight);
            if (origin < 0) origin += int(ringHeight);
            ringOrigin_ = unsigned(origin);
        }
    }
    if(!reconcilePhase(PhaseBoundary::collision))return {};
    if(!registeredOrdinaryEndStep_){
        unsigned retiredEnemies = 0;
        const bool enemiesRetired=downwell::retireMainRoomObjectsChecked(enemyCount_, 11, 1, viewTop,
            [this, &retiredEnemies](unsigned i) {
                const auto& enemy = enemies_[i - retiredEnemies];
                return downwell::LifetimeInstance{enemy.objectId, enemy.y + 176, enemy.active};
            },
            [this, &retiredEnemies](unsigned i) {
                const unsigned index = i - retiredEnemies;
                if(!retireEnemyOwnership(enemies_[index]))return false;
                for (unsigned next = index + 1; next < enemyCount_; ++next){
                    enemies_[next - 1] = enemies_[next];
                    if(enemies_[next-1].identitySlot<enemyCapacity)
                        enemySlotIndex_[enemies_[next-1].identitySlot]=static_cast<unsigned short>(next);
                }
                --enemyCount_;
                enemies_[enemyCount_].identitySlot=0xffffu;
                ++retiredEnemies;
                return true;
            },downwell::MainRoomLifetimePhase::endStep,true);
        if(!enemiesRetired){run_.effectsSucceeded=false;return {};}
        const bool boxesRetired=downwell::retireMainRoomObjectsChecked(breakableCount_, 11, 1, viewTop,
            [this](unsigned i) {
                const auto& box = breakables_[i];
                return downwell::LifetimeInstance{92, box.y + 176, box.active&&!box.destroyRequested};
            },
            [this](unsigned i) { return retireBreakable(i); });
        if(!boxesRetired){run_.effectsSucceeded=false;return {};}
        if(!retireNewBulletsOutsideView(viewTop,bulletStepLastLifetime)){run_.effectsSucceeded=false;return {};}
    }
    if(registeredActorEndStep_&&!registeredActorEndStep_(registeredActorEndStepContext_,viewTop)){run_.effectsSucceeded=false;return {};}
    if(!guns_.empty()&&(!retireCompactGuns(viewTop)||!drawCompactGunTexts()))return {};
    if(compactCorpses_.size()&&!endStepCompactCorpses(viewTop))return {};
    if(aquiferCombat&&steeringPopulation_&&!publishMohawkDraw())return {};

#if !defined(DOWNWELL_PLATFORM_AMIGA) || defined(DOWNWELL_REPLAY_VERIFY) || defined(DOWNWELL_SCENE_VERIFY)
    const bool firstBulletActive = bulletActive();
    checkpoint_ = downwell::portCheckpointDigest(
        tick_, packedInput, player_, ringOrigin_, firstBulletActive,
        bulletX(), bulletY());
    if (run_.sideCameraLockers.count || cameraMotion_.sideLocked) {
        downwell::StateDigest extended;
        extended.addU64(checkpoint_);
        extended.addU32(0x534c4f43);
        extended.addU64(sideCameraDigest());
        checkpoint_ = extended.value();
    }
    if(cameraMotion_.shaking||cameraMotion_.shakeX||cameraMotion_.shakeY||cameraShakeAlarm_>=0){
        downwell::StateDigest extended;
        extended.addU64(checkpoint_);extended.addU32(0x5348414b);
        extended.addBool(cameraMotion_.shaking);extended.addI32(cameraMotion_.shakeAmount);
        extended.addI32(cameraMotion_.shakeX);extended.addI32(cameraMotion_.shakeY);
        extended.addI32(cameraShakeAlarm_);checkpoint_=extended.value();
    }
    trajectory_.addU64(checkpoint_);
#endif

        run_.shops.endStep(34 + downwell::floorQ8Coordinate(generationCameraY));
    GameplayFrame frame = {};
    // parentTimeField/goalTimeField/startTimeField Draw: no radius draw
    // while pTimeStop.
    run_.gameplayPresentationStep(enemyRandom_,stopped());
    drawCompactAfterImages();
    if(water_.present()){
        if(!registeredOrdinaryEndStep_)run_.playerDamageEndStep();
        const bool wet=run_.inWater;
        oxygen_.draw(run_.oxygen,run_.hardMode,wet&&!run_.goalStopped&&!gardenHidden_,
            wet&&!run_.shops.noControl&&!run_.exitControlsLocked&&!run_.results.active);
    }
    if(!reconcilePhase(PhaseBoundary::endStep))return {};
    frame.playerMotion = motion;
    DW_PROFILE_PHASE(profileHudState);
    const bool ammoMotionChanged = run_.ammoHud.step(player_.shots(), player_.recharges());
    run_.ammoGauge.step(player_.ammo(), player_.ammoCapacity());
    frame.ammoChanged = player_.ammo() != oldAmmo || player_.ammoCapacity() != oldAmmoCapacity || ammoMotionChanged || run_.ammoGauge.visuallyChanged();
    frame.healthChanged = health_ != oldHealth || healthMaximum() != oldHealthMaximum ||
                          healthReserve().pieces != oldHeartPieces;
    frame.currencyChanged = currencyAccount_.currency != oldCurrency;
    frame.streakChanged = currencyAccount_.streak != oldGemStreak;
    frame.bulletChanged = bulletChanged;
    frame.scrolled = scrollDelta != 0;
    frame.scrollDelta = scrollDelta;
    frame.cameraXChanged = cameraXDelta != 0;
    frame.cameraXDelta = cameraXDelta;
    // Scenery art changes reuse the 16x16 repaint list after box removals.
    for(unsigned i=0;i<sceneryRepaintCount_;++i){
        if(destroyedBlockCount==destroyedCapacity){run_.effectsSucceeded=false;return {};}
        destroyedBlockX[destroyedBlockCount]=sceneryRepaintX_[i];
        destroyedBlockY[destroyedBlockCount++]=sceneryRepaintY_[i];
    }
    for(unsigned i=0;i<catacombRepaintCount_;++i){
        const auto& cell=catacombRepaints_[i];
        if(destroyedBlockCount==destroyedCapacity)invalidateCatacombRows(cell.y-8,cell.y+8);
        else{
            destroyedBlockX[destroyedBlockCount]=cell.x-240;
            destroyedBlockY[destroyedBlockCount++]=cell.y-176;
        }
    }
    sceneryRepaintCount_=catacombRepaintCount_=0;
    frame.staleRowsFirst=staleRowsFirst_;frame.staleRowsEnd=staleRowsEnd_;
    staleRowsFirst_=staleRowsEnd_=0;
    frame.destroyedBlockCount = destroyedBlockCount;
    for (unsigned index = 0; index < destroyedBlockCount; ++index) {
        frame.blockX[index] = destroyedBlockX[index];
        frame.blockY[index] = destroyedBlockY[index];
    }
    DW_PROFILE_PHASE(profileSimulation);
    return frame;
}

// ---- Compact spawner 78 and steering families 115/118/173 ---------------

namespace {
using SteeringReal=downwell::MotionBinary64;
SteeringReal exactQ8(long q8){
    auto value=SteeringReal::fromInteger(static_cast<std::int32_t>(q8));
    if(!value.zero())value.high-=8u<<20; // Exact division by 256.
    return value;
}
bool aquiferEnemy(int object){return object>=128&&object<=132;}
bool steeringObject(int object){return object==115||object==118||aquiferEnemy(object)||object==173||downwell::catacombFlier(object);}
}

struct GameplayWorld::SteeringOps {
    using Image=downwell::RunnerImageValue;
    GameplayWorld& world;
    EnemyState* enemy; // Null during Create: the record is configured after it.
    downwell::SteeringFixedState& actor;
    int alarm0=-1,alarm1=-1,alarm2=-1,createFacing=1;
    // plx/ply in Q16: the frame-start Q8 position plus the room offset.
    bool playerQ16(bool vertical,std::int32_t& value){
        const long q8=vertical?world.player_.frameStartYFixed():world.player_.frameStartXFixed();
        if(q8<-30000L*256||q8>30000L*256)return false;
        value=std::int32_t(q8)*256+(vertical?176:240)*65536;return true;
    }
    // eplx/eply alias plx/ply unless pugDecoy has a held balloon.
    bool enemyPlayerQ16(bool vertical,std::int32_t& value){
        if(world.balloonHeld()){
            const int pixel=vertical?world.balloon_.y:world.balloon_.x;
            if(pixel<-32000||pixel>32000)return false;
            value=pixel*65536;return true;
        }
        return playerQ16(vertical,value);
    }
    bool position(bool,Image value,Image& accepted){
        if(!downwell::RunnerSpatialSplit::valid(value))return false;
        accepted=value;return true;
    }
    bool imageSpeed(Image value,Image& accepted){
        if((value.bits&0x7f800000u)==0x7f800000u)return false; // Not finite.
        accepted=value;return true;
    }
    bool alarm(int number,int ticks){
        if(number==0)(enemy?enemy->alarm0:alarm0)=ticks;
        else if(number==1)(enemy?enemy->alarm1:alarm1)=ticks;
        else if(number==2)(enemy?enemy->alarm2:alarm2)=ticks;
        else if(number==3&&enemy)enemy->alarm3=ticks;
        else return false;
        return true;
    }
    bool imageIndex(int value){
        if(!enemy||value)return false;
        enemy->imagePhase=0;enemy->imageRemainder=0;
        return world.publishEnemyImage(*enemy,0);
    }
    bool sound(int id,int priority,int loop,int cut,const char* channel){
        if(!enemy)return false;
        world.soundPlayOLAt(id,priority,loop!=0,cut!=0,channel,aquiferEnemy(enemy->objectId)?actor.pixelY:enemy->y+176);
        return world.run_.effectsSucceeded;
    }
    bool kick(bool ascending){
        const int top=downwell::floorQ8Coordinate(viewTopQ8());
        const int distance=actor.pixelY-top-(ascending?160:180);
        const int radius=ascending?200:300;
        const int absolute=distance<0?-distance:distance;
        const auto voice=world.run_.soundPlayOL(ascending?151:149,50,false,true,"waterThings");
        using Q=downwell::Fixed16;
        const auto gain=absolute>=radius?Q{}:Q::raw((radius-absolute)*65536/radius);
        if(!world.run_.setSoundGain(voice,gain)||
           !world.createAquiferBubble(actor.pixelX,actor.pixelY,false))return false;
        auto& bubble=world.aquifer_.bubbles[world.aquifer_.bubbleCount-1];
        bubble.vx=downwell::aquiferRandom(world.enemyRandom_,-98304,196608);
        bubble.vy=downwell::aquiferRandom(world.enemyRandom_,(ascending?2:-4)*65536,65536);
        return world.run_.effectsSucceeded;
    }
    bool meetingQ16(std::int32_t x,std::int32_t y,int object,bool& hit){
        downwell::ContactBounds bounds;
        if(!enemy||object!=57||!downwell::CurrencyCollisionBounds::calculateMaskQ16(
            downwell::enemyContactMask(enemy->objectId,enemy->spriteId,enemy->maskId),x,y,bounds))
            return world.run_.effectsSucceeded=false;
        return world.steeringWallContact(bounds,hit);
    }
    bool enemyDeath(){ // scrEnemyDeath, gunshotStop included
        world.run_.combo.state.enemyDefeated();world.run_.stopSound(world.run_.overlapSounds[1]);
        if(downwell::catacombFlier(enemy->objectId)||aquiferEnemy(enemy->objectId))world.compactMomentDelay();
        ++world.run_.kills;world.compactLevelBeginCue();return true;
    }
    // scrSmoke(x,y,1,0) and scrFlashballfx(x,y,1,0,0) create objects with
    // Create RNG; emitMovingFx 704 has none.
    bool smokeQ16(downwell::Fixed16 x,downwell::Fixed16 y){return world.emitBoxSmoke(x,y);}
    bool flashQ16(downwell::Fixed16 x,downwell::Fixed16 y){return world.run_.emitFlash<1,0,0>(x,y,world.enemyRandom_);}
    bool movingFxQ16(downwell::Fixed16 x,downwell::Fixed16 y,int sprite,Image rate,downwell::Fixed16 angle,downwell::Fixed16 speed){
        return world.compactEffects_.spawnMoving(x,y,sprite,rate,angle,speed)||(world.run_.effectsSucceeded=false);
    }
    bool currency(int money){ // scrCurrencySpawn: atrState follows stomped.
        if(!enemy)return false;
        if(downwell::catacombFlier(enemy->objectId)||aquiferEnemy(enemy->objectId)){
            enemy->x=actor.pixelX-240;enemy->y=actor.pixelY-176;
        }
        enemy->reward=money;world.spawnReward(*enemy,actor.stomped);
        return world.run_.effectsSucceeded;
    }
    bool corpse(int sprite){
        return world.spawnEnemyCorpse(actor.pixelX,actor.pixelY,enemy->facing,sprite,
            enemy->takenImpactDamage,actor.xsp16);
    }
    bool debris(){
        std::uint32_t child;
        return world.spawnCompactDebris(downwell::Fixed16::fromInteger(actor.pixelX),
            downwell::Fixed16::fromInteger(actor.pixelY-5),child);
    }
    bool directedSmoke(int x,int y,int direction){
        using Q=downwell::Fixed16;
        return world.run_.smokeEffects.emitDirected(Q::fromInteger(x),Q::fromInteger(y),
            Q::fromInteger(direction),Q::fromInteger(4),world.enemyRandom_)||(world.run_.effectsSucceeded=false);
    }
    bool mask(int value){
        if(enemy->maskId==value)return true;
        if(!world.enemyLifecycle_.mask({enemy->identitySlot,enemy->lifetimeId},*enemy,value))
            return world.run_.effectsSucceeded=false;
        enemy->maskId=value;
        return true;
    }
    // Step-time instance_destroy: like the other compact families' deaths,
    // retire the record from every room pass by deactivating it. The owner
    // accepts destruction marks only at its End Step boundary.
    bool destroy(){
        if(!enemy||!world.publishEnemyActivation(*enemy,false))return false;
        enemy->active=false;enemy->activationPending=false;return true;
    }
    // The sprite assignment after instance_destroy has no observer left.
    bool sprite(int value){return enemy&&(!enemy->active||world.publishEnemySprite(*enemy,value));}
    bool xscale(int sign){
        if(!enemy){createFacing=sign;return true;}
        if(!world.publishEnemyTransform(*enemy,downwell::RunnerTransformField::scaleX,sign))return false;
        enemy->facing=sign;return true;
    }
    bool yscale(int scale){
        if(!enemy||!world.publishEnemyTransform(*enemy,downwell::RunnerTransformField::scaleY,scale))return false;
        enemy->motionState=scale;return true;
    }
    long viewTopQ8()const{return world.boneViewTopQ8_;}
    bool inView(bool& visible,int verticalMargin=0){ // scrInView: strict, builtin x/y.
        const int left=160+world.cameraOffsetX(),top=34+world.cameraOffsetY();
        visible=actor.pixelX>left&&actor.pixelX<left+160&&
            actor.pixelY>top-verticalMargin&&actor.pixelY<top+284+verticalMargin;
        return true;
    }
    bool effectAlarmReset(int ticks){
        if(!enemy)return false;
        enemy->alarm0=ticks;return true;
    }
};

void GameplayWorld::resetCompactSpawning(){
    for(unsigned i=0;i<steeringCapacity;++i)steeringOwner_[i]=0;
    steeringPopulation_=0;compactSpawnerLive_=false;compactSpawnerMask_=-1;generationEndReached_=false;
}

downwell::SteeringFixedState* GameplayWorld::steeringActor(const EnemyState& enemy){
    const int slot=enemy.auxiliaryState;
    if(!steeringObject(enemy.objectId)||slot<0||unsigned(slot)>=steeringCapacity||
       !enemy.lifetimeId||steeringOwner_[slot]!=enemy.lifetimeId)return nullptr;
    if(enemy.objectId==115)return &steering_[slot].jelly;
    if(enemy.objectId==129)return &steering_[slot].turtle;
    if(enemy.objectId==128)return &steering_[slot].mohawk;
    if(enemy.objectId==130||enemy.objectId==131)return &steering_[slot].aquiferJelly;
    if(enemy.objectId==132)return &steering_[slot].squid;
    if(downwell::catacombFlier(enemy.objectId))return &steering_[slot].flier;
    return &steering_[slot].ball;
}

const downwell::CatacombFlier* GameplayWorld::catacombFlier(const EnemyState& enemy)const{
    if(!downwell::catacombFlier(enemy.objectId))return nullptr;
    return static_cast<const downwell::CatacombFlier*>(const_cast<GameplayWorld*>(this)->steeringActor(enemy));
}

void GameplayWorld::releaseSteering(const EnemyState& enemy){
    if(steeringActor(enemy)){steeringOwner_[enemy.auxiliaryState]=0;--steeringPopulation_;}
}

bool GameplayWorld::redBallEye(const EnemyState& enemy,int& sprite,int& mirror)const{
    auto* actor=const_cast<GameplayWorld*>(this)->steeringActor(enemy);
    if(!actor||(enemy.objectId!=118&&enemy.objectId!=173))return false;
    const auto& ball=steering_[enemy.auxiliaryState].ball;
    if(!ball.eyeInitialized)return false;
    sprite=ball.eye;mirror=ball.eyeX;return true;
}

bool GameplayWorld::createCompactSpawner(int y){
    if(compactSpawnerLive_||!compactSpawner_.create(run_.stage.area,run_.stage.level,run_.hardMode))
        return run_.effectsSucceeded=false;
    compactSpawnerY_=y;
    compactSpawnerMask_=-1;compactSpawnerLive_=true;
    return true;
}

bool GameplayWorld::steeringWallMeetingQ16(int mask,std::int32_t x,std::int32_t y,bool& hit){
    downwell::ContactBounds bounds;
    if(!downwell::CurrencyCollisionBounds::calculateMaskQ16(mask,x,y,bounds))return run_.effectsSucceeded=false;
    return steeringWallContact(bounds,hit);
}

bool GameplayWorld::steeringWallContact(const downwell::ContactBounds& bounds,bool& hit){
    // parentWall 57: walls and boxes (resolver) plus the compact shop walls.
    unsigned count=0;
    if(wallContactResolver_){
        if(!wallContactResolver_(solidResolverContext_,bounds,1,count))return run_.effectsSucceeded=false;
    }else if(solidResolver_){
        // Worlds without the instance resolver: grid walls and boxes answer
        // every covered pixel, in room offsets, as the bullet fallback does.
        for(int py=bounds.top;py<bounds.bottom&&!count;++py)
            for(int px=bounds.left;px<bounds.right&&!count;++px)
                if(solidResolver_(solidResolverContext_,px-240,py-176))count=1;
    }else return run_.effectsSucceeded=false;
    bool found=count!=0;
    if(!found&&!run_.shops.visitWallContacts(bounds,[&](){found=true;return true;}))return run_.effectsSucceeded=false;
    hit=found;return true;
}

bool GameplayWorld::steeringWallMeeting(int mask,int x,int y,bool& hit){
    downwell::ContactBounds bounds;
    if(x< -32767||x>32767||y< -32767||y>32767||
       !downwell::CurrencyCollisionBounds::calculateMaskQ16(mask,x*65536,y*65536,bounds))return run_.effectsSucceeded=false;
    return steeringWallContact(bounds,hit);
}

bool GameplayWorld::steeringEnemyMeeting(int mask,int x,int y,bool& hit){
    // subparentEnemy 83: every compact family. Deactivated records are absent.
    downwell::ContactBounds bounds;
    if(x< -32767||x>32767||y< -32767||y>32767||
       !downwell::CurrencyCollisionBounds::calculateMaskQ16(mask,x*65536,y*65536,bounds))return run_.effectsSucceeded=false;
    hit=false;
    for(unsigned i=0;i<enemyCount_&&!hit;++i){
        const auto& enemy=enemies_[i];
        if(!enemy.active||enemy.destroyRequested)continue;
        hit=downwell::contactBoundsOverlap(bounds,downwell::contactWorldBounds({(enemy.x+240L)*256,(enemy.y+176L)*256,
            enemy.objectId==117?enemy.motionState:enemy.facing,enemy.imageScaleY(),
            downwell::enemyContactMask(enemy.objectId,enemy.spriteId,enemy.maskId)}));
    }
    return true;
}

struct GameplayWorld::SpawnerOps {
    GameplayWorld& world;long cameraQ8;
    // ply: the frame-start Q8 offset plus the room origin.
    bool playerYQ8(std::int32_t& value){
        const long q8=world.player_.frameStartYFixed();
        if(q8< -0x20000000L||q8>0x20000000L)return false;
        value=std::int32_t(q8)+176*256;return true;
    }
    bool area(int& value){value=world.run_.stage.area;return true;}
    // global.falldepth = yy - objDepthMeter.y, a Q8 value: the meter keeps
    // the birth y and yy is the Q8 player offset plus 176.
    bool fallDepthQ8(std::int32_t& value){
        if(world.playerChildrenStarted_){
            downwell::MotionBinary64 depth;downwell::Fixed16 q;
            if(!world.sourceFallDepth(depth)||!downwell::Fixed16::fromBinary64(depth,q)||(q.v&255))return false;
            value=q.v>>8;return true;
        }
        const std::int32_t offset=world.player_.offsetYFixed(),meter=176-world.depthMeterY_;
        if(offset< -0x20000000||offset>0x20000000||meter< -0x100000||meter>0x100000)return false;
        value=offset+meter*256;
        return true;
    }
    bool death(bool& value){value=world.dead();return true;}
    bool endReached(bool& value){value=world.generationEndReached_;return true;}
    bool enemyCount(int& value){
        value=0;
        for(unsigned i=0;i<world.enemyCount_;++i)
            if(world.enemies_[i].active&&!world.enemies_[i].destroyRequested)++value;
        return true;
    }
    bool objectMask(int object,int& value){
        switch(object){
            case 114:value=278;return true; // enmEyefish's OBJT mask
            case 115:value=174;return true;
            case 118:case 173:value=153;return true;
            case 116:value=-1;return true; // enmBat has no explicit mask.
            case 121:value=-1;return true; // enmObake also starts with its sprite as mask.
            case 122:value=625;return true;
            case 123:case 124:value=226;return true;
            case 128:value=338;return true;
            case 129:case 130:value=335;return true;
            case 132:case 380:case 381:value=-1;return true;
            default:return false;
        }
    }
    bool mask(int value){world.compactSpawnerMask_=value;return true;}
    bool meeting(int x,int y,int object,bool& hit){
        const int mask=world.compactSpawnerMask_<0?702:world.compactSpawnerMask_;
        if(object==57)return world.steeringWallMeeting(mask,x,y,hit);
        if(object==83)return world.steeringEnemyMeeting(mask,x,y,hit);
        return false;
    }
    // Compact walls are never replaced by depth-100 tiles: where the original
    // finds a tile, this world still has the wall, which obstructs the same
    // retry. The final wall-only test then rejects both identically.
    bool tile(int depth,int,int,bool& hit){hit=false;return depth==100;}
    bool viewYQ8(std::int32_t& value){
        if(cameraQ8< -0x20000000L||cameraQ8>0x20000000L)return false;
        value=std::int32_t(cameraQ8)+34*256;return true;
    }
    bool viewHeight(int& value){value=284;return true;}
    bool create(int object,int x,int y,unsigned& id){
        id=1;
        if(object==380||object==381)return world.createAquiferBubble(x,y,object==380,false,false);
        return world.createSpawnedEnemy(object,x,y);
    }
    bool deactivate(unsigned){return true;} // Children are created inactive.
};

bool GameplayWorld::stepCompactSpawner(long generationCameraY){
    SpawnerOps ops{*this,generationCameraY};
    if(!compactSpawner_.step(compactSpawnerY_,enemyRandom_,ops)||!run_.effectsSucceeded)
        return run_.effectsSucceeded=false;
    return true;
}

bool GameplayWorld::createSpawnedEnemy(int object,int px,int py){
    if(!run_.effectsSucceeded||enemyCount_>=enemyCapacity)return run_.effectsSucceeded=false;
    if(object==114)return createEyefish(px,py);
    if(object==116){
        // enmBat Create, as AreaOneBuilder's: one discarded word, then heading.
        enemyRandom_.nextU32();
        const int direction=int(enemyRandom_.irandomSmall(359));
        const auto profile=downwell::enemyCreateProfile(116);
        return configureEnemy(enemyCount_,116,153,px-240,py-176,0,0,profile.health,profile.reward,
            0,0,-1,-1,direction,320,false,false,true,0);
    }
    if(!steeringObject(object))return run_.effectsSucceeded=false;
    unsigned slot=0;
    while(slot<steeringCapacity&&steeringOwner_[slot])++slot;
    if(slot==steeringCapacity)return run_.effectsSucceeded=false;
    if(object==132)return createAquiferSquid(px,py,slot);
    if(aquiferEnemy(object)&&object!=129)return createAquiferEnemy(object,px,py,slot);
    if(object==129){
        auto* turtle=new(&steering_[slot].turtle) downwell::AquiferTurtle{};
        SteeringOps ops{*this,nullptr,*turtle};
        if(!turtle->create(px,py,enemyRandom_,ops))return run_.effectsSucceeded=false;
        if(!configureEnemy(enemyCount_,129,335,turtle->pixelX-240,turtle->pixelY-176,
            0,0,turtle->health,turtle->money,0,int(slot),-1,-1,0,0,false,false,true,0,335))return false;
        auto& enemy=enemies_[enemyCount_-1];
        enemy.imageSpeed=4;
        enemy.imageFrame=turtle->startingFrame;
        enemy.imagePhase=enemy.imageFrame*256u;
        steeringOwner_[slot]=enemy.lifetimeId;++steeringPopulation_;
        return publishEnemyImage(enemy,enemy.imagePhase);
    }
    if(downwell::catacombFlier(object)){
        auto* flier=new(&steering_[slot].flier) downwell::CatacombFlier{};
        SteeringOps ops{*this,nullptr,*flier};
        if(!flier->create(object,px,py,enemyRandom_,ops))return run_.effectsSucceeded=false;
        const int sprite=object==121?192:flier->sprite();
        if(!configureEnemy(enemyCount_,object,sprite,flier->pixelX-240,flier->pixelY-176,0,0,
             flier->health,flier->money,0,int(slot),ops.alarm0,ops.alarm1,0,0,false,false,true,0,
             downwell::enemyContactMask(object,sprite)))return false;
        auto& enemy=enemies_[enemyCount_-1];
        enemy.alarm2=ops.alarm2;
        enemy.imageSpeed=4;enemy.imageFrame=flier->initialFrame;enemy.imagePhase=enemy.imageFrame*256;
        steeringOwner_[slot]=enemy.lifetimeId;++steeringPopulation_;
        return !enemy.imagePhase||publishEnemyImage(enemy,enemy.imagePhase);
    }
    downwell::SteeringFixedState* actor;
    if(object==115)actor=new(&steering_[slot].jelly) downwell::WhiteJellyFixedStep{};
    else{actor=new(&steering_[slot].ball) downwell::RedBallFixedStep{};steering_[slot].ball.neon=object==173;}
    SteeringOps ops{*this,nullptr,*actor};
    const bool born=object==115?steering_[slot].jelly.create(px,py,enemyRandom_,ops):
        steering_[slot].ball.create(px,py,enemyRandom_,ops);
    if(!born||!run_.effectsSucceeded)return run_.effectsSucceeded=false;
    const std::int32_t bx=actor->pixelX,by=actor->pixelY;
    // instance_deactivate_object follows Create: born inactive and pending.
    if(!configureEnemy(enemyCount_,object,object==115?176:object==118?702:352,bx-240,by-176,0,0,actor->health,actor->money,
        0,int(slot),ops.alarm0,ops.alarm1,0,0,false,false,true,0))return false;
    auto& enemy=enemies_[enemyCount_-1];
    enemy.imageSpeed=4; // imgSp 0.2, in twentieths.
    steeringOwner_[slot]=enemy.lifetimeId;++steeringPopulation_;
    return true;
}

bool GameplayWorld::createAquiferEnemy(int object,int px,int py,unsigned slot){
    auto& storage=steering_[slot];
    auto* actor=object==128?static_cast<downwell::SteeringFixedState*>(new(&storage.mohawk) downwell::AquiferMohawk{}):
        static_cast<downwell::SteeringFixedState*>(new(&storage.aquiferJelly) downwell::AquiferJelly{});
    SteeringOps ops{*this,nullptr,*actor};
    if(object==128){
        unsigned activeGas=0;
        for(unsigned i=0;i<enemyCount_;++i){
            const auto& enemy=enemies_[i];
            activeGas+=enemy.active&&!enemy.destroyRequested&&
                (enemy.objectId==128||enemy.objectId==122||enemy.objectId==123);
        }
        if(!storage.mohawk.create(px,py,activeGas,enemyRandom_,ops))return run_.effectsSucceeded=false;
        if(!actor->alive)return true;
    }else{
        if(!storage.aquiferJelly.create(false,px,py,enemyRandom_,ops))return run_.effectsSucceeded=false;
        if(run_.easter==1){
            run_.easter=2;
            object=131;
            // The spawner deactivates the destroyed Red Jelly. The
            // Jellofish created inside that event stays active.
            const int x=actor->pixelX,y=actor->pixelY;
            storage.aquiferJelly={};
            if(!storage.aquiferJelly.create(true,x,y,enemyRandom_,ops))return run_.effectsSucceeded=false;
        }
    }
    const int sprite=object==128?338:object==130?343:345;
    const bool active=object==131;
    if(!configureEnemy(enemyCount_,object,sprite,actor->pixelX-240,actor->pixelY-176,0,0,
        actor->health,actor->money,1,int(slot),ops.alarm0,ops.alarm1,0,0,active,false,true,0,sprite))return false;
    auto& enemy=enemies_[enemyCount_-1];
    enemy.alarm2=ops.alarm2;enemy.frozen=false;
    enemy.imageSpeed=object==128?2:storage.aquiferJelly.animationRate;
    enemy.imageFrame=object==128?0:storage.aquiferJelly.startingFrame;
    enemy.imagePhase=enemy.imageFrame*256;
    steeringOwner_[slot]=enemy.lifetimeId;++steeringPopulation_;
    if(ops.createFacing!=1&&!publishEnemyTransform(enemy,downwell::RunnerTransformField::scaleX,ops.createFacing))return false;
    enemy.facing=ops.createFacing;
    return !enemy.imagePhase||publishEnemyImage(enemy,enemy.imagePhase);
}

bool GameplayWorld::createAquiferSquid(int px,int py,unsigned slot){
    auto& squid=*new(&steering_[slot].squid) downwell::AquiferSquid{};
    SteeringOps ops{*this,nullptr,squid};
    if(!squid.create(px,py,ops))return run_.effectsSucceeded=false;
    const auto frames=downwell::enemySpriteFrameCount(324);
    const unsigned frame=enemyRandom_.irandomSmall(frames); // inclusive image_number
    if(!configureEnemy(enemyCount_,132,324,squid.pixelX-240,squid.pixelY-176,0,0,
        squid.health,squid.money,1,int(slot),-1,-1,0,0,false,false,true,0,324))return false;
    auto& enemy=enemies_[enemyCount_-1];
    steeringOwner_[slot]=enemy.lifetimeId;++steeringPopulation_;
    enemy.alarm2=2;
    enemy.imageSpeed=squid.swimRate;
    enemy.imageFrame=frame%frames;
    enemy.imagePhase=frame*256;
    return publishEnemyImage(enemy,enemy.imagePhase);
}

bool GameplayWorld::advanceAquiferSquidImage(EnemyState& enemy){
    if(enemy.frozen)return true;
    auto* actor=steeringActor(enemy);
    if(!actor)return run_.effectsSucceeded=false;
    auto& squid=static_cast<downwell::AquiferSquid&>(*actor);
    enemy.advanceImage();
    const unsigned cycle=256*downwell::enemySpriteFrameCount(enemy.spriteId);
    if(enemy.imagePhase>=cycle){
        enemy.imagePhase-=cycle;
        if(squid.ascending){squid.swimRate=0;enemy.imagePhase=enemy.imageRemainder=0;}
    }
    return publishEnemyImage(enemy,enemy.imagePhase);
}

bool GameplayWorld::stepAquiferSquid(EnemyState& enemy,SteeringOps& ops,bool frozen){
    using Q=downwell::Fixed16;
    auto& squid=static_cast<downwell::AquiferSquid&>(ops.actor);
    bool retire=false;
    if(!frozen){
        enemy.imageSpeed=squid.swimRate;
        if(squid.hit){
            squid.hit=false;
            squid.hitStun=true;
            if(!ops.sound(150,50,0,1,"waterEnemy")||!ops.imageIndex(0)||!ops.alarm(0,5))return false;
        }
        if(!ops.sprite(squid.hitStun?325:324))return false;
        const int top=downwell::floorQ8Coordinate(ops.viewTopQ8());
        if(squid.ascending){
            squid.ysp16=Q::multiply(Q::raw(squid.ysp16),Q::raw(62259)).v;
            if(squid.ysp16>-26214)squid.swimRate=4; // -0.4
            if(!squid.kick(enemy.imagePhase,enemy.imageRemainder,ops))return false;
            if(squid.pixelY<top-8){
                squid.ascending=false;
                squid.ysp16=0;
                if(!ops.alarm(1,5)||!ops.yscale(-1))return false;
            }
        }else{
            if(squid.ysp16<0)squid.ysp16=Q::multiply(Q::raw(squid.ysp16),Q::raw(58982)).v;
            if(!squid.kick(enemy.imagePhase,enemy.imageRemainder,ops))return false;
            retire=squid.pixelY>top+284+160;
        }
        if(!squid.move(ops))return false;
    }else if(!timeStopBound(downwell::contactPixelBounds(squid.pixelX,squid.pixelY,1,enemy.imageScaleY(),324),squid.pixelX)){
        // alarmStop(2) compensates only positive alarms after dispatch.
        if(enemy.alarm0>0)++enemy.alarm0;
        if(enemy.alarm1>0)++enemy.alarm1;
        if(enemy.alarm2>0)++enemy.alarm2;
    }
    enemy.hitStun=squid.hitStun;
    if(squid.health>0)return !retire||ops.destroy();
    const auto px=Q::fromInteger(squid.pixelX),py=Q::fromInteger(squid.pixelY);
    const auto x=Q::raw(squid.x16),y=Q::raw(squid.y16);
    if(!ops.enemyDeath()||!compactBloodfx(px,py)||!ops.smokeQ16(x,y)||!ops.flashQ16(x,y)||
       !ops.currency(squid.money)||!ops.corpse(326))return false;
    for(unsigned i=0;i<4;++i){
        // VM evaluates the speed argument before the direction.
        const int speed=downwell::aquiferRandom(enemyRandom_,13107,117965);
        const auto angle=Q::raw(downwell::aquiferRandom(enemyRandom_,225*65536,90*65536));
        if(!emitSquidInk(squid.pixelX,squid.pixelY+16,angle,speed))return false;
    }
    return ops.sound(148,50,0,1,"waterEnemy")&&ops.destroy();
}

// enmEyefish Create after subparentEnemy's prefix (move_snap leaves the
// spawner's 16-pixel grid as it is): xsp = choose(0.5, -0.5). image_xscale
// stays 1 until its first Step. Born inactive and pending, like the others.
bool GameplayWorld::createEyefish(int px,int py){
    const bool left=enemyRandom_.chooseIndexSmall(2)!=0;
    const auto profile=downwell::enemyCreateProfile(114);
    if(!configureEnemy(enemyCount_,114,289,px-240,py-176,0,0,profile.health,profile.reward,
        0,0,-1,-1,0,0,false,false,true,0))return false;
    auto& enemy=enemies_[enemyCount_-1];
    enemy.eyefish.create(px,py,left);
    enemy.speedX=left?-128:128; // xsp, read by scrDeadBody
    return true;
}

// enmEyefish Step. Its Alarm 1 is never armed, hitStun is never set (bullets
// are refused, and a stomp kills at the contact in this world), so the
// sprite stays sprEyefish; under pTimeStop only image_speed stops.
bool GameplayWorld::stepEyefish(EnemyState& enemy){
    const bool frozen=compactTimeStop()&&stopped();
    enemy.frozen=frozen;
    if(!frozen){
        std::int32_t px;
        if(!enemy.eyefish.step([this](std::int32_t x,std::int32_t y,bool& hit){
               return steeringWallMeetingQ16(289,x,y,hit);},px)||!run_.effectsSucceeded)
            return run_.effectsSucceeded=false;
        const int scale=enemy.eyefish.left()?-1:1; // xscaleXsp
        enemy.speedX=scale*128;
        if(!enemyLifecycle_.recordOwnsAppearance()&&
           !enemyLifecycle_.integerPosition({enemy.identitySlot,enemy.lifetimeId},enemy,px,enemy.y+176))
            return run_.effectsSucceeded=false;
        enemy.x=px-240;enemy.preciseX=enemy.x*256L;
        if(enemy.facing!=scale){
            if(!publishEnemyTransform(enemy,downwell::RunnerTransformField::scaleX,scale))return false;
            enemy.facing=scale;
        }
    }
    while((enemy.imagePhase>>8)>=4u)enemy.imagePhase-=4u<<8;
    if(!publishEnemyImage(enemy,enemy.imagePhase))return false;
    enemy.imageFrame=enemy.imagePhase>>8;
    return true;
}

bool GameplayWorld::stepAquiferTurtle(EnemyState& enemy,downwell::AquiferTurtle& turtle,SteeringOps& ops,bool frozen){
    const unsigned frames=enemy.spriteId==335?6:1;
    if(enemy.imagePhase>=frames*256)enemy.imagePhase-=frames*256;
    if(!frozen){
        if(!turtle.swim(enemy.imagePhase>>8,ops))return false;
    }else if(enemy.alarm0>0&&!timeStopBound(335,enemy.x+240,enemy.y+176)){
        ++enemy.alarm0;
    }
    if(!ops.sprite(turtle.hitStun?336:335))return false;
    if(turtle.health>0)return true;
    using Q=downwell::Fixed16;
    const auto x=Q::raw(turtle.x16),y=Q::raw(turtle.y16);
    return ops.enemyDeath()&&compactBloodfx(Q::fromInteger(turtle.pixelX),Q::fromInteger(turtle.pixelY))&&
        ops.smokeQ16(x,y)&&ops.flashQ16(x,y)&&ops.currency(turtle.money)&&ops.corpse(337)&&
        ops.sound(123,50,0,1,"waterEnemy")&&ops.destroy();
}

bool GameplayWorld::stepAquiferEnemy(EnemyState& enemy,SteeringOps& ops,bool frozen){
    auto& slot=steering_[enemy.auxiliaryState];
    auto& actor=ops.actor;
    using Q=downwell::Fixed16;
    const bool mohawk=enemy.objectId==128;
    if(!frozen){
        const unsigned cycle=256*downwell::enemySpriteFrameCount(enemy.spriteId);
        if(enemy.imagePhase>=cycle)enemy.imagePhase-=cycle;
        if(mohawk){
            if(!slot.mohawk.swim(ops))return false;
        }else if(!slot.aquiferJelly.swim(enemy.imagePhase>>8,enemy.objectId==131,ops))return false;
    }else if(!mohawk&&enemy.alarm0>0&&!timeStopBound(
        downwell::contactPixelBounds(enemy.x+240,enemy.y+176,enemy.facing,enemy.imageScaleY(),enemy.maskId),enemy.x+240)){
        ++enemy.alarm0;
    }
    enemy.hitStun=actor.hitStun;
    if(!mohawk){
        const int normal=enemy.objectId==130?343:345;
        if(!ops.sprite(normal+int(actor.hitStun)))return false;
    }
    if(actor.health>0)return true;
    if(!ops.enemyDeath())return false;
    const auto px=Q::fromInteger(actor.pixelX),py=Q::fromInteger(actor.pixelY);
    if(mohawk)
        return slot.mohawk.emitDeath(enemyRandom_,ops)&&ops.flashQ16(px,py)&&
            ops.currency(actor.money)&&ops.sound(153,50,0,1,"waterEnemy")&&ops.destroy();
    const auto x=Q::raw(actor.x16),y=Q::raw(actor.y16);
    return compactBloodfx(px,py)&&ops.smokeQ16(x,y)&&ops.flashQ16(x,y)&&ops.currency(actor.money)&&
        ops.sound(enemy.objectId==130?146:357,50,0,1,"waterEnemy")&&ops.destroy();
}

bool GameplayWorld::stepSteeringEnemy(EnemyState& enemy){
    auto* actor=steeringActor(enemy);
    if(!actor)return run_.effectsSucceeded=false;
    SteeringOps ops{*this,&enemy,*actor};
    // Under pTimeStop their Step only sets image_speed = 0 and checks ehp.
    const bool frozen=compactTimeStop()&&stopped();
    enemy.frozen=frozen;
    auto& slot=steering_[enemy.auxiliaryState];
    bool stepped;
    if(enemy.objectId==129){
        stepped=stepAquiferTurtle(enemy,slot.turtle,ops,frozen);
    }else if(enemy.objectId==132){
        stepped=stepAquiferSquid(enemy,ops,frozen);
    }else if(aquiferEnemy(enemy.objectId)){
        stepped=stepAquiferEnemy(enemy,ops,frozen);
    }else if(downwell::catacombFlier(enemy.objectId)){
        if(!frozen)enemy.imageSpeed=slot.flier.rate;
        stepped=slot.flier.step(frozen,enemyRandom_,ops);
    }else stepped=enemy.objectId==115?slot.jelly.step(frozen,enemyRandom_,ops):slot.ball.step(frozen,enemyRandom_,ops);
    if(!stepped||!run_.effectsSucceeded)return run_.effectsSucceeded=false;
    enemy.health=actor->health;
    if(!enemy.active){releaseSteering(enemy);enemy.auxiliaryState=-1;return true;}
    const std::int32_t px=actor->pixelX,py=actor->pixelY;
    if(!enemyLifecycle_.recordOwnsAppearance()&&
       !enemyLifecycle_.integerPosition({enemy.identitySlot,enemy.lifetimeId},enemy,px,py))
        return run_.effectsSucceeded=false;
    enemy.x=px-240;enemy.y=py-176;
    enemy.preciseX=enemy.x*256L;enemy.preciseY=enemy.y*256L;
    // image_index wraps at the current sprite's frame count.
    const unsigned frames=enemy.objectId==129?(enemy.spriteId==335?6:1):
        aquiferEnemy(enemy.objectId)||downwell::catacombFlier(enemy.objectId)?downwell::enemySpriteFrameCount(enemy.spriteId):
        enemy.spriteId==175||enemy.spriteId==703?1u:4u;
    while((enemy.imagePhase>>8)>=frames)enemy.imagePhase-=frames<<8;
    if(!publishEnemyImage(enemy,enemy.imagePhase))return false;
    enemy.imageFrame=enemy.imagePhase>>8;
    // Draw's eye sector depends only on Step state; record it here. A first
    // Draw in the unmatched (359,360) sector has no eye to draw.
    if(enemy.objectId==118||enemy.objectId==173)(void)steering_[enemy.auxiliaryState].ball.updateEye();
    return true;
}

bool GameplayWorld::advanceSteeringAlarm(EnemyState& enemy,unsigned alarm){
    auto* actor=steeringActor(enemy);
    if(!actor)return run_.effectsSucceeded=false;
    if(aquiferEnemy(enemy.objectId)){
        if(enemy.objectId==132&&alarm!=0){
            auto& squid=steering_[enemy.auxiliaryState].squid;
            SteeringOps ops{*this,&enemy,*actor};
            using Q=downwell::Fixed16;
            if(alarm==1){
                squid.ysp16=3*65536;
                squid.swimRate=6;
                return ops.movingFxQ16(Q::fromInteger(squid.pixelX),boneViewTopQ16(),119,
                    {0x3f333333u},Q::fromInteger(90),Q{})&&ops.sound(152,50,0,1,"waterThings");
            }
            enemy.alarm2=2;
            if(squid.ascending)return true;
            const int speed=downwell::aquiferRandom(enemyRandom_,98304,45875);
            return emitSquidInk(squid.pixelX,squid.pixelY,downwell::AquiferSquid::inkDirection(squid.pixelY),speed);
        }
        if(enemy.objectId==128&&alarm==2){
            SteeringOps ops{*this,&enemy,*actor};
            return steering_[enemy.auxiliaryState].mohawk.rotationAlarm(enemyRandom_,ops)||(run_.effectsSucceeded=false);
        }
        actor->hitStun=false;
        return true;
    }
    if(downwell::catacombFlier(enemy.objectId)){
        SteeringOps ops{*this,&enemy,*actor};
        return run_.effectsSucceeded=steering_[enemy.auxiliaryState].flier.alarm(alarm,stopped(),enemyRandom_,ops)&&
            run_.effectsSucceeded;
    }
    if(alarm==1){actor->hitStun=false;return true;}
    if(enemy.objectId==115)return run_.effectsSucceeded=false; // Never armed.
    SteeringOps ops{*this,&enemy,*actor};
    return run_.effectsSucceeded=steering_[enemy.auxiliaryState].ball.effectAlarm(stopped(),enemyRandom_,ops)&&
        run_.effectsSucceeded;
}

bool GameplayWorld::hitSteeringEnemy(EnemyState& enemy,std::uint32_t directionTurns,int damage){
    // scrTypicalBulletDamage: hit, hitDir = bDir, hitDmg, then ehp -= bdmg.
    // Death follows in the enemy's own Step, not at the impact.
    auto* actor=steeringActor(enemy);
    if(!actor)return run_.effectsSucceeded=false;
    actor->hitDirection16=downwell::SteeringFixedState::turnsDegrees(directionTurns);
    actor->hit=true;actor->hitDamage+=damage;actor->health-=damage;
    enemy.health=actor->health;
    if(downwell::catacombFlier(enemy.objectId))enemy.takenImpactDamage=damage;
    compactMomentDelay(); // scrDamageEnemy
    return true;
}

bool GameplayWorld::hitAquiferTurtleShell(EnemyState& enemy,downwell::Fixed16 x,downwell::Fixed16 y){
    auto* turtle=steeringActor(enemy);
    if(!turtle)return run_.effectsSucceeded=false;
    if(!compactImmuneSpark(x,y))return false;
    run_.soundPlay(30+int(enemyRandom_.chooseIndexSmall(2)),50,false,true);
    turtle->hit=true;
    return run_.effectsSucceeded;
}

bool GameplayWorld::collideAquiferEnemy(EnemyState& enemy,downwell::SteeringFixedState& actor){
    if(dead()||health_<=0)return true;
    const downwell::ContactActor player{player_.offsetXFixed(),player_.offsetYFixed(),player_.facing(),1,31};
    const downwell::ContactActor contact{enemy.x*256L,enemy.y*256L,enemy.facing,enemy.imageScaleY(),enemy.maskId};
    const auto result=downwell::classifyEnemyContact(player,contact,enemy.objectId,player_.frameStartYFixed(),
        actor.stompCeilQ8()-176L*256);
    using Q=downwell::Fixed16;
    if(result==downwell::EnemyContact::stomp){
        if(!compactBloodfx(Q::fromInteger(actor.pixelX),Q::fromInteger(actor.pixelY)))return false;
        player_.stompBounce();
        if(!requestCameraShake(2,10))return false;
        actor.health-=100;enemy.health=actor.health;
        run_.soundPlayOL(122,50,false,true,"footsteps");
        run_.startRechargeSounds(player_);
        if(!applyRechargeEffects())return false;
        actor.hit=true;actor.stomped=true;
        if(run_.upgrades.levels[0]&&!compactExplodingKnees(actor.pixelX,actor.pixelY,
            240+int(downwell::roundGameMakerQ8(player_.frameStartXFixed())),
            176+int(downwell::roundGameMakerQ8(player_.frameStartYFixed())),true))return false;
    }
    // Red Jelly calls scrTypicalDamage again after typStompable, even
    // after the stomp branch. Immunity suppresses a duplicate side hit.
    if(result==downwell::EnemyContact::damage||(result==downwell::EnemyContact::stomp&&enemy.objectId==130))
        return damageAquiferPlayer(actor.pixelX,actor.pixelY,true);
    return run_.effectsSucceeded;
}

bool GameplayWorld::collideAquiferEnemies(){
    if(!captureEnemyStepOrder())return false;
    for(unsigned i=0;i<enemyStepOrder_.size();++i){
        auto* enemy=const_cast<EnemyState*>(resolveEnemyLifetime(enemyStepOrder_.handle(i)));
        if(!enemy||!enemy->active||enemy->destroyRequested||!aquiferEnemy(enemy->objectId))continue;
        auto* actor=steeringActor(*enemy);
        if(!actor)return run_.effectsSucceeded=false;
        if(!collideAquiferEnemy(*enemy,*actor))return false;
        if(enemy->objectId!=128||stopped())continue;
        auto& mohawk=steering_[enemy->auxiliaryState].mohawk;
        const auto bounds=downwell::contactPixelBounds(enemy->x,enemy->y,enemy->facing,1,338);
        for(unsigned j=i+1;j<enemyStepOrder_.size()&&enemyStepOrder_.object(j)==128;++j){
            const auto* other=resolveEnemyLifetime(enemyStepOrder_.handle(j));
            if(!other||!other->active||other->destroyRequested||
                !downwell::contactBoundsOverlap(bounds,downwell::contactPixelBounds(other->x,other->y,other->facing,1,338)))continue;
            auto& peer=steering_[other->auxiliaryState].mohawk;
            mohawk.bump(peer);peer.bump(mohawk);
        }
    }
    return true;
}

bool GameplayWorld::publishMohawkDraw(){
    for(unsigned i=0;i<enemyCount_;++i){
        auto& enemy=enemies_[i];
        if(enemy.objectId!=128||!enemy.active||enemy.destroyRequested)continue;
        if(!steeringActor(enemy))return run_.effectsSucceeded=false;
        auto& mohawk=steering_[enemy.auxiliaryState].mohawk;
        mohawk.aimDraw();
        if(!publishEnemySprite(enemy,mohawk.drawSprite)||
            !publishEnemyTransform(enemy,downwell::RunnerTransformField::scaleX,mohawk.drawFacing))return false;
        enemy.facing=mohawk.drawFacing;
    }
    return true;
}

bool GameplayWorld::collideSteeringEnemies(){
    // objPlayer_n contacts: typStompable (115) and typical damage (118, 173).
    for(unsigned i=0;i<enemyCount_;++i){
        auto& enemy=enemies_[i];
        if(!steeringObject(enemy.objectId)||aquiferEnemy(enemy.objectId)||!enemy.active||enemy.destroyRequested||enemy.health<=0)continue;
        auto* actor=steeringActor(enemy);
        if(!actor)return run_.effectsSucceeded=false;
        const long stompY=actor->stompCeilQ8()-176L*256;
        const downwell::ContactActor contact{enemy.x*256L,enemy.y*256L,enemy.facing,1,
            downwell::enemyContactMask(enemy.objectId,enemy.spriteId,enemy.maskId)};
        bool active=true;int health=enemy.health;decltype(run_.kills) defeated=0;
        bool succeeded=true;
        const auto damage=[&](int x,int y){
            compactDamageSlowdown();
            return succeeded=run_.contactDamageNumber(player_.frameStartXFixed(),player_.frameStartYFixed(),
                x,y,240,176)&&playPlayerHurt()&&compactTimeoutField();
        };
        const bool catacomb=downwell::catacombFlier(enemy.objectId);
        const bool candle=run_.upgrades.levels[7]!=0;
        const auto result=downwell::applyEnemyContact(enemy.objectId,contact,enemy.x,enemy.y,active,health,
            player_,health_,invulnerability_,defeated,[&]{
                return succeeded=!catacomb||!compactDamageEffectsAdmitted||compactBloodfx(
                    downwell::Fixed16::fromInteger(enemy.x+240),downwell::Fixed16::fromInteger(enemy.y+176));
            },candle,damage,downwell::NoContactRetirement{},stompY);
        if(!succeeded||!run_.effectsSucceeded)return run_.effectsSucceeded=false;
        if(result==downwell::EnemyContact::stomp){
            run_.soundPlayOL(122,50,false,true,"footsteps");
            // scrEnemyStomped: scrDamageToEnemy(100), hit and stomped; the
            // death, combo and reward follow in the jelly's next Step.
            actor->health-=100;actor->hit=true;actor->stomped=true;
            enemy.health=actor->health;
            if(run_.upgrades.levels[0]&&!compactExplodingKnees(enemy.x+240,enemy.y+176,
                240+int(downwell::roundGameMakerQ8(player_.frameStartXFixed())),
                176+int(downwell::roundGameMakerQ8(player_.frameStartYFixed())),true))return false;
            if(enemy.objectId==124&&steering_[enemy.auxiliaryState].flier.angry){
                downwell::applyEnemyDamage(enemy.x,enemy.y,player_,health_,invulnerability_,candle,damage);
                if(!succeeded)return false;
            }
        }
    }
    // Collision events with other enemies: jelly and neon red ball vs
    // subparentEnemy, red ball vs red ball. All read the other's published
    // builtin x/y.
    const auto otherBounds=[](const EnemyState& other){
        return downwell::contactWorldBounds({other.x*256L,other.y*256L,
            other.objectId==117?other.motionState:other.facing,other.imageScaleY(),
            downwell::enemyContactMask(other.objectId,other.spriteId,other.maskId)});
    };
    // Each enemy's published bounds, computed once per update. A contact
    // event changes only its own steering enemy (sprite, facing, activity;
    // never the published x/y), whose entry is recomputed after its events.
    downwell::ContactBounds others[enemyCapacity];
    bool known[enemyCapacity]{};
    const auto bounds=[&](unsigned j)->const downwell::ContactBounds&{
        if(!known[j]){others[j]=otherBounds(enemies_[j]);known[j]=true;}
        return others[j];
    };
    for(unsigned i=0;i<enemyCount_;++i){
        auto& self=enemies_[i];
        if(!steeringObject(self.objectId)||aquiferEnemy(self.objectId)||!self.active||self.destroyRequested)continue;
        const auto selfBounds=downwell::contactWorldBounds({self.x*256L,self.y*256L,self.facing,1,
            downwell::enemyContactMask(self.objectId,self.spriteId,self.maskId)});
        known[i]=false;
        for(unsigned j=0;j<enemyCount_&&j<enemyCapacity;++j){
            const auto& other=enemies_[j];
            if(j==i||!other.active||other.destroyRequested||(self.objectId==118&&other.objectId!=118))continue;
            if(!downwell::contactBoundsOverlap(selfBounds,bounds(j)))continue;
            auto* actor=steeringActor(self);
            if(!actor)return run_.effectsSucceeded=false;
            struct CollisionOps : SteeringOps {
                const EnemyState& other;
                bool otherPixel(bool vertical,std::int32_t& value){value=vertical?other.y+176:other.x+240;return true;}
            } ops{{*this,&self,*actor},other};
            if(downwell::catacombFlier(self.objectId)){
                steering_[self.auxiliaryState].flier.enemyContact(enemyRandom_);continue;
            }
            const bool collided=self.objectId==115?steering_[self.auxiliaryState].jelly.enemyContact(enemyRandom_,ops):
                steering_[self.auxiliaryState].ball.enemyContact(enemyRandom_,ops);
            if(!collided||!run_.effectsSucceeded)return run_.effectsSucceeded=false;
        }
        known[i]=false;
    }
    return true;
}

// ---- Compact W1.3 chains: boxes, scenery, debris and script effects ----

namespace {
using SceneryReal=downwell::MotionBinary64;
std::uint32_t bulletDirection(const GameplayWorld::BulletState& bullet){
    return bullet.kind==GameplayWorld::BulletState::legacy?bullet.trajectory.direction:bullet.shot.direction;
}
// Shots face their bDir; masks rotate by the nearest quarter turn, as the
// machine gun's 267..273 always did. Local (x,y) maps to (y,-x) at 270.
downwell::ContactBounds rotatedShotBounds(int sprite,std::uint32_t direction,int x,int y){
    const auto l=downwell::contactSpriteBounds(sprite);
    switch(((direction+0x20000000u)>>30)&3u){
        case 0:return {x+l.left,x+l.right,y+l.top,y+l.bottom};
        case 1:return {x+l.top,x+l.bottom,y-l.right+1,y-l.left+1};
        case 2:return {x-l.right+1,x-l.left+1,y-l.bottom+1,y-l.top+1};
        default:return {x-l.bottom+1,x-l.top+1,y+l.left,y+l.right};
    }
}
}

bool GameplayWorld::resetCompactScenery(){
    compactEffects_.clear();scenery_.clear();sceneryRepaintCount_=catacombRepaintCount_=0;
    staleRowsFirst_=staleRowsEnd_=0;
    // scrPlayerInit: aimAngle = 0, burstCount = 0; room instances are gone.
    guns_.clear();aimAngle_=0;burstCount_=0;burstAlarm_=-1;
    if(!compactDebris_.clear())return run_.effectsSucceeded=false;
    for(unsigned i=0;i<compactBoneEnd_;++i)compactBones_[i].live=false;
    compactBoneEnd_=0;
    clearCompactUpgrades();
    {struct Hooks{bool retire(std::uint32_t,const downwell::CorpseAnimation&){return true;}} hooks;
        if(!compactCorpses_.clear(hooks))return run_.effectsSucceeded=false;}
    // Result Create clears pTimeStop; the next room's player is new.
    return resetCompactTimeStop();
}

bool GameplayWorld::publishSceneryRepaint(int x,int y){
    if(sceneryRepaintCount_==downwell::gameplaySceneryRepaintCapacity)return run_.effectsSucceeded=false;
    sceneryRepaintX_[sceneryRepaintCount_]=x-240;sceneryRepaintY_[sceneryRepaintCount_++]=y-176;
    return true;
}

int GameplayWorld::spawnCompactCurrency(int amount,int x,int y,bool attracted){
    if(!run_.effectsSucceeded)return -1;
    unsigned next=downwell::compactCurrencySlots(gems_,gemSlotEnd_);
    unsigned available=gemCapacity-next;
    // Exhausted keys cannot alias a retired lifetime. Bound births before
    // Create consumes RNG, just as for exhausted storage capacity.
    const std::uint32_t identities=nextGemLifetimeId_?0xffffffffu-nextGemLifetimeId_+1u:0u;
    if(identities<available)available=identities;
    int last=-1;
    const auto reward=downwell::spawnCurrencyReward(amount,x,y,attracted,available,enemyRandom_,
        [&](const downwell::CurrencyBirth& birth){
        last=int(next);
        GemState& gem=gems_[next++];
        gem.lifetimeId=nextGemLifetimeId_++;
        gem.large=birth.large;gem.amount=birth.amount;gem.age=0;
        gem.x=x;gem.y=y;gem.preciseX=long(x)*256L;gem.preciseY=long(y)*256L;
        gem.motion=birth.motion;
        gem.speedX=downwell::GemMotion::q8(gem.motion.vx);
        gem.speedY=downwell::GemMotion::q8(gem.motion.vy);
        gem.attracted=attracted;gem.active=true;
    },run_.upgrades.levels[10]!=0,run_.stage.area);
    gemSlotEnd_=next;
    if(!reward.complete){run_.effectsSucceeded=false;return -1;}
    return last;
}

// gemChunk's with-blocks: objCurrency Create (with its RNG), then ugrav
// 0.045, xsp/ysp random_range draws, Alarm 0 = 20, Alarm 3 = 60, and the
// opened chunk's getAmount 10/size 1. ugravhard is not modelled by GemMotion.
int GameplayWorld::spawnCompactBurstGem(int x,int y,long xRange,long xLow,long yRange,long yLow,int amount,bool large){
    if(!run_.effectsSucceeded)return -1;
    const unsigned next=downwell::compactCurrencySlots(gems_,gemSlotEnd_);
    gemSlotEnd_=next;
    if(next>=gemCapacity||!nextGemLifetimeId_||xRange<=0||yRange<=0){run_.effectsSucceeded=false;return -1;}
    GemState& gem=gems_[next];
    gem.motion.initialize(x,y,false,enemyRandom_,run_.upgrades.levels[10]!=0,run_.stage.area);
    gem.motion.gravity=576;
    gem.motion.vx=long(enemyRandom_.randomIntegerSmall(std::uint32_t(xRange)))+xLow;
    gem.motion.vy=long(enemyRandom_.randomIntegerSmall(std::uint32_t(yRange)))+yLow;
    gem.motion.lifetime.obtainAt=20;gem.motion.lifetime.suckAt=60;
    gem.lifetimeId=nextGemLifetimeId_++;
    gem.large=large;gem.amount=amount;gem.age=0;
    gem.x=x;gem.y=y;gem.preciseX=long(x)*256L;gem.preciseY=long(y)*256L;
    gem.speedX=downwell::GemMotion::q8(gem.motion.vx);
    gem.speedY=downwell::GemMotion::q8(gem.motion.vy);
    gem.attracted=false;gem.active=true;
    gemSlotEnd_=next+1;
    return int(next);
}

bool GameplayWorld::attractCompactGem(int slot){
    if(slot<0||unsigned(slot)>=gemSlotEnd_||!gems_[slot].active)return run_.effectsSucceeded=false;
    gems_[slot].motion.attracted=true;gems_[slot].attracted=true;return true;
}

bool GameplayWorld::spawnCompactDebris(downwell::Fixed16 x,downwell::Fixed16 y,std::uint32_t& handle){
    if(!run_.effectsSucceeded)return run_.effectsSucceeded=false;
    handle=compactDebris_.create(x,y,run_.stage.area,enemyRandom_);
    return run_.effectsSucceeded=handle!=0;
}

// sParentSolid (56) or parentWall (57) place_meeting for a rectangle mask:
// generated walls, live boxes and shop walls, plus thin platforms for 56.
// Whether a projectile's line meets unbreakable terrain: the segment
// resolver when configured, otherwise the point resolver over the line's
// bounds (fixtures that compare the two). Shots and casings both ask here.
bool GameplayWorld::segmentSolid(const downwell::ProjectileSegment& path)const{
    if(!solidResolver_)return false;
    if(segmentResolver_)return segmentResolver_(solidResolverContext_,path);
    const int left=path.x.pixel<path.endX.pixel?path.x.pixel:path.endX.pixel;
    const int right=path.x.pixel>path.endX.pixel?path.x.pixel:path.endX.pixel;
    const int top=path.y.pixel<path.endY.pixel?path.y.pixel:path.endY.pixel;
    const int bottom=path.y.pixel>path.endY.pixel?path.y.pixel:path.endY.pixel;
    for(int y=top;y<=bottom;++y)
        for(int x=left;x<=right;++x)
            if(solidResolver_(solidResolverContext_,x,y)&&path.intersects(x,x+1,y,y+1))return true;
    return false;
}


bool GameplayWorld::solidMeetingQ16(int mask,std::int32_t x,std::int32_t y,bool platforms,bool& hit){
    downwell::ContactBounds bounds;
    if(!run_.effectsSucceeded||!downwell::CurrencyCollisionBounds::calculateMaskQ16(mask,x,y,bounds))
        return run_.effectsSucceeded=false;
    return solidContact(bounds,platforms,hit);
}
bool GameplayWorld::solidMeetingPixel(int mask,int x,int y,bool platforms,bool& hit){
    if(x< -32767||x>32767||y< -32767||y>32767)return run_.effectsSucceeded=false;
    return solidMeetingQ16(mask,x*65536,y*65536,platforms,hit);
}

bool GameplayWorld::solidContact(const downwell::ContactBounds& bounds,bool platforms,bool& hit){
    bool found=false;
    if(solidContactResolver_){
        if(!solidContactResolver_(solidResolverContext_,bounds,platforms,found))return run_.effectsSucceeded=false;
        if(!found&&!run_.shops.visitWallContacts(bounds,[&](){found=true;return true;}))return run_.effectsSucceeded=false;
        hit=found;return true;
    }
    if(wallContactResolver_&&(!platforms||platformContactResolver_)){
        unsigned count=0;
        if(!wallContactResolver_(solidResolverContext_,bounds,1,count))return run_.effectsSucceeded=false;
        found=count!=0;
    }else if(solidResolver_){
        // Worlds with only a point resolver (host fixtures) scan the mask's
        // pixel box, as compactCorpseMeeting does; without any resolver
        // nothing is solid. The game always installs contact resolvers.
        for(int py=bounds.top;py<bounds.bottom&&!found;++py)
            for(int px=bounds.left;px<bounds.right&&!found;++px)
                found=solidResolver_(solidResolverContext_,px-240,py-176);
        platforms=false;
    }else platforms=false;
    if(!found&&!run_.shops.visitWallContacts(bounds,[&](){found=true;return true;}))return run_.effectsSucceeded=false;
    if(!found&&platforms&&!platformContactResolver_(solidResolverContext_,bounds,found))return run_.effectsSucceeded=false;
    hit=found;return true;
}

// scrInView(0,0,0) against the published view of this Step.
bool GameplayWorld::compactInView(int x,int y,bool& visible)const{
    return downwell::boneInPublishedViewQ8(x,y,boneViewLeft_,std::int32_t(boneViewTopQ8_),160,284,visible);
}

struct GameplayWorld::SceneryOps {
    using Real=downwell::MotionBinary64;
    GameplayWorld& world;
    int x,y;                // caller's builtin position, room coordinates
    int gem=-1;             // myGem: the caller's latest objCurrency birth
    std::uint32_t debris=0; // the latest breakablesDebris birth
    bool changed=false,destroyed=false;
    bool fail(){return world.run_.effectsSucceeded=false;}
    bool sound(int id,int priority,int loop,int cut){
        world.run_.soundPlay(id,priority,loop!=0,cut!=0);
        return world.run_.effectsSucceeded;
    }
    bool movingFx(downwell::Fixed16 px,downwell::Fixed16 py,int sprite,downwell::RunnerImageValue rate,
        downwell::Fixed16 angle,downwell::Fixed16 speed){
        return world.compactEffects_.spawnMoving(px,py,sprite,rate,angle,speed)||fail();
    }
    bool appearanceChanged(){changed=true;return true;}
    // scrOutofview: instance_destroy outside the rmMain band; the event goes on.
    bool outOfView(int py,bool& retire){
        const long top=world.boneViewTopQ8_/256;
        retire=py<top-160||py>top+3000;
        if(retire)destroyed=true;
        return true;
    }
    bool outOfView(){bool retire;return outOfView(y,retire);}
    // scrCurrencySpawn: neither 289 nor 295 is a subparentEnemy child.
    bool currency(int amount){gem=world.spawnCompactCurrency(amount,x-240,y-176,false);return gem>=0;}
    bool currency(int amount,int){return currency(amount);}
    bool attractGem(){return world.attractCompactGem(gem);}
    bool createDebris(){return world.spawnCompactDebris(downwell::Fixed16::fromInteger(x),downwell::Fixed16::fromInteger(y),debris);}
    bool debrisYSpeed(downwell::Fixed16 value){
        auto* effect=world.compactDebris_.get(debris);
        if(!effect||!effect->setYSpeed(value))return fail();
        return true;
    }
    bool sprite(int){changed=true;return true;}
    // Collision with objPlayer_n: objPlayer_n.ysp > 0, then scrFjump/scrSShake.
    bool playerYSpeed(int& fifths){fifths=int(world.player_.speedYFifths());return true;}
    bool playStyle(int& style){style=int(world.run_.playStyle);return true;}
    bool jump(int,Real){world.player_.stompBounce();return true;}
    bool shake(int amount,int duration){return world.requestCameraShake(amount,duration);}
    bool explodingKnees(bool& knees){knees=world.run_.upgrades.levels[0]!=0;return true;}
    bool createBlast(){return world.createCompactBlast(276,x,y);}
    // Torch: place_meeting with its own sprite mask.
    bool solid(int px,int py,bool& hit){return world.solidMeetingPixel(568,px,py,true,hit);}
    bool wall(int px,int py,bool& hit){return world.solidMeetingPixel(568,px,py,false,hit);}
    bool destroy(){destroyed=true;return true;}
    bool createFire(int px,int py){
        auto* fire=downwell::CompactScenery::append(world.scenery_.fires,world.scenery_.fireEnd);
        if(!fire)return fail();
        fire->create(px,py);fire->birth=world.tick_;return true;
    }
    bool inView(int px,int py,bool& visible){return world.compactInView(px,py,visible)||fail();}
    // gemChunk.
    bool openMask(){return true;} // gemChunkSolidAt reads the opened flag.
    bool flash(downwell::Fixed16 px,downwell::Fixed16 py){return world.run_.emitFlash<3,0,5>(px,py,world.enemyRandom_);}
    bool burstGem(long xRange,long xLow,long yRange,long yLow,int amount,bool large){
        gem=world.spawnCompactBurstGem(x-240,y-176,xRange,xLow,yRange,yLow,amount,large);
        return gem>=0;
    }
};

namespace {
bool repaintGemChunk(GameplayWorld& world,const downwell::CompactGemChunkRecord& r,
                     bool (GameplayWorld::*publish)(int,int)){
    return (world.*publish)(r.x-8,r.y-8)&&(world.*publish)(r.x+8,r.y-8)&&
           (world.*publish)(r.x-8,r.y+8)&&(world.*publish)(r.x+8,r.y+8);
}
}

bool GameplayWorld::createCompactScenery(const downwell::DeferredCreateInstance& command){
    if(!run_.effectsSucceeded)return run_.effectsSucceeded=false;
    auto& sc=scenery_;
    if(command.objectId==289){
        auto* r=downwell::CompactScenery::append(sc.scattered,sc.scatteredEnd);
        if(!r)return run_.effectsSucceeded=false;
        r->x=command.x;r->y=command.y;r->scaleX=command.integerScaleX<0?-1:1;r->birth=tick_;
        r->scatterType=command.integerImageIndex;
        return true;
    }
    if(command.objectId==293){
        auto* r=downwell::CompactScenery::append(sc.gemChunks,sc.gemChunkEnd);
        if(!r)return run_.effectsSucceeded=false;
        r->x=command.x;r->y=command.y;r->birth=tick_;
        r->alarm[1]=command.alarms.get(1);r->alarm[2]=command.alarms.get(2);
        return true;
    }
    if(command.objectId==296){
        auto* r=downwell::CompactScenery::append(sc.torches,sc.torchEnd);
        if(!r)return run_.effectsSucceeded=false;
        r->x=command.x;r->y=command.y;r->birth=tick_;
        return true;
    }
    if(command.objectId==102){
        auto* r=downwell::CompactScenery::append(sc.traps,sc.trapEnd);
        if(!r)return run_.effectsSucceeded=false;
        r->x=command.x;r->y=command.y;r->birth=tick_;
        return true;
    }
    if(command.objectId==297||command.objectId==299||command.objectId==300){
        auto* r=downwell::CompactScenery::append(sc.decor,sc.decorEnd);
        if(!r)return run_.effectsSucceeded=false;
        r->objectId=command.objectId;r->x=command.x;r->y=command.y;r->birth=tick_;
        r->frame=command.objectId==297?command.integerImageIndex:0;
        return true;
    }
    return true;
}

// ---- C1.2 catacomb scenery -------------------------------------------------
struct GameplayWorld::CatacombOps {
    GameplayWorld& world;
    int x,y;
    downwell::CompactSpikeTrapRecord* trap=nullptr;
    downwell::CompactCatacombDecorRecord* decor=nullptr;
    downwell::ContactBounds player()const{
        return downwell::contactWorldBounds({240L*256+world.player_.offsetXFixed(),
            176L*256+world.player_.offsetYFixed(),1,1,31});
    }
    bool stopped()const{return world.stopped();}
    bool boundToField(bool& bound){bound=world.timeStopBound(585,x,y);return true;}
    bool hardActivate()const{return world.hardSpikeActivate_;}
    bool hard()const{return world.run_.hardMode;}
    int level()const{return world.run_.stage.level;}
    downwell::CompactSpikeTrapRecord* trapAt(int px,int py){return world.spikeTrapAt(px,py);}
    // place_meeting(x, y-2, objPlayer_n) with mask16, and objPlayer_n.grounded.
    bool playerOnTop(bool& on){
        on=!world.gardenRoom_&&world.player_.grounded()&&
            downwell::contactBoundsOverlap(player(),{x-8,x+8,y-10,y+6});
        return true;
    }
    // collision_rectangle(x-7, y-8, x+7, y-16, objPlayer_n): inclusive edges.
    bool playerInSpikes(bool& hit){
        hit=downwell::contactBoundsOverlap(player(),{x-7,x+8,y-16,y-7});
        return true;
    }
    bool damage(){return world.spikeTrapDamage(x,y);}
    bool sound(int id){world.run_.soundPlay(id,80,false,true);return world.run_.effectsSucceeded;}
    bool flash(){
        return world.compactEffects_.spawnMoving(downwell::Fixed16::fromInteger(x),downwell::Fixed16::fromInteger(y-6),
            96,downwell::RunnerImageValue{0x3f333333u},downwell::Fixed16{},downwell::Fixed16{})||
            (world.run_.effectsSucceeded=false);
    }
    bool art(){
        if(trap)world.publishSpikeTrapArt(*trap);
        else world.publishDecorArt(*decor);
        return true;
    }
    bool artOf(const downwell::CompactSpikeTrapRecord& other){world.publishSpikeTrapArt(other);return true;}
    // place_meeting(px, py, parentWall) with the instance's mask: walls, live
    // boxes and spike traps (indexed as wall contacts), shop furniture.
    bool wall(int mask,int px,int py,bool& hit){return world.solidMeetingPixel(mask,px,py,false,hit);}
};

downwell::CompactSpikeTrapRecord* GameplayWorld::spikeTrapAt(int x,int y){
    for(unsigned i=0;i<scenery_.trapEnd;++i){auto& r=scenery_.traps[i];
        if(r.live&&r.x==x&&r.y==y)return &r;}
    return nullptr;
}

// spikeTrap Step in creation order. A trap made rusty by its left neighbour
// repeats its first Step this update when it comes later, else next update.
bool GameplayWorld::stepSpikeTraps(){
    for(unsigned i=0;i<scenery_.trapEnd;++i){
        auto& r=scenery_.traps[i];
        if(!r.live||r.birth==tick_)continue;
        CatacombOps ops{*this,r.x,r.y,&r};
        if(!r.step(enemyRandom_,ops)||!run_.effectsSucceeded)return run_.effectsSucceeded=false;
    }
    return true;
}

// catacombThings 297, Cobweb 299, Chain 300, after Torch 296.
bool GameplayWorld::stepCatacombDecor(){
    for(unsigned i=0;i<scenery_.decorEnd;++i){
        auto& r=scenery_.decor[i];
        if(!r.live||r.birth==tick_)continue;
        CatacombOps ops{*this,r.x,r.y,nullptr,&r};
        if(!r.allSet&&!r.firstStep(ops))return run_.effectsSucceeded=false;
        if(r.objectId==300&&!r.chainStep(ops))return run_.effectsSucceeded=false;
        if(!run_.effectsSucceeded)return false;
    }
    return true;
}

// spikeTrap End Step: scrOutofview destroys it 160 above the view (and 3000
// below), taking its wall contact with it. Decor records have no further
// events; they are released 320 above the view, past any repaint.
bool GameplayWorld::retireCatacombScenery(){
    const long top=boneViewTopQ8_/256;
    for(unsigned i=0;i<scenery_.trapEnd;++i){
        auto& r=scenery_.traps[i];
        if(!r.live||(r.y>=top-160&&r.y<=top+3000))continue;
        r.live=false;
        if(terrainRemoval_&&!terrainRemoval_(terrainRemovalContext_,102,r.x,r.y))return run_.effectsSucceeded=false;
    }
    for(unsigned i=0;i<scenery_.decorEnd;++i){
        auto& r=scenery_.decor[i];
        if(r.live&&r.y-r.length<top-320)r.live=false;
    }
    return true;
}

// scrTypicalDamage(global.spikeDmg 1, 3, 2) from the trap's x/y, as the
// enemies' contact damage applies it (applyEnemyContact).
bool GameplayWorld::spikeTrapDamage(int x,int y){
    if(dead()||invulnerability_!=0||health_<=0)return true;
    --health_;
    compactDamageSlowdown();
    if(!run_.contactDamageNumber(player_.frameStartXFixed(),player_.frameStartYFixed(),x-240,y-176,240,176)||
       !playPlayerHurt()||!compactTimeoutField())return run_.effectsSucceeded=false;
    // scrPDamage's alarm[1] (90, or 240 with the candle) counts from the next
    // update's alarms; the contact pass below already counts this one down.
    invulnerability_=(run_.upgrades.levels[7]?240:90)+1;
    player_.contactKnockback(x-240,y-176);
    return true;
}

void GameplayWorld::publishDecorArt(const downwell::CompactCatacombDecorRecord& r){
    publishCatacombArt(r.x-16,r.y-16-(r.length>16?r.length-16:0),r.x+24,r.y+24);
}

void GameplayWorld::publishCatacombArt(int left,int top,int right,int bottom){
    const int viewTop=int(boneViewTopQ8_/256);
    if(bottom<=viewTop-32||top>=viewTop+284+32){invalidateCatacombRows(top,bottom);return;}
    // Spike traps can change together in hard mode. Keep their repaint
    // traffic from exhausting the cell list used by torch and box updates.
    for(int cy=((top+8)&~15);cy-8<bottom;cy+=16)
        for(int cx=((left+8)&~15);cx-8<right;cx+=16){
            bool known=false;
            for(unsigned i=0;i<catacombRepaintCount_&&!known;++i)
                known=catacombRepaints_[i].x==cx&&catacombRepaints_[i].y==cy;
            if(known)continue;
            if(catacombRepaintCount_==downwell::gameplaySceneryRepaintCapacity){
                invalidateCatacombRows(top,bottom);
                return;
            }
            catacombRepaints_[catacombRepaintCount_++]={cx,cy};
        }
}

void GameplayWorld::invalidateCatacombRows(int top,int bottom){
    if(staleRowsFirst_>=staleRowsEnd_){staleRowsFirst_=top;staleRowsEnd_=bottom;}
    else{if(top<staleRowsFirst_)staleRowsFirst_=top;if(bottom>staleRowsEnd_)staleRowsEnd_=bottom;}
}

bool GameplayWorld::advanceCompactSceneryAlarm(unsigned alarm){
    // spikeTrap (102) Alarms 0 and 1 write only their own trap and draw no
    // RNG, so their place after the enemies keeps the stream.
    if(alarm<2)for(unsigned i=0;i<scenery_.trapEnd;++i){
        auto& r=scenery_.traps[i];
        if(!r.live||!downwell::AlarmBank::advanceValue(r.alarm[alarm]))continue;
        const unsigned shown=r.spikesDrawn()?r.spikeFrame():8u;
        if(alarm==0)r.alarm0();else r.alarm1();
        if((r.spikesDrawn()?r.spikeFrame():8u)!=shown)publishSpikeTrapArt(r);
    }
    if(alarm<3)for(unsigned i=0;i<scenery_.gemChunkEnd;++i){
        auto& r=scenery_.gemChunks[i];
        if(!r.live||!downwell::AlarmBank::advanceValue(r.alarm[alarm]))continue;
        SceneryOps ops{*this,r.x,r.y};
        const bool ok=alarm==0?r.alarm0(enemyRandom_,ops):alarm==1?r.alarm1(enemyRandom_,ops):r.alarm2(enemyRandom_,ops);
        if(!ok||!run_.effectsSucceeded)return run_.effectsSucceeded=false;
        if(ops.changed&&!repaintGemChunk(*this,r,&GameplayWorld::publishSceneryRepaint))return false;
    }
    if(alarm<3&&compactDebris_.size()&&
       !compactDebris_.advanceAlarm(compactDebris_.beginPhase(),alarm))return run_.effectsSucceeded=false;
    return true;
}

bool GameplayWorld::advanceCompactSceneryAnimation(){
    if(compactEffects_.size()&&!compactEffects_.advanceAnimation(compactEffects_.beginPhase()))
        return run_.effectsSucceeded=false;
    for(unsigned i=0;i<scenery_.gemChunkEnd;++i){
        auto& r=scenery_.gemChunks[i];
        if(!r.live||!r.imageSpeed)continue;
        const unsigned before=r.frame();
        r.advanceImage();
        if(r.frame()!=before&&!repaintGemChunk(*this,r,&GameplayWorld::publishSceneryRepaint))return false;
    }
    if(compactDebris_.size()&&
       !compactDebris_.advanceAnimation(compactDebris_.beginPhase()))return run_.effectsSucceeded=false;
    for(unsigned i=0;i<scenery_.grassEnd;++i)if(scenery_.grass[i].live)scenery_.grass[i].advanceImage();
    return true;
}

// Object order: Scattered16 289, gemChunk 293, TorchFire 295, Torch 296.
// Births of this Step (builder rows, torch fires) wait for the next one.
bool GameplayWorld::stepCompactScenery(){
    auto& sc=scenery_;
    for(unsigned i=0;i<sc.scatteredEnd;++i){
        auto& r=sc.scattered[i];
        if(!r.live||r.birth==tick_)continue;
        SceneryOps ops{*this,r.x,r.y};
        if(!downwell::ScatteredEvents::step(r,enemyRandom_,ops)||!run_.effectsSucceeded)return run_.effectsSucceeded=false;
        if(ops.destroyed)r.live=false;
        if(ops.changed&&!publishSceneryRepaint(r.x,r.y))return false;
    }
    for(unsigned i=0;i<sc.gemChunkEnd;++i){
        auto& r=sc.gemChunks[i];
        if(!r.live||r.birth==tick_)continue;
        SceneryOps ops{*this,r.x,r.y};
        if(!r.step(enemyRandom_,ops)||!run_.effectsSucceeded)return run_.effectsSucceeded=false;
        if(ops.changed&&!repaintGemChunk(*this,r,&GameplayWorld::publishSceneryRepaint))return false;
    }
    for(unsigned i=0;i<sc.fireEnd;++i){
        auto& r=sc.fires[i];
        if(!r.live||r.birth==tick_)continue;
        if(!timeStopBound(710,r.x,r.y))continue; // The whole Step is TimeStopBound.
        SceneryOps ops{*this,r.x,r.y};
        if(!r.step(enemyRandom_,ops)||!run_.effectsSucceeded)return run_.effectsSucceeded=false;
        if(ops.destroyed)r.live=false;
    }
    const long top=boneViewTopQ8_/256;
    for(unsigned i=0;i<sc.torchEnd;++i){
        auto& r=sc.torches[i];
        if(!r.live||r.birth==tick_)continue;
        if(r.allSet){
            // No further events: the record only keeps its art. Release it
            // once well above every view that could still repaint it.
            if(r.y<top-320)r.live=false;
            continue;
        }
        SceneryOps ops{*this,r.x,r.y};
        if(!r.step(ops)||!run_.effectsSucceeded)return run_.effectsSucceeded=false;
        if(ops.destroyed)r.placement=-1;
        if(ops.changed&&!publishSceneryRepaint(r.x,r.y+1))return false;
    }
    if(sc.decorEnd&&!stepCatacombDecor())return false;
    if(sc.catacomb()&&!retireCatacombScenery())return false;
    return !sc.grassEnd||stepGardenGrass();
}

// Collision events with objPlayer_n, after the ordinary Step.
bool GameplayWorld::collideCompactScenery(){
    if(dead())return true;
    const auto player=downwell::contactWorldBounds({240L*256+player_.offsetXFixed(),176L*256+player_.offsetYFixed(),1,1,31});
    auto& sc=scenery_;
    for(unsigned i=0;i<sc.scatteredEnd;++i){
        auto& r=sc.scattered[i];
        if(!r.live||!downwell::contactBoundsOverlap(player,downwell::contactPixelBounds(r.x,r.y,r.scaleX,1,550)))continue;
        SceneryOps ops{*this,r.x,r.y};
        if(!downwell::ScatteredEvents::playerContact(r,enemyRandom_,ops)||!run_.effectsSucceeded)return run_.effectsSucceeded=false;
    }
    for(unsigned i=0;i<sc.fireEnd;++i){
        auto& r=sc.fires[i];
        if(!r.live||!r.masked||!r.active||player_.speedYFifths()<=0||
           !downwell::contactBoundsOverlap(player,downwell::contactPixelBounds(r.x,r.y,1,1,710)))continue;
        r.objHp=0;r.stomped=1;
        player_.stompBounce(); // scrFjump(0,2.5), or 1.5 for style 2.
        if(!requestCameraShake(2,4))return false;
        if(run_.upgrades.levels[0]){
            if(!createCompactBlast(276,r.x,r.y))return false;
            run_.soundPlay(91+int(enemyRandom_.chooseIndexSmall(3)),60,false,true);
        }
    }
    return true;
}

// scrBulCheckSolid's subparentSolidWall line: an unopened gem chunk takes
// the damage while wallHp > 0 and stops the shot; at 0 the shot passes.
bool GameplayWorld::hitGemChunk(const downwell::ProjectileSegment& path,int damage,bool& hit,bool& consumed){
    hit=consumed=false;
    for(unsigned i=0;i<scenery_.gemChunkEnd;++i){
        auto& r=scenery_.gemChunks[i];
        if(!r.live||r.opened)continue;
        const auto b=downwell::contactPixelBounds(r.x-240,r.y-176,1,1,569);
        if(!path.intersects(b.left,b.right,b.top,b.bottom))continue;
        hit=true;
        if(r.wallHp>0){r.wallHp-=damage;r.hit=1;consumed=true;}
        return true;
    }
    return true;
}

// Without a wall on the line: place_meeting(x,y,parentShootableThing).
bool GameplayWorld::hitCompactShootable(const downwell::ProjectileSegment& path,const BulletState& bullet,bool& consumed){
    consumed=false;
    downwell::RunnerImageValue bx,by;std::int32_t px,py;
    if(!downwell::ProjectilePublication::coordinate(path.x,240,bx)||
       !downwell::ProjectilePublication::coordinate(path.y,176,by)||
       !bx.roundPixel(px)||!by.roundPixel(py))return run_.effectsSucceeded=false;
    const auto shot=rotatedShotBounds(bullet.sprite,bulletDirection(bullet),px,py);
    const int damage=bullet.damage;
    if(guns_.moduleEnd){
        bool module=false;
        if(!hitGunModule(shot,damage,module))return false;
        if(module){consumed=true;return true;}
    }
    if(aquifer_.clamCount)if(auto* clam=clamAt(shot)){
        if(clam->health<=0)return true;
        clam->health-=damage;
        clam->hit=true;
        downwell::RunnerImageValue angle;
        downwell::Fixed16 qx,qy,qa;
        if(!downwell::ProjectilePublication::angle(bulletDirection(bullet),angle)||
           !downwell::Fixed16::fromBinary32(bx.bits,qx)||!downwell::Fixed16::fromBinary32(by.bits,qy)||
           !downwell::Fixed16::fromBinary32(angle.bits,qa)||!compactEffects_.spawnNoLoop(qx,qy,605,fourTenths,qa))
            return run_.effectsSucceeded=false;
        consumed=true;
        return true;
    }
    auto& sc=scenery_;
    // objGrass (rmMenu): objHp 1, hitEffect 0; a laid grass has noMask.
    for(unsigned i=0;i<sc.grassEnd;++i){
        auto& r=sc.grass[i];
        if(!r.live||!r.active||!downwell::contactBoundsOverlap(shot,downwell::contactPixelBounds(r.x,r.y,1,1,r.sprite)))continue;
        if(r.objHp<=0)return true;
        r.objHp-=damage;consumed=true;return true;
    }
    for(unsigned i=0;i<sc.scatteredEnd;++i){
        auto& r=sc.scattered[i];
        if(!r.live||!downwell::contactBoundsOverlap(shot,downwell::contactPixelBounds(r.x,r.y,r.scaleX,1,550)))continue;
        if(r.objHp<=0)return true;
        r.objHp-=damage;r.hit=1;
        downwell::RunnerImageValue angle;downwell::Fixed16 qx,qy,qa;
        if(!downwell::ProjectilePublication::angle(bulletDirection(bullet),angle)||
           !downwell::Fixed16::fromBinary32(bx.bits,qx)||!downwell::Fixed16::fromBinary32(by.bits,qy)||
           !downwell::Fixed16::fromBinary32(angle.bits,qa)||!compactEffects_.spawnNoLoop(qx,qy,605,fourTenths,qa))
            return run_.effectsSucceeded=false;
        consumed=true;return true;
    }
    for(unsigned i=0;i<sc.fireEnd;++i){
        auto& r=sc.fires[i];
        if(!r.live||!r.masked||!downwell::contactBoundsOverlap(shot,downwell::contactPixelBounds(r.x,r.y,1,1,710)))continue;
        if(r.objHp<=0)return true;
        r.objHp-=damage;r.hit=1; // parentShootableThing's hitEffect stays 0.
        consumed=true;return true;
    }
    // objDeadBody (maskDead 599) is shootable only with Rest in Pieces: its
    // objHp is 0 otherwise. Its Create sets hitEffect, as Scattered16's does.
    if(!run_.upgrades.levels[3]||!compactCorpses_.size())return true;
    bool met=false,ok=true;
    struct Hooks{} hooks;
    if(!compactCorpses_.dispatch(compactCorpses_.beginPhase(),[&](auto,downwell::CorpseParticle& corpse){
        if(met)return true;
        std::int32_t cx,cy;
        if(!corpse.x.roundPixel(cx)||!corpse.y.roundPixel(cy))return false;
        if(!downwell::contactBoundsOverlap(shot,downwell::contactPixelBounds(cx,cy,1,1,599)))return true;
        met=true;
        bool applied;
        if(!corpse.damage(damage,applied))return false;
        if(!applied)return true;
        downwell::RunnerImageValue angle;downwell::Fixed16 qx,qy,qa;
        ok=downwell::ProjectilePublication::angle(bulletDirection(bullet),angle)&&
           downwell::Fixed16::fromBinary32(bx.bits,qx)&&downwell::Fixed16::fromBinary32(by.bits,qy)&&
           downwell::Fixed16::fromBinary32(angle.bits,qa)&&compactEffects_.spawnNoLoop(qx,qy,605,fourTenths,qa);
        consumed=true;return ok;
    },hooks))return run_.effectsSucceeded=false;
    return true;
}

bool GameplayWorld::sceneryAppearance(int objectId,int x,int y,int& sprite,int& frame)const{
    if(objectId==289){
        for(unsigned i=0;i<scenery_.scatteredEnd;++i){const auto& r=scenery_.scattered[i];
            if(r.live&&r.x==x&&r.y==y){sprite=r.spriteId;return true;}
        }
    }else if(objectId==293){
        for(unsigned i=0;i<scenery_.gemChunkEnd;++i){const auto& r=scenery_.gemChunks[i];
            if(r.live&&r.x==x&&r.y==y){sprite=r.sprite;frame=int(r.frame());return true;}
        }
    }else if(objectId==296){
        for(unsigned i=0;i<scenery_.torchEnd;++i){const auto& r=scenery_.torches[i];
            if(!r.live||r.x!=x||r.y!=y||!r.allSet)continue;
            if(r.placement<0)return false;
            frame=r.placement;return true;
        }
    }
    return true;
}

bool GameplayWorld::gemChunkSolidAt(int x,int y)const{
    for(unsigned i=0;i<scenery_.gemChunkEnd;++i){const auto& r=scenery_.gemChunks[i];
        if(r.live&&r.x==x&&r.y==y)return !r.opened;
    }
    return true;
}

// objBox_n Step (BoxDestructionScript in whole room pixels, W3.20): at no
// health, the break sound on waterThings, smoke at y + 4, the flash, the
// 603 splash at y + 12; Gunpowder Blocks' (global.ug[5]) upward bulletDrone
// and Alarm 0 = 5 on each boxed neighbour 16 pixels away; then the destroy
// request, two debris and the gem reward outside area 4. A callback may
// change or compact the box, so it is re-read after each one.
bool GameplayWorld::stepCompactBox(unsigned index){
    const downwell::InstanceHandle key{index,breakables_[index].lifetimeId};
    if(!run_.effectsSucceeded)return false;
    const auto fail=[&]{return run_.effectsSucceeded=false;};
    const auto at=[](int v){return downwell::Fixed16::fromInteger(v);};
    int x=0,y=0;downwell::CompactBoxState state;
    const auto refresh=[&]{
        const auto* box=findBreakable(key);
        if(!box||!run_.effectsSucceeded)return false;
        x=box->x+240;y=box->y+176;state=box->state;return true;
    };
    if(!refresh())return fail();
    if(!state.exhausted())return true;
    run_.soundPlayOL(state.breakSound,50,false,true,"waterThings");
    if(!refresh()||!emitBoxSmoke(at(x),at(y+4))||!refresh()||!emitBoxFlash(at(x),at(y))||!refresh()||
       !compactEffects_.spawnNoLoop(at(x),at(y+12),603,downwell::RunnerImageValue{0x3f000000u},at(270)))
        return fail();
    if(run_.upgrades.levels[5]){
        if(!refresh())return fail();
        BulletState* shot=createDroneBullet(x,y,270,4);
        if(!run_.effectsSucceeded)return false;
        if(shot){shot->shot.direction=downwell::RangedShot::degreesToTurns(90);shot->damage=20;}
        run_.soundPlay(342,50,false,true);
        const int dx[]={0,16,0,-16},dy[]={-16,0,16,0};
        for(unsigned n=0;n<4;++n){
            if(!refresh())return fail();
            // instance_place(x, y, objBox_n) with the caller's 16-pixel mask.
            const int px=x+dx[n],py=y+dy[n];
            for(unsigned i=0;i<breakableCount_;++i){const auto& b=breakables_[i];
                if(!b.active||b.destroyRequested||i==key.slot||b.x+240<=px-16||b.x+240>=px+16||
                   b.y+176<=py-16||b.y+176>=py+16)continue;
                if(!publishBoxAlarm0({i,b.lifetimeId},5)||!refresh())return fail();
                if(state.autoTile)return fail(); // autoTile is never set
                break;
            }
        }
    }
    std::uint32_t debris;
    if(!markBreakableDestroyed(key)||!refresh()||!spawnCompactDebris(at(x),at(y),debris)||
       !refresh()||!spawnCompactDebris(at(x),at(y),debris))return fail();
    if(run_.stage.area!=4){
        // scrCurrencySpawn at the box: objBox_n is not a subparentEnemy child.
        for(int gem=1;gem<=2;++gem){
            if(!refresh())return fail();
            if(state.haveGem==gem&&spawnCompactCurrency(gem==1?3:10,x-240,y-176,false)<0)return fail();
        }
    }
    return run_.effectsSucceeded;
}

// ---------------------------------------------------------------------------
// W1.4 compact guns: bStatInitLevel1's seven guns, bulletRanged/bulletLaser
// shots, bulletCasing, fxLaserTrail, GunModule, moduleText and itemNotif.
// Room coordinates are offset by (240,176) as for the other compact owners.
// The shot, pickup and letter sounds go through the run's SoundRequests
// (W2.3); wall-hit, blood and impact effects are W1.6; upgrades 1 (Reverse Engineering) and 8 (Hot
// Casing) are W1.9.

namespace {
using GunReal=downwell::MotionBinary64;
}

int GameplayWorld::breakableAt(int x,int y)const{
    if(breakableIndexReady_){
        const int block=indexedBreakable(x,y);
        return block>=0&&breakables_[block].active&&!breakables_[block].destroyRequested?block:-1;
    }
    for(unsigned i=0;i<breakableCount_;++i){const auto& b=breakables_[i];
        if(b.active&&!b.destroyRequested&&x>=b.x-8&&x<b.x+8&&y>=b.y-8&&y<b.y+8)return int(i);}
    return -1;
}

// soundFootstep/soundLand's instance_place(x, y + 2, sParentSolid).material
// as the material index, probing the mask's bottom row two pixels down
// (centre first): shop furniture is metal and the keeper's invisible wall
// rock, boxes breakable, gem chunks rock,
// thin platforms thin, walls foliage. Audio only: it picks the sample.
int GameplayWorld::playerFloorMaterial()const{
    if(gardenRoom_){ // rmMenu: foliage walls, rock rim and room ends, the metal bench
        const auto m=downwell::GardenGround::under(240+player_.offsetX(),176+player_.offsetY());
        return m==downwell::GardenGround::metal?4:m==downwell::GardenGround::rock?3:2;
    }
    const int px=player_.offsetX(),y=player_.offsetY()+9;
    const int probes[]={px,px-4,px+3};
    for(const int x:probes){
        if(const int shop=run_.shops.wallMaterialAt(x+240,y+176,true);shop>=0)return shop;
        if(breakableAt(x,y)>=0)return 0;
        if(gemChunkBlocks(x+240,y+176))return 3;
        if(scenery_.trapEnd&&spikeTrapCellAt(x+240,y+176))return 4; // spikeTrap: metal
        if(solidResolver_&&solidResolver_(solidResolverContext_,x,y))return 2;
    }
    return 1; // Landed with no wall below: a thin platform.
}

GameplayWorld::BulletState* GameplayWorld::allocateBullet(){
    // Marked records remain resolvable until Draw cleanup; never compact
    // them away merely because gameplay/rendering has stopped using them.
    unsigned index=0;
    for(unsigned read=0;read<bulletSlotEnd_;++read)if(bullets_[read].identitySlot<bulletCapacity){
        if(index!=read)bullets_[index]=bullets_[read];++index;
    }
    bulletSlotEnd_=index;
    lastBirthDropped_=false;
    if(!nextBulletLifetimeId_){run_.effectsSucceeded=false;return nullptr;}
    // Every compacted record holds an identity, so a full array is a full
    // identity map. The original keeps every instance; dropping the newest
    // leaves the live ones and their handles untouched (W1.19).
    if(index>=bulletCapacity){lastBirthDropped_=true;return nullptr;}
    unsigned identity=0;while(identity<bulletCapacity&&bulletIdentitySlots_[identity])++identity;
    if(identity==bulletCapacity){run_.effectsSucceeded=false;return nullptr;}
    BulletState& bullet=bullets_[index];
    bullet={};bullet.identitySlot=identity;bulletIdentitySlots_[identity]=true;
    bullet.lifetimeId=nextBulletLifetimeId_++;
    bullet.active=true;
    bulletSlotEnd_=index+1;
    return &bullet;
}

GameplayWorld::BulletState* GameplayWorld::birthBullet(int x,int y,int sprite){
    BulletState* allocated=allocateBullet();
    if(!allocated)return nullptr;
    BulletState& bullet=*allocated;
    const unsigned identity=bullet.identitySlot;
    bullet.x=x;bullet.y=y;bullet.gemHigh=run_.gemHigh;bullet.sprite=sprite;
    bullet.trajectory.reset(x,y,false);
    const downwell::InstanceHandle handle{identity,bullet.lifetimeId};
    if(
#ifndef DOWNWELL_WORLD_ONE_ONLY
       !bullet.sourceMotion.reset(GunReal::fromInteger(x+240),GunReal::fromInteger(y+176),false)||
#endif
       !bulletLifecycle_.birth(handle,bullet)||!bulletLifecycle_.sprite(handle,bullet,sprite)){
        run_.effectsSucceeded=false;return nullptr;
    }
    return &bullet;
}

// instance_create(x, y, global.pBulObject); myBullet.bDir = angle.
bool GameplayWorld::createCompactBullet(int x,int y,int angle,bool laserSight){
    const auto& gun=currentGun();
    BulletState* bullet=birthBullet(x,y,gun.sprite);
    if(!bullet)return run_.effectsSucceeded; // dropped from a full pool
    bullet->damage=gun.damage;
    if(gun.object==260){
        // bulletLaser Create: x/y rounded, xxx = x + irandom_range(-2,2).
        bullet->kind=BulletState::laser;
        (void)enemyRandom_.irandomSmall(4);
        bullet->shot={};
        bullet->shot.x={x,0};bullet->shot.y={y,0};
        bullet->shot.direction=downwell::RangedShot::degreesToTurns(angle);
        bullet->shot.imageSpeed={0x3f800000u};bullet->shot.animation=true;
        if(angle!=270)return run_.effectsSucceeded=false; // aimLimit and accuracy are zero
        return true;
    }
    bullet->kind=BulletState::ranged;
    if(!bullet->shot.create(enemyRandom_,x,y,angle,gun,laserSight&&run_.upgrades.levels[12]!=0))
        return run_.effectsSucceeded=false;
    return true;
}

// scrPlayerEmitBullet(muzzlex, muzzley, angle): shootLeg flips per call; the
// muzzle effect sits at the player's y + 12. Laser Sight's bdirRand = 0 is
// written to scrPlayerShootN's myBullet: the last bullet of its first call.
bool GameplayWorld::emitPlayerBullets(int muzzleX,int muzzleY,int playerY,int angle,bool lastGetsLaserSight){
    const auto& gun=currentGun();
    const int emitX=muzzleX+emitter_.nextOffset();
    if(!compactEffects_.spawnNoLoop(downwell::Fixed16::fromInteger(emitX+240),downwell::Fixed16::fromInteger(playerY+12+176),
            gun.muzzle,half,downwell::Fixed16::fromInteger(angle)))
        return run_.effectsSucceeded=false;
    if(!createCompactBullet(emitX,muzzleY,angle,false))return false;
    for(int i=1;i<=gun.sp1&&gun.spType;++i){
        const int spread=downwell::muls16(gun.sp2,i); // gunTable: sp1 <= 2, sp2 <= 14
        if(gun.spType==1){
            if(!createCompactBullet(emitX,muzzleY,angle+spread,false)||
               !createCompactBullet(emitX,muzzleY,angle-spread,false))return false;
        }else if(!createCompactBullet(emitX+spread,muzzleY-2,angle,false)||
                 !createCompactBullet(emitX-spread,muzzleY-2,angle,false))return false;
    }
    if(lastGetsLaserSight&&run_.upgrades.levels[12]!=0&&!lastBirthDropped_){
        BulletState& last=bullets_[bulletSlotEnd_-1];
        last.shot.zeroSpread=true;
        // bulletRanged Create already lengthened decTimer for every bullet.
    }
    return true;
}

// scrPDamage after the damage number: soundPlay(5, 90, 0, 0). Its
// bgmDuck(500, 0.7) is music (WM).
bool GameplayWorld::playPlayerHurt(){
    run_.soundPlay(5,90,false,false);
    return run_.effectsSucceeded;
}

// scrTypicalDamage's pugTime block (Timeout): a parentTimeField at the
// player's position, unless global.pTimeStop is already on.
bool GameplayWorld::compactTimeoutField(){
    if(!run_.upgrades.levels[17]||timeStop_.player.stopped)return run_.effectsSucceeded;
    return run_.createTimeField(240+int(downwell::roundGameMakerQ8(player_.offsetXFixed())),
        176+int(downwell::roundGameMakerQ8(player_.offsetYFixed())),enemyRandom_);
}

// soundPlayOL from a caller at room y against the published view (top,
// height 284): enemymove and waterEnemy calls outside it are silent.
void GameplayWorld::soundPlayOLAt(int sound,int priority,bool loop,bool cut,const char* channel,int roomY){
    run_.soundPlayOL(sound,priority,loop,cut,channel,downwell::Fixed16::fromInteger(roomY),
        boneViewTopQ16(),downwell::Fixed16::fromInteger(284));
}
void GameplayWorld::playEnemySound(int sound,int roomY){soundPlayOLAt(sound,50,false,true,"enemymove",roomY);}

// scrShotSound: the gun's bStatSound on the gunshot channel; at half charge
// or less (stammo before this shot) the low-ammo blip, and the gun asset's
// pitch rises by 0.8 (area 1). The gunshot channel's bgmDuck is music (WM).
void GameplayWorld::playShotSound(int ammoBefore){
    const int sound=currentGun().sound;
    run_.soundPlayOL(sound,80,false,true,"gunshot");
    auto pitch=downwell::audio_level::one; // audio_sound_get_pitch(sndsnd), dry
    if(ammoBefore*2<=player_.ammoCapacity()){
        pitch=downwell::AudioLevel::raw(117965); // 1 + 0.8
        run_.soundPlayOL(90,85,false,true,"UI");
    }
    run_.setSoundPitch(sound,pitch);
}

// scrPlayerShootN's charged branch after PlayerMotion's recoil and charge:
// shake, bullets, bulletCasing, then the burst.
bool GameplayWorld::firePlayerGun(int playerX,int playerY,int muzzleX,int muzzleY){
    const auto& gun=currentGun();
    shotAngle_=270+aimAngle_;
    if(followCamera_&&!requestCameraShake(gun.shake,gun.shakeDuration))return false;
    if(!emitPlayerBullets(muzzleX,muzzleY,playerY,shotAngle_,true))return false;
    auto* casing=downwell::CompactGuns::append(guns_.casings,guns_.casingEnd);
    if(!casing)return run_.effectsSucceeded=false;
    casing->create(enemyRandom_,playerX+240,playerY+176,player_.facing());casing->birth=tick_;
    if(run_.upgrades.levels[8])casing->makeHot(run_.upgrades.levels[8]);
    // W1.31: the shot that spends the last charge (stammo <= 0) emits
    // emitSmoke(plx, ply+4, 315, 4) and (225, 4) after the casing and
    // before the burst's further bullets. plx/ply are from before this Step.
    if(player_.ammo()==0&&compactDamageEffectsAdmitted){
        using Q=downwell::Fixed16;
        const Q x=Q::fromInteger(playerX+240),y=Q::fromInteger(playerY+176+4);
        static const int directions[]={315,225};
        for(int direction:directions)
            if(!run_.smokeEffects.emitDirected(x,y,Q::fromInteger(direction),Q::fromInteger(4),enemyRandom_))
                return run_.effectsSucceeded=false;
    }
    if(gun.burst){
        if(gun.burstRate>0){
            if(int(burstCount_)<gun.burstAmount){burstAlarm_=gun.burstRate;++burstCount_;}
            else burstCount_=0;
        }else for(int i=0;i<gun.burstAmount;++i)
            if(!emitPlayerBullets(muzzleX,muzzleY,playerY,shotAngle_,false))return false;
    }
    return run_.effectsSucceeded;
}

// W1.31: scrRecharge and scrRechargeGem create sprFxAmmoCharge 111 with
// scrEffectSpawn(global.plx, global.ply, 111, 1, 0, -50500) (scrRecharge
// scales it to 0.75) and call scrSShake(1, 2) after soundPlay(27). plx/ply
// are scrPlMovement's xx/yy from the start of this Step's movement.
bool GameplayWorld::applyRechargeEffects(){
    const unsigned full=run_.rechargeEffects,gem=run_.gemRechargeEffects;
    run_.rechargeEffects=run_.gemRechargeEffects=0;
    for(unsigned i=0;i<full+gem;++i){
        if(compactDamageEffectsAdmitted&&!compactEffects_.noLoopFull()){
            const auto x=downwell::Fixed16{std::int32_t((240L*256+player_.frameStartXFixed())<<8)};
            const auto y=downwell::Fixed16{std::int32_t((176L*256+player_.frameStartYFixed())<<8)};
            if(!compactEffects_.spawnNoLoop(x,y,111,unitSpeed,{},i<full))return run_.effectsSucceeded=false;
        }
        if(followCamera_&&!requestCameraShake(1,2))return false;
    }
    return run_.effectsSucceeded;
}

// objPlayer_n Alarm 3: scrBurstFire at the published position.
bool GameplayWorld::burstFire(){
    const auto& gun=currentGun();
    const int x=int(downwell::roundGameMakerQ8(player_.offsetXFixed()));
    const int y=int(downwell::roundGameMakerQ8(player_.offsetYFixed()));
    if(!emitPlayerBullets(x,y+4,y,shotAngle_,false))return false;
    firedThisStep_=true; // scrBurstFire: pFired = 1
    if(followCamera_&&!requestCameraShake(gun.shake,gun.shakeDuration))return false;
    playShotSound(player_.ammo()); // scrShotSound: stammo is already spent
    player_.setVerticalSpeedFifths(gun.recoilFifths);
    auto* casing=downwell::CompactGuns::append(guns_.casings,guns_.casingEnd);
    if(!casing)return run_.effectsSucceeded=false;
    casing->create(enemyRandom_,x+240,y+176,player_.facing());casing->birth=tick_;
    if(run_.upgrades.levels[8])casing->makeHot(run_.upgrades.levels[8]);
    if(int(burstCount_)<gun.burstAmount){burstAlarm_=gun.burstRate;++burstCount_;}
    else burstCount_=0;
    return run_.effectsSucceeded;
}

// Every bullet's End Step runs scrOutofview and scrBulletOov. A bullet stepped
// this update already took the same test after its move; one born during this
// Step (a shot from the player's Step) takes it here, or it would survive to
// draw its Step's random_range next update.
bool GameplayWorld::retireNewBulletsOutsideView(long viewTopQ12,std::uint32_t lastSteppedLifetime){
    for(unsigned i=0;i<bulletSlotEnd_;++i){auto& bullet=bullets_[i];
        if(!bullet.active||bullet.destroyRequested||bullet.lifetimeId<=lastSteppedLifetime)continue;
        const auto& y=bullet.kind==BulletState::legacy?bullet.trajectory.y:bullet.shot.y;
        if(!downwell::fractionalBulletOutsideView(y,176,viewTopQ12,284))continue;
        const bool retired=bulletLifecycle_.hasOwner()?markBulletDestroyed({bullet.identitySlot,bullet.lifetimeId}):
            retireBulletOwnership(bullet);
        if(!retired)return false;
    }
    return true;
}

bool GameplayWorld::advanceBulletAnimation(BulletState& bullet){
    const downwell::InstanceHandle key{bullet.identitySlot,bullet.lifetimeId};
    if(bullet.kind==BulletState::legacy)
        return bullet.animation.advance()&&bulletLifecycle_.imageIndex(key,bullet,bullet.animation.index);
    bool ended=false;
    if(!bullet.shot.advanceAnimation(bullet.kind==BulletState::laser?13:6,ended)||
       !bulletLifecycle_.imageIndex(key,bullet,bullet.shot.imageIndex))return false;
    // bulletRanged Other 7 (Animation End): action_kill_object.
    if(ended&&bullet.kind==BulletState::ranged&&!bullet.destroyRequested){
        if(bulletLifecycle_.hasOwner())return markBulletDestroyed(key);
        return retireBulletOwnership(bullet);
    }
    return true;
}

bool GameplayWorld::bulletEnemyContact(BulletState& bullet,const downwell::ProjectileSegment& path,bool& consumed){
    DW_PROFILE_SCOPE(profileBulletEnemyQuery);
    consumed=false;
    for(unsigned enemyIndex=0;enemyIndex<enemyCount_;++enemyIndex){
        EnemyState& enemy=enemies_[enemyIndex];
        const downwell::ContactActor contact{
            enemy.x*256L,enemy.y*256L,
            enemy.objectId==117?enemy.motionState:enemy.facing,
            enemy.imageScaleY(),
            downwell::enemyContactMask(enemy.objectId,enemy.spriteId,enemy.maskId)};
        if(!enemy.active||enemy.health<=0||!path.intersects(contact))continue;
        downwell::Fixed16 bx,by;
        if(!publishedQ16(path.x,240,bx)||!publishedQ16(path.y,176,by))return run_.effectsSucceeded=false;
        return typicalBulletDamage(enemy,bullet.damage,bulletDirection(bullet),bx,by,consumed);
    }
    return true;
}

// scrTypicalBulletDamage from a shot (or a Hot Casing) at (x, y) room pixels.
bool GameplayWorld::typicalBulletDamage(EnemyState& enemy,int damage,std::uint32_t direction,
    downwell::Fixed16 x,downwell::Fixed16 y,bool& consumed){
    consumed=true;
    // soundPlay(29, 90, 0, 1) after the damage (a compact death runs inside
    // the damage below, so it plays first).
    const bool immune=enemy.bulletImmune();
    if(enemy.objectId==129)return hitAquiferTurtleShell(enemy,x,y);
    if(aquiferEnemy(enemy.objectId)){
        if(!hitSteeringEnemy(enemy,direction,damage))return false;
        run_.soundPlay(29,90,false,true);
        return compactBulletImpact(enemy,x,y,direction,damage,false);
    }
    if(!immune)run_.soundPlay(29,90,false,true);
    if(steeringObject(enemy.objectId)){
        if(!hitSteeringEnemy(enemy,direction,damage))return run_.effectsSucceeded=false;
        return !downwell::catacombFlier(enemy.objectId)||compactBulletImpact(enemy,x,y,direction,damage,false);
    }
    // scrBulletImpact precedes the (here immediate) death's scrDeadBody.
    if(!immune)enemy.takenImpactDamage=damage;
    const auto impact=downwell::applyBulletDamage(
        enemy,run_.kills,enemyRandom_,
        [this,&enemy]{run_.combo.state.enemyDefeated();return compactEnemyDeath(enemy,false);},
        damage,direction,
        [this](const EnemyState& record){return publishEnemyActivation(record,false);});
    if(impact.kind==downwell::BulletImpactKind::failed)return run_.effectsSucceeded=false;
    if(impact.kind==downwell::BulletImpactKind::immune){
        if(!compactImmuneSpark(x,y))return false;
        run_.soundPlay(impact.sound,50,false,true); // choose(30, 31)
    }
    if((impact.kind==downwell::BulletImpactKind::damaged||impact.kind==downwell::BulletImpactKind::defeated)&&
       !compactBulletImpact(enemy,x,y,direction,damage,false))return false;
    consumed=impact.kind!=downwell::BulletImpactKind::ignored;
    return run_.effectsSucceeded;
}

bool GameplayWorld::bulletSolidContact(BulletState& bullet,const downwell::ProjectileSegment& path,bool& consumed){
    DW_PROFILE_SCOPE(profileBulletSolidQuery);
    consumed=false;
    unsigned firstBlock=0,endBlock=breakableCount_;
    if(breakableIndexReady_){
        // Every 16-pixel tile the segment's bounding box spans, including
        // corner-adjacent tiles containing neither endpoint. Faster guns
        // (shotgun 18) cross more than the usual gun's two.
        int candidate=-1;
        const int left=path.x.pixel<path.endX.pixel?path.x.pixel:path.endX.pixel;
        const int right=path.x.pixel>path.endX.pixel?path.x.pixel:path.endX.pixel;
        const int top=path.y.pixel<path.endY.pixel?path.y.pixel:path.endY.pixel;
        const int bottom=path.y.pixel>path.endY.pixel?path.y.pixel:path.endY.pixel;
        for(int column=(left+8)>>4;column<=((right+8)>>4);++column)
          for(int row=(top+8)>>4;row<=((bottom+8)>>4);++row){
            const int next=indexedBreakable(column*16,row*16);
            if(next<0)continue;
            const auto& block=breakables_[next];
            if(block.active&&!block.destroyRequested&&path.intersects(block.x-8,block.x+8,block.y-8,block.y+8)&&
               (candidate<0||next<candidate))candidate=next;
        }
        firstBlock=candidate<0?0:unsigned(candidate);
        endBlock=candidate<0?0:firstBlock+1;
    }
    for(unsigned blockIndex=firstBlock;blockIndex<endBlock;++blockIndex){
        Breakable& block=breakables_[blockIndex];
        // Indexed selection already proved this exact hit.
        if(block.active&&!block.destroyRequested&&(breakableIndexReady_||path.intersects(block.x-8,block.x+8,
                                                   block.y-8,block.y+8))){
            bool applied=false;
            if(!block.state.bulletHit(bullet.damage,applied))return run_.effectsSucceeded=false;
            observeBoxHealth(block);
            consumed=applied;return true;
        }
    }
    if(scenery_.gemChunkEnd){
        bool hit=false;
        if(!hitGemChunk(path,bullet.damage,hit,consumed))return false;
        if(hit)return true;
    }
    // An ordinary, non-wave bullet also stops at unbreakable walls.
    if(segmentSolid(path)){consumed=true;return compactBulletWallHit(path,gardenRoom_?gardenWallMaterial(path):2);}
    // W2.6: shopTable and objInvisWall are subparentSolidWall too.
    if(const int material=shopWallOn(path,false);material>=0){consumed=true;return compactBulletWallHit(path,material);}
    if((!scenery_.empty()||guns_.moduleEnd||aquifer_.clamCount)&&!hitCompactShootable(path,bullet,consumed))return false;
    return true;
}

// bulletRanged Step: first-Step spread, deceleration, lengthdir, then
// scrBulCheckSolid (here after the retained enemy-first contact) and motion.
bool GameplayWorld::stepRangedBullet(BulletState& bullet,long generationCameraY){
    const bool first=!bullet.shot.allSet;
    bullet.shot.prepareStep(enemyRandom_);
    const downwell::InstanceHandle h{bullet.identitySlot,bullet.lifetimeId};
    if(first&&bulletLifecycle_.hasOwner()){
        downwell::RunnerImageValue angle;
        if(!downwell::ProjectilePublication::angle(bullet.shot.direction,angle)||!publishBulletAngle(h,angle))
            return run_.effectsSucceeded=false;
    }
    const downwell::ProjectileSegment path(bullet.shot.x,bullet.shot.y,bullet.shot.velocityX,bullet.shot.velocityY);
    bool consumed=false;
    if(!bulletEnemyContact(bullet,path,consumed))return false;
    if(!consumed&&!bulletSolidContact(bullet,path,consumed))return false;
    bullet.shot.advance();
    bullet.x=bullet.shot.x.pixel;bullet.y=bullet.shot.y.pixel;
    if(bulletLifecycle_.hasOwner()){
        DW_PROFILE_SCOPE(profileBulletPublication);
        downwell::RunnerImageValue x,y;
        if(!downwell::ProjectilePublication::coordinate(bullet.shot.x,240,x)||
           !downwell::ProjectilePublication::coordinate(bullet.shot.y,176,y)||
           !publishBulletCollisionPosition(h,x,y))return run_.effectsSucceeded=false;
    }
    const long cameraCentreQ12=176L*4096+generationCameraY*16;
    const bool outside=!registeredOrdinaryEndStep_&&
        downwell::fractionalBulletOutsideView(bullet.shot.y,176,cameraCentreQ12-142L*4096,284);
    if(!consumed&&!outside)return true;
    if(bulletLifecycle_.hasOwner())return markBulletDestroyed(h);
    return retireBulletOwnership(bullet);
}

// bulletLaser Step: the instant ray. Laser aim and spread are always zero,
// so the ray is vertical: d2wx stays 0 and xadd's halving is inert.
bool GameplayWorld::stepLaserBullet(BulletState& bullet,long generationCameraY){
    auto& shot=bullet.shot;
    if(!shot.allSet){(void)enemyRandom_.nextU32();shot.allSet=true;} // random_range(-0,0)
    const int x=shot.x.pixel,y=shot.y.pixel;
    const long top=(34L*256+generationCameraY)/256-176;
    const long bottom=top+284;
    const auto enemyAt=[&](const downwell::ContactBounds& box){
        for(unsigned i=0;i<enemyCount_;++i){const auto& e=enemies_[i];
            if(!e.active||e.health<=0)continue;
            const auto b=downwell::contactWorldBounds({e.x*256L,e.y*256L,e.objectId==117?e.motionState:e.facing,
                e.imageScaleY(),downwell::enemyContactMask(e.objectId,e.spriteId,e.maskId)});
            if(downwell::contactBoundsOverlap(box,b))return true;
        }
        return false;
    };
    const auto solidPoint=[&](int px,int py){
        if(solidResolver_&&solidResolver_(solidResolverContext_,px,py))return true;
        return breakableAt(px,py)>=0||gemChunkBlocks(px+240,py+176)||
            run_.shops.wallMaterialAt(px+240,py+176,true)>=0; // W2.6: every shop child is parentWall
    };
    const auto shootableAt=[&](const downwell::ContactBounds& box){
        if(aquifer_.clamCount){
            const downwell::ContactBounds room{box.left+240,box.right+240,box.top+176,box.bottom+176};
            if(const auto* clam=clamAt(room);clam&&clam->health>0)return true;
        }
        for(unsigned i=0;i<guns_.moduleEnd;++i){const auto& m=guns_.modules[i];
            if(m.live&&m.objHp>0&&downwell::contactBoundsOverlap(box,downwell::contactPixelBounds(m.x-240,m.y-176,1,1,m.sprite())))return true;}
        for(unsigned i=0;i<scenery_.scatteredEnd;++i){const auto& r=scenery_.scattered[i];
            if(r.live&&r.objHp>0&&downwell::contactBoundsOverlap(box,downwell::contactPixelBounds(r.x-240,r.y-176,r.scaleX,1,550)))return true;}
        return false;
    };
    const auto mask=[&](int py){return downwell::contactPixelBounds(x,py,1,1,585);};
    // Nothing moves during the search, so the column's answers are reused
    // (LaserColumnScan): each pixel is tested once, not once per step.
    const auto columnPoint=[&](int py){return solidPoint(x,py);};
    downwell::LaserColumnScan column(y);
    int distance=0,add=8;
    for(unsigned guard=0;guard<512;++guard){
        const int ahead=distance+add;
        if(enemyAt({x-8,x+9,y,y+ahead+1})||column.hits(y+ahead,columnPoint)||shootableAt({x,x+1,y,y+ahead+1})){
            add/=2;if(add<1)add=1;
        }
        distance+=add;
        if(enemyAt(mask(y+distance))||column.point(y+distance,columnPoint)||shootableAt(mask(y+distance)))break;
        if(y+distance>bottom||y+distance<top)break;
    }
    // Trails every 8 pixels from the start; the first Step's index falls
    // from round(d/20)+2 (8 beyond 120) by 0.25, later Steps keep 4.
    int quarterIndex=4*4;
    if(!bullet.wallMet){
        if(distance<120){
            int whole=std::uint16_t(distance)/20;const int remainder=std::uint16_t(distance)%20; // 0 <= distance < 120
            if(remainder>10||(remainder==10&&(whole&1)))++whole; // round(): ties to even
            quarterIndex=(whole+2)*4;
        }else quarterIndex=8*4;
    }
    for(int trail=0;;trail+=8){
        auto* record=downwell::CompactGuns::append(guns_.trails,guns_.trailEnd);
        if(record){
            record->x=x+240;record->y=y+trail+176;record->sprite=bullet.sprite;record->birth=tick_;
            // image_index quarterIndex / 4, exact in binary32 (at most 8).
            if(quarterIndex<0||quarterIndex>32)return run_.effectsSucceeded=false;
            if(!quarterIndex)record->index={};
            else if(!record->index.assignFixed(std::uint64_t(quarterIndex)<<32,34,false,0))
                return run_.effectsSucceeded=false;
        } // A full trail store drops only presentation (no RNG or state).
        if(!bullet.wallMet&&quarterIndex>0)--quarterIndex;
        if(trail+8>distance)break;
    }
    bullet.wallMet=true;
    shot.y.pixel+=distance;
    bullet.x=x;bullet.y=shot.y.pixel;
    const downwell::InstanceHandle h{bullet.identitySlot,bullet.lifetimeId};
    bool destroy=false;
    const int py=shot.y.pixel;
    // position_meeting(x, y, parentWall): a box or gem chunk takes bdmg each
    // Step and the piercing laser stays; an ordinary wall ends it.
    if(solidPoint(x,py)&&!enemyAt({x,x+1,py,py+1})){
        const int block=breakableAt(x,py);
        if(block>=0){
            auto& box=breakables_[block];
            if(box.state.wallHp){
                bool applied=false;
                if(!box.state.bulletHit(bullet.damage,applied))return run_.effectsSucceeded=false;
                observeBoxHealth(box);
            }
        }else if(gemChunkBlocks(x+240,py+176)){
            bool hit=false,consumed=false;
            const downwell::ProjectileSegment point(shot.x,shot.y,0,0);
            if(!hitGemChunk(point,bullet.damage,hit,consumed))return false;
        }else{
            // scrEffectSpawn(x, y, hitWallFx 96, 0.5, 0, -10000),
            // scrSmokefx(x, y, 1, 0), then soundPlay(15, 30, 0, 1).
            destroy=true;
            if(!compactWallEffect(downwell::Fixed16::fromInteger(x+240),downwell::Fixed16::fromInteger(py+176),96,-10000))
                return false;
            if(!emitBoxSmoke(downwell::Fixed16::fromInteger(x+240),downwell::Fixed16::fromInteger(py+176)))
                return run_.effectsSucceeded=false;
            run_.soundPlay(15,30,false,true);
        }
    }else{
        const auto box=mask(py);
        if(aquifer_.clamCount){
            const auto room=downwell::contactPixelBounds(x+240,py+176,1,1,585);
            if(auto* clam=clamAt(room);clam&&clam->health>0){
                clam->health-=bullet.damage;
                // bulletLaser keeps bConsistent for both gun levels.
                if(!run_.emitFlash<1,0,0>(downwell::Fixed16::fromInteger(x+240),
                    downwell::Fixed16::fromInteger(py+176),enemyRandom_))return false;
            }
        }
        for(unsigned i=0;i<guns_.moduleEnd;++i){auto& m=guns_.modules[i];
            if(m.live&&m.objHp>0&&downwell::contactBoundsOverlap(box,downwell::contactPixelBounds(m.x-240,m.y-176,1,1,m.sprite()))){
                m.objHp-=bullet.damage;break;}}
    }
    // Collision with subparentEnemy, once per enemy (hitIgnoreCheck).
    if(!destroy)for(unsigned i=0;i<enemyCount_&&!destroy;++i){
        EnemyState& enemy=enemies_[i];
        if(!enemy.active||enemy.health<=0)continue;
        const auto b=downwell::contactWorldBounds({enemy.x*256L,enemy.y*256L,enemy.objectId==117?enemy.motionState:enemy.facing,
            enemy.imageScaleY(),downwell::enemyContactMask(enemy.objectId,enemy.spriteId,enemy.maskId)});
        if(!downwell::contactBoundsOverlap(mask(py),b))continue;
        downwell::Fixed16 lx,ly;
        if(!publishedQ16(shot.x,240,lx)||!publishedQ16(shot.y,176,ly))return run_.effectsSucceeded=false;
        if(enemy.objectId==129){
            if(!hitAquiferTurtleShell(enemy,lx,ly))return false;
            destroy=true;break;
        }
        if(enemy.bulletImmune()){ // bulletImmune: the 112 spark, then choose(30,31).
            destroy=true;if(!compactImmuneSpark(lx,ly))return false;
            run_.soundPlay(30+int(enemyRandom_.chooseIndexSmall(2)),50,false,true);break;
        }
        bool ignored=false;
        for(unsigned k=0;k<bullet.laserHitCount;++k)if(bullet.laserHits[k]==enemy.lifetimeId)ignored=true;
        if(ignored)continue;
        if(bullet.laserHitCount<4)bullet.laserHits[bullet.laserHitCount++]=enemy.lifetimeId;
        if(enemy.health>bullet.damage)destroy=true;
        if(steeringObject(enemy.objectId)){
            const bool effect=downwell::catacombFlier(enemy.objectId)||aquiferEnemy(enemy.objectId);
            if(!effect)run_.soundPlay(16,50,false,true); // sndEnemyhurt
            if(!hitSteeringEnemy(enemy,shot.direction,bullet.damage))return false;
            if(effect&&!compactBulletImpact(enemy,lx,ly,shot.direction,bullet.damage,true))return false;
            continue;
        }
        // scrBloodfx, scrDamageEnemy, scrFlashballfx(x,y,1,0,2), soundPlay(16),
        // scrBulletImpact: the hit precedes the (here immediate) death.
        if(!compactBulletImpact(enemy,lx,ly,shot.direction,bullet.damage,true))return false;
        const auto impact=downwell::applyBulletDamage(enemy,run_.kills,enemyRandom_,
            [this,&enemy]{run_.combo.state.enemyDefeated();return compactEnemyDeath(enemy,false);},
            bullet.damage,shot.direction,[this](const EnemyState& record){return publishEnemyActivation(record,false);});
        if(impact.kind==downwell::BulletImpactKind::failed)return run_.effectsSucceeded=false;
    }
    if(bulletLifecycle_.hasOwner()){
        downwell::RunnerImageValue px,pyv;
        if(!downwell::ProjectilePublication::coordinate(shot.x,240,px)||
           !downwell::ProjectilePublication::coordinate(shot.y,176,pyv)||
           !publishBulletCollisionPosition(h,px,pyv))return run_.effectsSucceeded=false;
    }
    const long cameraCentreQ12=176L*4096+generationCameraY*16;
    if(!destroy&&!registeredOrdinaryEndStep_&&
       downwell::fractionalBulletOutsideView(shot.y,176,cameraCentreQ12-142L*4096,284))destroy=true;
    if(!destroy)return true;
    if(bulletLifecycle_.hasOwner())return markBulletDestroyed(h);
    return retireBulletOwnership(bullet);
}

bool GameplayWorld::createGunModule(const downwell::DeferredCreateInstance& command){
    if(!run_.effectsSucceeded)return false;
    auto* m=downwell::CompactGuns::append(guns_.modules,guns_.moduleEnd);
    if(!m)return run_.effectsSucceeded=false;
    m->x=command.x;m->y=command.y;m->yy=long(command.y)<<16;m->birth=tick_;
    m->type=command.gunModuleType();m->gun=command.gunModuleGun();
    // global.area == 5 forces hearts; world one never reaches it.
    if(!downwell::validGun(m->gun))return run_.effectsSucceeded=false;
    return true;
}

// Alarm phase, after the room's own alarms (none of these draw RNG except
// objPlayer_n Alarm 3, the first object at index 3).
bool GameplayWorld::advanceCompactGunAlarms(){
    for(unsigned index=0;index<4;++index){
        if(index==0)for(unsigned i=0;i<bulletSlotEnd_;++i){auto& b=bullets_[i];
            if(b.active&&!b.destroyRequested&&b.kind==BulletState::ranged)b.shot.alarm();}
        if(index==3&&burstAlarm_>0&&--burstAlarm_==0){burstAlarm_=-1;if(!burstFire())return false;}
        for(unsigned i=0;i<guns_.moduleEnd;++i)if(guns_.modules[i].live)guns_.modules[i].alarmEvent(index);
        if(index<2)for(unsigned i=0;i<guns_.casingEnd;++i)if(guns_.casings[i].live)(void)guns_.casings[i].alarmEvent(index);
        for(unsigned i=0;i<guns_.textEnd;++i)if(guns_.texts[i].live){
            auto& t=guns_.texts[i];const int shown=t.shown;
            (void)t.alarmEvent(index);
            if(t.shown!=shown)run_.soundPlay(334,80,false,true); // Alarm 0: the next letter
        }
        if(index<2)for(unsigned i=0;i<guns_.noticeEnd;++i)if(guns_.notices[i].live)(void)guns_.notices[i].alarmEvent(index);
    }
    return run_.effectsSucceeded;
}

bool GameplayWorld::advanceCompactGunAnimation(){
    for(unsigned i=0;i<guns_.casingEnd;++i)if(guns_.casings[i].live)guns_.casings[i].advanceAnimation();
    for(unsigned i=0;i<guns_.trailEnd;++i){auto& t=guns_.trails[i];
        if(t.live&&t.birth!=tick_+1&&!t.advanceAnimation())return run_.effectsSucceeded=false;}
    return true;
}

// GunModule Step: gravity above the view bottom, scrCheckCollisionWith(56)
// (xsp is always 0 here: only the vertical branch can act), roundPosition.
bool GameplayWorld::stepGunModules(){
    const long top=boneViewTopQ8_/256;
    for(unsigned i=0;i<guns_.moduleEnd;++i){
        auto& m=guns_.modules[i];
        if(!m.live||m.birth==tick_)continue;
        if(m.y<top+284)m.ysp+=13107; // global.grav 0.2
        const long rounded=(m.yy+(1L<<15))>>16;
        if(m.ysp){
            const int sign=m.ysp>0?1:-1;
            const long step=((m.ysp>0?m.ysp:-m.ysp)+65535)>>16;
            bool hit=false;
            if(!solidMeetingPixel(m.sprite(),m.x,int(rounded+(sign>0?step:-step)),true,hit))return false;
            if(hit){
                long move=0;const long limit=m.ysp>0?m.ysp:-m.ysp;
                for(;;){
                    bool next=false;
                    if(!solidMeetingPixel(m.sprite(),m.x,int(rounded+move+sign),true,next))return false;
                    if(next)break;
                    move+=sign;
                    if((move<0?-move:move)<<16>=limit){move=0;break;}
                }
                m.yy=(rounded+move)<<16;
                m.ysp=0;
            }
        }
        m.yy+=m.ysp;
        m.y=int((m.yy+(1L<<15))>>16);
        if(run_.upgrades.levels[1]&&m.objHp<=0&&!reverseEngineerModule(m))return false;
    }
    return true;
}

// GunModule Step's pugEngineer block (Reverse Engineering): a shot-down
// module puffs (scrSmokefx 1, scrFlashballfx 1) at its position, hops (ysp
// -2), is unobtainable for 30 Steps, and rerolls its type (choose(0, 1)) and
// gun (irandom(bulletMaxNum) until it differs). objHp 9999 keeps it whole.
bool GameplayWorld::reverseEngineerModule(downwell::CompactGunModuleRecord& m){
    const auto x=downwell::Fixed16::fromInteger(m.x),y=downwell::Fixed16::raw(std::int32_t(m.yy));
    if(!emitBoxSmoke(x,y)||!run_.emitFlash<1,0,0>(x,y,enemyRandom_))return false;
    m.obtainable=false;m.alarm0=30;m.ysp=-(2L<<16);
    m.type=int(enemyRandom_.chooseIndexSmall(2));
    int gun;
    do gun=int(enemyRandom_.irandomSmall(downwell::gunMaximumNumber));while(gun==m.gun);
    m.gun=gun;m.objHp=9999;
    return run_.effectsSucceeded;
}

// bulletCasing Step: flash, gravity, wall bounce, scrBulCheckSolid, motion.
bool GameplayWorld::stepCasings(){
    for(unsigned i=0;i<guns_.casingEnd;++i){
        auto& c=guns_.casings[i];
        if(!c.live||c.birth==tick_)continue;
        c.beginStep();
        bool wall=false;
        if(!solidMeetingPixel(c.sprite(),int((c.x+c.xsp+(1L<<15))>>16),int((c.y+(1L<<15))>>16),false,wall))return false;
        if(wall)c.xsp=-(c.xsp*7)/10;
        if(c.xsp>-3277&&c.xsp<3277)c.xsp=c.xsp>0?3277:c.xsp<0?-3277:0; // 0.05
        // scrBulCheckSolid with bdmg 0: any wall or shootable on the line
        // ends the casing; a wall shows the parentPBullet hitWallFx 101.
        const auto q20=[](long q16){
            downwell::RangedShot::Coordinate c{int(q16>>16),std::uint32_t(q16&65535)<<4};return c;};
        const downwell::ProjectileSegment path(q20(c.x-(240L<<16)),q20(c.y-(176L<<16)),
            std::int32_t(c.xsp*16),std::int32_t(c.ysp*16));
        bool hit=false;
        hit=segmentSolid(path);
        if(hit&&!compactBulletWallHit(path,gardenRoom_?gardenWallMaterial(path):2))return false;
        if(!hit){const int material=shopWallOn(path,false);
            if(material>=0){hit=true;if(!compactBulletWallHit(path,material))return false;}}
        if(!hit&&scenery_.gemChunkEnd){bool chunk=false,consumed=false;
            if(!hitGemChunk(path,0,chunk,consumed))return false;hit=chunk;}
        if(!hit){
            const int block=breakableAt(path.endX.pixel,path.endY.pixel);
            if(block>=0&&path.intersects(breakables_[block].x-8,breakables_[block].x+8,breakables_[block].y-8,breakables_[block].y+8))hit=true;
        }
        // place_meeting(x, y, parentShootableThing): live grass takes bdmg
        // 0 (objHp stays 1) and ends the casing.
        if(!hit&&scenery_.grassEnd){
            const auto mask=downwell::contactPixelBounds(int((c.x+(1L<<15))>>16),int((c.y+(1L<<15))>>16),1,1,c.sprite());
            for(unsigned g=0;g<scenery_.grassEnd&&!hit;++g){auto& r=scenery_.grass[g];
                if(r.live&&r.active&&r.objHp>0&&
                   downwell::contactBoundsOverlap(mask,downwell::contactPixelBounds(r.x,r.y,1,1,r.sprite)))hit=true;}
        }
        if(!hit&&aquifer_.clamCount){
            const auto mask=downwell::contactPixelBounds(downwell::Fixed16::roundQ16(c.x),
                downwell::Fixed16::roundQ16(c.y),1,1,c.sprite());
            if(auto* clam=clamAt(mask);clam&&clam->health>0){
                clam->health-=c.damage;
                clam->hit=true;
                if(!compactEffects_.spawnNoLoop(downwell::Fixed16::raw(c.x),downwell::Fixed16::raw(c.y),
                    605,fourTenths,downwell::Fixed16::fromInteger(270)))return run_.effectsSucceeded=false;
                hit=true;
            }
        }
        if(hit){c.live=false;continue;}
        if(timeStopBound(c.sprite(),int((c.x+(1L<<15))>>16),int((c.y+(1L<<15))>>16))){c.x+=c.xsp;c.y+=c.ysp;}
    }
    return true;
}

bool GameplayWorld::stepModuleTexts(){
    for(unsigned i=0;i<guns_.textEnd;++i){auto& t=guns_.texts[i];
        if(t.live&&t.birth!=tick_)t.step();}
    for(unsigned i=0;i<guns_.noticeEnd;++i){auto& n=guns_.notices[i];
        if(n.live&&n.birth!=tick_)n.step();}
    if(shopSpeechLive_)for(auto& r:shopSpeech_)if(r.rise.live&&r.rise.birth!=tick_)r.rise.step();
    return true;
}

// Shop Step's scrRisingTextShop(msgx, keeper.y - 18, text): msgx is
// keeper.x + 2 and the keeper stands at the counter's x + 18.
void GameplayWorld::createCompactShopSpeech(){
    for(unsigned i=0;i<downwell::ShopWorld::capacity;++i){
        const auto& shop=run_.shops.instances[i];
        if(!shop.allocated||shop.sourceId||shop.feedback.message==downwell::ShopFeedback::Message::none)continue;
        auto& r=shopSpeech_[i];
        if(!r.rise.live)++shopSpeechLive_;
        r={};r.rise.live=true;r.rise.x=shop.x+20;r.rise.y=long(shop.y-18)<<16;r.rise.birth=tick_;
        r.text=shopSpeechText_.text(shop.feedback.message,shop.farewellVariant);
        for(r.length=0;r.text&&r.text[r.length];)++r.length;
    }
}

bool GameplayWorld::collideGunModules(){
    if(dead())return true;
    const auto player=downwell::contactWorldBounds({240L*256+player_.offsetXFixed(),176L*256+player_.offsetYFixed(),1,1,31});
    for(unsigned i=0;i<guns_.moduleEnd;++i){
        auto& m=guns_.modules[i];
        if(!m.live||!m.obtainable||
           !downwell::contactBoundsOverlap(player,downwell::contactPixelBounds(m.x,m.y,1,1,m.sprite())))continue;
        if(!pickupGunModule(m))return false;
    }
    return true;
}

// GunModule Collision with objPlayer_n.
bool GameplayWorld::pickupGunModule(downwell::CompactGunModuleRecord& m){
    run_.soundPlay(28,50,false,true); // sfxPickupWeapon
    // scrEffectSpawn(plx, ply, sprFxAmmoCharge, 1, 0, -50500)
    const int px=240+int(downwell::roundGameMakerQ8(player_.offsetXFixed()));
    const int py=176+int(downwell::roundGameMakerQ8(player_.offsetYFixed()));
    if(!compactEffects_.spawnNoLoop(downwell::Fixed16::fromInteger(px),downwell::Fixed16::fromInteger(py),111,
            unitSpeed,{}))return run_.effectsSucceeded=false;
    run_.gunType=m.gun;
    int amount=2;
    if(m.type==0)player_.increaseAmmoCapacity(2);
    else{
        // hpGain 1 with the heart-piece overflow of the source.
        amount=1;
        (void)run_.combo.healthReserve.gain(health_,1);
    }
    auto* text=downwell::CompactGuns::append(guns_.texts,guns_.textEnd);
    if(!text)return run_.effectsSucceeded=false;
    text->x=m.x;text->y=m.y;text->gun=m.gun;text->type=m.type;text->amount=amount;text->birth=tick_;
    m.live=false;
    return true;
}

// End Step: scrOutofview for modules, scrOutofview + scrBulletOov for
// casings. Texts and notices have no End Step.
bool GameplayWorld::retireCompactGuns(long viewTopQ12){
    const long top=viewTopQ12/4096;
    for(unsigned i=0;i<guns_.moduleEnd;++i){auto& m=guns_.modules[i];
        if(m.live&&(m.y<top-160||m.y>top+3000))m.live=false;}
    for(unsigned i=0;i<guns_.casingEnd;++i){auto& c=guns_.casings[i];
        const long y=(c.y+(1L<<15))>>16;
        if(c.live&&(y<top-160||y>top+3000||y>top+284+32||y<top-100))c.live=false;}
    return true;
}

// Draw-time state of moduleText (frame advance on exit, itemNotif birth).
bool GameplayWorld::drawCompactGunTexts(){
    for(unsigned i=0;i<guns_.textEnd;++i){auto& t=guns_.texts[i];
        if(!t.live||!t.drawEvent())continue;
        auto* n=downwell::CompactGuns::append(guns_.notices,guns_.noticeEnd);
        if(!n)return run_.effectsSucceeded=false;
        n->x=t.x;n->y=long(t.y+4)<<16;n->type=t.type;n->amount=t.amount;n->birth=tick_+1;
        // allShown: sfxShopBuyBtry (ammo) or sfxShopBuyHeart (HP).
        if(t.type==0||t.type==1)run_.soundPlay(t.type==0?105:106,100,false,true);
    }
    return true;
}

bool GameplayWorld::hitGunModule(const downwell::ContactBounds& shot,int damage,bool& consumed){
    consumed=false;
    for(unsigned i=0;i<guns_.moduleEnd;++i){auto& m=guns_.modules[i];
        if(!m.live||!downwell::contactBoundsOverlap(shot,downwell::contactPixelBounds(m.x,m.y,1,1,m.sprite())))continue;
        if(m.objHp<=0)return true;
        m.objHp-=damage;consumed=true;return true;
    }
    return true;
}

// ---- Compact time-stop (W1.5) ------------------------------------------

GameplayWorld::FieldHit GameplayWorld::fieldAt(const downwell::ContactBounds& b)const{
    const auto relative=[&](int x,int y){return downwell::ContactBounds{b.left-x,b.right-x,b.top-y,b.bottom-y};};
    FieldHit hit;
    const auto goal=[&](const downwell::GoalTimeField& f){
        if(!downwell::GoalTimeField::meetsRelativeBounds(relative(f.x,f.y)))return false;
        hit={true,f.x,f.y};return true;
    };
    const auto ordinary=[&](unsigned i){
        const auto* f=run_.timeFields.at(i);
        if(!f||!downwell::OrdinaryTimeField::meetsRelativeBounds(relative(f->x,f->y)))return false;
        hit={true,f->x,f->y};return true;
    };
    // instance_place order: the room's placed startTimeField, then the
    // builder's fields with the exit's goalTimeField at its birth boundary.
    if(run_.startFieldPresent&&goal(run_.startField))return hit;
    const unsigned count=run_.timeFields.size();
    const unsigned boundary=run_.levelExitPresent&&run_.goalFieldBirthBoundary<count?run_.goalFieldBirthBoundary:count;
    unsigned first=count; // Lowest creation index whose mask meets the bounds.
    if(refreshFieldIndex()){
        const auto& index=fieldIndex_;
        unsigned lo=0,hi=count; // First centre with y > top-24.
        while(lo<hi){const unsigned mid=(lo+hi)/2;if(index.y[mid]>b.top-24)hi=mid;else lo=mid+1;}
        for(unsigned k=lo;k<count&&index.y[k]<b.bottom+24;++k){
            const unsigned i=index.order[k];
            if(i<first){const auto* f=run_.timeFields.at(i);
                if(f&&downwell::OrdinaryTimeField::meetsRelativeBounds(relative(f->x,f->y)))first=i;}
        }
    }else{
        for(unsigned i=0;i<count;++i){const auto* f=run_.timeFields.at(i);
            if(f&&downwell::OrdinaryTimeField::meetsRelativeBounds(relative(f->x,f->y))){first=i;break;}}
    }
    if(first<boundary){ordinary(first);return hit;}
    if(run_.levelExitPresent&&goal(run_.goalField))return hit;
    if(first<count)ordinary(first);
    return hit;
}

// Conservative: false only when no field mask can meet a rectangle whose
// rows lie within reach of y.
bool GameplayWorld::fieldNearY(int y,int reach)const{
    const auto near=[&](int fy,int radius){const int d=fy-y;return d<radius+reach&&-d<radius+reach;};
    if(run_.startFieldPresent&&near(run_.startField.y,128))return true;
    if(run_.levelExitPresent&&near(run_.goalField.y,128))return true;
    const unsigned count=run_.timeFields.size();
    if(!count)return false;
    if(!refreshFieldIndex())return true;
    unsigned lo=0,hi=count;
    while(lo<hi){const unsigned mid=(lo+hi)/2;if(fieldIndex_.y[mid]>y-reach-24)hi=mid;else lo=mid+1;}
    return lo<count&&fieldIndex_.y[lo]<y+reach+24;
}

bool GameplayWorld::refreshFieldIndex()const{
    auto& index=fieldIndex_;
    const unsigned count=run_.timeFields.size();
    const std::uint32_t birth=run_.timeFields.birthSequence().next;
    if(index.count==count&&index.birth==birth)return true;
    if(count>sizeof index.order){index.count=~0u;return false;}
    for(unsigned i=0;i<count;++i){ // Stable insertion sort; births are nearly y-ordered.
        const auto* f=run_.timeFields.at(i);
        if(!f){index.count=~0u;return false;}
        unsigned k=i;
        while(k&&index.y[k-1]>f->y){index.y[k]=index.y[k-1];index.order[k]=index.order[k-1];--k;}
        index.y[k]=f->y;index.order[k]=static_cast<unsigned char>(i);
    }
    index.count=count;index.birth=birth;return true;
}

bool GameplayWorld::timeStopBound(const downwell::ContactBounds& bounds,int x)const{
    // TimeStopBound: unstopped, inside any field, or strictly beside the shaft.
    if(!stopped()||fieldAt(bounds).hit)return true;
    return x<160||x>480-160;
}

bool GameplayWorld::timeStopBound(int sprite,int x,int y)const{
    if(!stopped())return true;
    const auto l=downwell::contactSpriteBounds(sprite);
    return timeStopBound({x+l.left,x+l.right,y+l.top,y+l.bottom},x);
}

// objPlayer_n Begin Step blocks 46..79 at private xx/yy, after the published
// x/y. The burst's instance_place uses those published builtins.
bool GameplayWorld::beginCompactTimeStop(int publishedX,int publishedY){
    using Stop=decltype(timeStop_);
    const long xxQ8=240L*256+player_.offsetXFixed(),yyQ8=176L*256+player_.offsetYFixed();
    const int facing=player_.facing();
    // The side void is rmMain's (and rmTutorialMain's); rmMenu has none.
    const bool outside=!gardenRoom_&&(xxQ8<160L*256||xxQ8>320L*256);
    // Mask 31 spans a dozen rows; the coarse test spares most updates' query.
    const bool inField=fieldNearY(int(yyQ8>>8),32)&&
        fieldAt(downwell::contactWorldBounds({xxQ8,yyQ8,facing,1,31})).hit;
    // Running, unchecked and still wanting neither: the block emits nothing.
    if(!inField&&!outside&&!timeStop_.player.checkStop&&!timeStop_.player.stopped){
        run_.timeStopped=false;return true;
    }
    typename Stop::PlayerPose pose{};
    const bool wanted=inField||outside;
    if(wanted!=timeStop_.player.checkStop||wanted!=timeStop_.player.stopped){
        // Only transitions emit shards: build the exact pose just for them.
        if(!pose.fromQ8(publishedX,publishedY,xxQ8,yyQ8,player_.speedXFixed(),player_.speedYFifths()))
            return run_.effectsSucceeded=false;
    }
    const bool ok=timeStop_.beginStepWithAudioChecked(!gardenRoom_,[&](bool& o){o=outside;return true;},pose,false,
        enemyRandom_,[&](bool& hit){hit=inField;return true;},
        [&](downwell::RunnerImageValue,downwell::RunnerImageValue,std::int32_t& id,
            std::int32_t& fx,std::int32_t& fy){
            const auto field=fieldAt(downwell::contactWorldBounds({publishedX*256L,publishedY*256L,facing,1,31}));
            id=field.hit?1:-4;fx=field.x;fy=field.y;return true;
        },[&](downwell::PlayerTimeStop::AudioQuery query,bool& value){
            auto audio=run_.audio();
            return downwell::TimeStopAudio::query(query,run_.backgroundMusicId,run_.fieldWind.voice,audio,value);
        },
        [&](downwell::PlayerTimeStop::Effect effect){
            using Effect=downwell::PlayerTimeStop::Effect;
            if(downwell::TimeStopAudio::handles(effect)){
                // Void enter/exit, the wind's stop and the song's pause and
                // resume; bgmDuck(200, 0.7) is music (WM).
                if(effect==Effect::duckMusic)return true;
                downwell::SoundPlayEnvironment env;auto audio=run_.audio();
                return timeStopAudio_.emit(effect,run_.soundCaller,env,run_.stage.area,
                    run_.backgroundMusicId,run_.fieldWind.voice,audio)&&run_.effectsSucceeded;
            }
            if(effect==Effect::shake)return requestTimeStopCameraShake();
            if(effect==Effect::oxygenFloor)return run_.floorTimeStopOxygen();
            if(effect==Effect::change)pauseMilliseconds_+=30; // fxTimeChange Create: sleep(30)
            return true;
        });
    if(!ok||!run_.effectsSucceeded)return run_.effectsSucceeded=false;
    run_.timeStopped=stopped();
    return true;
}

bool GameplayWorld::stepCompactDebris(decltype(compactDebris_)::Phase phase){
    // Sprite 598's margins, looked up once for the whole pass.
    const auto mask=downwell::contactSpriteBounds(598);
    if(!downwell::CurrencyCollisionBounds::maskQ16Admitted(mask))return run_.effectsSucceeded=false;
    const bool ok=compactDebris_.stepBoxed(phase,enemyRandom_,
        [this](auto,const downwell::DebrisParticle& d,bool& frozen){ // !TimeStopBound, mask 598
            if(!stopped()){frozen=false;return true;}
            frozen=!timeStopBound(598,d.pixelX(),d.pixelY());return true;
        },
        [this,&mask](std::int32_t x,std::int32_t y,bool& hit){
            downwell::ContactBounds bounds;
            if(!run_.effectsSucceeded||!downwell::CurrencyCollisionBounds::calculateMaskQ16(mask,x,y,bounds))
                return run_.effectsSucceeded=false;
            return solidContact(bounds,true,hit);
        },
        [this,&mask](std::int32_t left,std::int32_t top,std::int32_t right,std::int32_t bottom,bool& touched){
            // The mask's bounds grow with the position, as the shards' box
            // (stepTimeShards): every probe's mask lies in this union.
            downwell::ContactBounds first,last;
            if(!run_.effectsSucceeded||!downwell::CurrencyCollisionBounds::calculateMaskQ16(mask,left,top,first)||
               !downwell::CurrencyCollisionBounds::calculateMaskQ16(mask,right,bottom,last))
                return run_.effectsSucceeded=false;
            first.right=last.right;first.bottom=last.bottom;
            return solidContact(first,true,touched);
        });
    return (ok&&run_.effectsSucceeded)||(run_.effectsSucceeded=false);
}

bool GameplayWorld::stepTimeShards(decltype(timeStop_.shards)::Phase phase){
    // Sprite 91's margins, looked up once for the whole pass.
    const auto mask=downwell::contactSpriteBounds(91);
    if(!downwell::CurrencyCollisionBounds::maskQ16Admitted(mask))return run_.effectsSucceeded=false;
    const bool ok=timeStop_.shards.step(phase,stopped(),enemyRandom_,
        [this,&mask](auto,const downwell::TimeShardParticle&,std::int32_t x,std::int32_t y,bool& hit){
            downwell::ContactBounds bounds; // sprite 91's mask from the Q16 position
            if(!run_.effectsSucceeded||!downwell::CurrencyCollisionBounds::calculateMaskQ16(mask,x,y,bounds))
                return run_.effectsSucceeded=false;
            return solidContact(bounds,true,hit);
        },[this](auto,const downwell::TimeShardParticle& effect,bool& retire){
            return timeShardOutsideView(effect.y.v,retire);
        },[this,&mask](auto,const downwell::TimeShardParticle&,std::int32_t left,std::int32_t top,
                 std::int32_t right,std::int32_t bottom,bool& touched){
            // W1.41: the mask's bounds grow with the position (each edge
            // rounds as the position does), so the box from the first
            // corner's top-left to the last's bottom-right holds every
            // probe's mask, and every contact test is an overlap.
            downwell::ContactBounds first,last;
            if(!run_.effectsSucceeded||!downwell::CurrencyCollisionBounds::calculateMaskQ16(mask,left,top,first)||
               !downwell::CurrencyCollisionBounds::calculateMaskQ16(mask,right,bottom,last))
                return run_.effectsSucceeded=false;
            first.right=last.right;first.bottom=last.bottom;
            return solidContact(first,true,touched);
        });
    return (ok&&run_.effectsSucceeded)||(run_.effectsSucceeded=false);
}

// fxTimeShard's Collision with objPlayer_n, at both published positions.
bool GameplayWorld::collideTimeShards(){
    const int px=240+int(downwell::roundGameMakerQ8(player_.offsetXFixed()));
    const int py=176+int(downwell::roundGameMakerQ8(player_.offsetYFixed()));
    const auto player=downwell::contactWorldBounds({px*256L,py*256L,player_.facing(),1,31});
    const auto l=downwell::contactSpriteBounds(91);
    std::uint32_t touched[downwell::gameplayCompactShardCapacity];unsigned count=0;
    bool valid=true;
    timeStop_.shards.visitNewest([&](std::uint32_t handle,const downwell::TimeShardParticle& shard){
        std::int32_t sx,sy;
        if(!shard.x.roundPixel(sx)||!shard.y.roundPixel(sy)){valid=false;return;}
        if(!shard.noTouch&&downwell::contactBoundsOverlap(player,{sx+l.left,sx+l.right,sy+l.top,sy+l.bottom}))
            touched[count++]=handle;
    });
    if(!valid)return run_.effectsSucceeded=false;
    // The shard reads only the signs of the player's xsp and ysp.
    const long sx=player_.speedXFixed(),sy=player_.speedYFifths();
    const int xsp=sx<0?-1:sx>0?1:0,ysp=sy<0?-1:sy>0?1:0;
    for(unsigned i=0;i<count;++i)
        if(!timeStop_.shards.playerContact(touched[i],xsp,ysp,enemyRandom_))return run_.effectsSucceeded=false;
    return true;
}

// subparentEnemy's Collision with parentTimeField: ehp = 0 (no world-one
// enemy is timefieldImmune). Steering families die in their next Step;
// the other compact families retire at once, as their bullet deaths do.
bool GameplayWorld::collideEnemyTimeFields(){
    for(unsigned i=0;i<enemyCount_;++i){
        auto& enemy=enemies_[i];
        if(!enemy.active||enemy.destroyRequested||enemy.health<=0)continue;
        if(!fieldNearY(enemy.y+176,128))continue; // World-one masks reach far less.
        const auto bounds=downwell::contactWorldBounds({(enemy.x+240L)*256,(enemy.y+176L)*256,
            enemy.objectId==117?enemy.motionState:enemy.facing,enemy.imageScaleY(),
            downwell::enemyContactMask(enemy.objectId,enemy.spriteId,enemy.maskId)});
        if(!fieldAt(bounds).hit)continue;
        if(steeringObject(enemy.objectId)){
            auto* actor=steeringActor(enemy);
            if(!actor)return run_.effectsSucceeded=false;
            actor->health=0;enemy.health=0;continue;
        }
        enemy.health=0;
        run_.combo.state.enemyDefeated();
        if(!compactEnemyDeath(enemy,false))return false;
        if(!run_.effectsSucceeded||!publishEnemyActivation(enemy,false))return run_.effectsSucceeded=false;
        enemy.active=false;++run_.kills;
    }
    return true;
}

// The stopped branches of the compact families' Steps: image_speed = 0
// (EnemyState::frozen), the frog's and snail's alarm holds, the crawler's
// alarmStop(1), and the pending hits their skipped blocks would consume.
bool GameplayWorld::freezeEnemyStep(EnemyState& enemy){
    const auto hold=[](int& alarm){if(alarm>0)++alarm;};
    switch(enemy.objectId){
    case 113:
        hold(enemy.alarm0);hold(enemy.alarm1);
        if(enemy.frogHit.remaining)++enemy.frogHit.remaining;
        if(enemy.frogHit.ready)enemy.frogHit.pending=true;
        break;
    case 117:
        hold(enemy.snailHit.alarm2);
        if(enemy.snailHit.ready)enemy.snailHit.pending=true;
        break;
    case 116:
        if(enemy.batHit.ready){
            enemy.batHit.pending=true;enemy.batHit.pendingDirection=enemy.batHit.direction;
            enemy.batHit.pendingFraction=enemy.batHit.fraction;
        }
        break;
    case 119:
        if(!timeStopBound(downwell::contactWorldBounds({(enemy.x+240L)*256,(enemy.y+176L)*256,enemy.facing,1,278}),
            enemy.x+240)){hold(enemy.alarm0);hold(enemy.alarm1);}
        break;
    default:break;
    }
    return true;
}

// objBox_n Step's alarmStop(0) for every live box, not only exhausted ones.
bool GameplayWorld::holdStoppedBoxAlarms(){
    for(unsigned i=0;i<breakableCount_;++i){auto& box=breakables_[i];
        if(box.active&&!box.destroyRequested&&box.alarm0>0&&!timeStopBound(585,box.x+240,box.y+176))++box.alarm0;
    }
    return true;
}

bool GameplayWorld::resetCompactTimeStop(){
    pauseMilliseconds_=0;run_.timeStopped=false;
    return timeStop_.reset()||(run_.effectsSucceeded=false);
}

// ---- Compact enemy deaths and corpses (W1.6) ----------------------------

// scrBloodfx (arguments unused): emitMovingFx(x,y,84,0.5,0+random(20),2) and
// emitMovingFx(x,y,84,0.5,180-random(20),2). parentMovingFx Create draws none.
// Each angle is the nearest Q16 of the VM's sample.
bool GameplayWorld::compactBloodfx(downwell::Fixed16 x,downwell::Fixed16 y){
    for(unsigned side=0;side<2;++side){
        const std::int32_t offset=downwell::Fixed16::random(enemyRandom_.nextU32(),downwell::Fixed16::fromInteger(20)).v;
        const auto angle=downwell::Fixed16::raw(side?180*65536-offset:offset);
        if(!compactEffects_.spawnMoving(x,y,84,half,angle,downwell::Fixed16::fromInteger(2)))
            return run_.effectsSucceeded=false;
    }
    return true;
}

// The bullet-immune branch: scrEffectSpawn(x,y,112,0.3,0,10000).
bool GameplayWorld::compactImmuneSpark(downwell::Fixed16 x,downwell::Fixed16 y){
    return compactEffects_.spawnNoLoop(x,y,112,threeTenths,{})||(run_.effectsSucceeded=false);
}

// scrTypicalBulletDamage (usual and spread shots) or bulletLaser's Collision
// with subparentEnemy, after the damage itself: the impact for scrDeadBody,
// then the 605 splash (usual) or blood, a flash and sndEnemyhurt (laser).
bool GameplayWorld::compactBulletImpact(EnemyState& enemy,downwell::Fixed16 x,downwell::Fixed16 y,
    std::uint32_t direction,int damage,bool laser){
    enemy.takenImpactDamage=damage;
    compactMomentDelay(); // scrDamageEnemy
    if(!compactDamageEffectsAdmitted){if(laser)run_.soundPlay(16,50,false,true);return run_.effectsSucceeded;}
    if(laser)return compactBloodfx(x,y)&&run_.emitFlash<1,0,2>(x,y,enemyRandom_)&&
        (run_.soundPlay(16,50,false,true),run_.effectsSucceeded);
    downwell::RunnerImageValue angle;downwell::Fixed16 qa;
    if(!downwell::ProjectilePublication::angle(direction,angle)||
       !downwell::Fixed16::fromBinary32(angle.bits,qa)||!compactEffects_.spawnNoLoop(x,y,605,fourTenths,qa))
        return run_.effectsSucceeded=false;
    return true;
}

// The !alive block shared by snake 111, turtle 112, frog 113, bat 116, snail
// 117 and crawler 119: scrBloodfx, scrSmokefx(1), scrFlashballfx(1),
// scrCurrencySpawn, then scrDeadBody(dead sprite, takenImpact, 102). A stomp
// first runs scrEnemyStomped's scrBloodfx. The compact families die at the
// contact rather than in their next Step, so the chain runs there.
bool GameplayWorld::compactEnemyDeath(EnemyState& enemy,bool stomped){
    int sprite;
    switch(enemy.objectId){
        case 111:sprite=165;break;case 112:sprite=337;break;case 113:sprite=172;break;
        case 116:sprite=158;break;case 117:sprite=179;break;case 119:sprite=281;break;
        case 114:sprite=291;break;
        case 126:sprite=-1;break; // no corpse: two breakablesDebris instead
        case 120:sprite=206;break; // sprSkeletonDead, then two breakablesDebris
        default:return run_.effectsSucceeded=false;
    }
    // scrEnemyDeath: gunshotStop (toggleGuncut is on) before momentDelay.
    run_.stopSound(run_.overlapSounds[1]);
    compactMomentDelay();
    compactLevelBeginCue();
    const auto px=downwell::Fixed16::fromInteger(enemy.x+240),py=downwell::Fixed16::fromInteger(enemy.y+176);
    // The eyefish's smoke and flash take its private xx/yy; it has no sound.
    const bool eyefish=enemy.objectId==114;
    auto fx=eyefish?downwell::Fixed16::raw(enemy.eyefish.xx):px,fy=eyefish?downwell::Fixed16::raw(enemy.eyefish.yy):py;
    // The jumpy skull's likewise take its xx/yy (Q16 and fifths of Q8).
    if(enemy.objectId==126){
        const long fifths=enemy.preciseY*5+enemy.gravityPositionRemainder;
        const long whole=downwell::FrogVerticalMotion::floorDivide(fifths,1280);
        fx=downwell::Fixed16::raw(std::int32_t(enemy.frogHorizontal.position+240L*65536));
        fy=downwell::Fixed16::raw(std::int32_t((whole+176)*65536+(fifths-whole*1280)*256/5));
    }
    int deathSound;
    switch(enemy.objectId){
        case 111:deathSound=121;break;case 112:deathSound=123;break;case 113:deathSound=114;break;
        case 116:deathSound=111;break;case 117:deathSound=119;break;case 114:deathSound=-1;break;
        case 126:deathSound=135;break;
        case 120:deathSound=132;break;
        default:deathSound=124;break;
    }
    // The family's last act before instance_destroy.
    struct DeathSound {GameplayWorld& world;int sound,y;~DeathSound(){if(world.run_.effectsSucceeded&&sound>=0)world.playEnemySound(sound,y);}}
        lastAct{*this,deathSound,enemy.y+176};
    // scrEnemyStomped: scrBloodfx(3, 0), then pugExplodingKnees; the death
    // the compact world runs at the contact follows.
    if(stomped&&compactDamageEffectsAdmitted&&!compactBloodfx(px,py))return false;
    if(stomped&&run_.upgrades.levels[0]&&!compactExplodingKnees(enemy.x+240,enemy.y+176,
        240+int(downwell::roundGameMakerQ8(player_.frameStartXFixed())),
        176+int(downwell::roundGameMakerQ8(player_.frameStartYFixed())),true))return false;
    if(!compactDamageEffectsAdmitted){spawnReward(enemy,stomped);return run_.effectsSucceeded;}
    // enmSkeleton: scrSmokefx(xx, yy, 5, 1) and scrFlashballfx(xx, yy, 6, 2, 10).
    const bool skeleton=enemy.objectId==120;
    if(!compactBloodfx(px,py))return false;
    if(skeleton?!run_.emitSmokeBurst(px,py,enemyRandom_)||!run_.emitFlashBurst(px,py,enemyRandom_):
       !emitBoxSmoke(fx,fy)||!run_.emitFlash<1,0,0>(fx,fy,enemyRandom_))return false;
    spawnReward(enemy,stomped);
    if(!run_.effectsSucceeded)return false;
    if(sprite<0){
        // enmJumpySkull: sound 135, then repeat(2) breakablesDebris at (x, y-5).
        for(unsigned n=0;n<2;++n){
            std::uint32_t debris;
            if(!spawnCompactDebris(px,downwell::Fixed16::fromInteger(enemy.y+176-5),debris))return false;
        }
        return true;
    }
    if(!spawnEnemyCorpse(enemy.x+240,enemy.y+176,enemy.objectId==117?enemy.motionState:enemy.facing,
        sprite,enemy.takenImpactDamage,enemy.speedX*256))return false;
    // enmSkeleton: repeat(2) breakablesDebris at (x, y - 5) after its body.
    if(skeleton)for(unsigned n=0;n<2;++n){
        std::uint32_t debris;
        if(!spawnCompactDebris(px,downwell::Fixed16::fromInteger(enemy.y+176-5),debris))return false;
    }
    return true;
}

bool GameplayWorld::spawnEnemyCorpse(int x,int y,int facing,int sprite,int damage,long vxQ16){
    struct Queries {
        GameplayWorld& world;
        // place_meeting(parentWall) with maskDead 599 at the birth position.
        bool wall(int px,int py,bool& blocked){return world.compactCorpseMeeting(px,py,false,blocked);}
        // Compact walls are never replaced by depth-100 tiles (see the
        // spawner's tile query): where the original finds a tile, this world
        // still has the wall.
        bool tile(int,int,bool& hit){hit=false;return true;}
        bool publish(downwell::RunnerImageValue,downwell::RunnerImageValue){return true;}
    };
    struct Hooks {
        GameplayWorld& world;
        bool birth(std::uint32_t,const downwell::CorpseAnimation&){return true;}
        Queries queries(std::uint32_t,const downwell::CorpseAnimation&){return {world};}
        bool sprite(std::uint32_t,const downwell::CorpseAnimation&){return true;}
        bool facing(std::uint32_t,const downwell::CorpseAnimation&){return true;}
    } hooks{*this};
    // global.pugRip (Rest in Pieces): the corpse takes objHp 1 once active.
    // scrDeadBody(dead sprite, takenImpact / 5, 102) with the enemy's xsp
    // and image_xscale.
    return compactCorpses_.createDeathQ16(x,y,sprite,damage,vxQ16,facing,102,
        run_.upgrades.levels[3]!=0,enemyRandom_,hooks)||(run_.effectsSucceeded=false);
}

// maskDead 599 against walls (and, for sParentSolid, platforms). The mask
// is symmetric about the origin, so image_xscale does not move its edges.
bool GameplayWorld::compactCorpseMeeting(int x,int y,bool platforms,bool& hit){
    downwell::ContactBounds bounds;
    if(x< -32767||x>32767||y< -32767||y>32767||
       !downwell::CurrencyCollisionBounds::calculateMaskQ16(599,x*65536,y*65536,bounds))return run_.effectsSucceeded=false;
    return compactCorpseContact(bounds,platforms,hit);
}

// Worlds with only a point resolver (host fixtures) scan the mask's pixel
// box; without any resolver nothing is solid.
bool GameplayWorld::compactCorpseContact(const downwell::ContactBounds& bounds,bool platforms,bool& hit){
    if(wallContactResolver_&&(!platforms||platformContactResolver_))return solidContact(bounds,platforms,hit);
    hit=false;
    if(!solidResolver_)return true;
    for(int py=bounds.top;py<bounds.bottom&&!hit;++py)
        for(int px=bounds.left;px<bounds.right&&!hit;++px)
            hit=solidResolver_(solidResolverContext_,px-240,py-176);
    return true;
}

// objDeadBody Step: TimeStopBound motion against sParentSolid, or the held
// alarms; dflash in both. With Rest in Pieces (global.pugRip, upgrade 3) a
// shot-down active corpse becomes bulletExplosion1 272 and three
// explosionSmall 274 at (x, yy); the compact blast records keep whole
// pixels, so yy is rounded.
bool GameplayWorld::stepCompactCorpses(decltype(compactCorpses_.beginPhase()) phase){
    struct Events {
        GameplayWorld& world;
        bool meeting(std::int32_t x,std::int32_t y,bool& hit){
            downwell::ContactBounds bounds;
            if(!downwell::CurrencyCollisionBounds::calculateMaskQ16(599,x,y,bounds))return world.run_.effectsSucceeded=false;
            return world.compactCorpseContact(bounds,true,hit);
        }
        int area(){return world.run_.stage.area;}
        int restInPieces(){return world.run_.upgrades.levels[3];}
        bool create(int object,std::int32_t px,std::int32_t py){
            return (object==272||object==274)&&world.createCompactBlast(object,px,py);
        }
        void destroy(){}
    } events{*this};
    struct Hooks{} hooks;
    return compactCorpses_.dispatch(phase,[&](auto,downwell::CorpseParticle& corpse){
        bool frozen=false;
        if(compactTimeStop()&&stopped()){
            std::int32_t px,py;
            if(!corpse.x.roundPixel(px)||!corpse.y.roundPixel(py))return false;
            frozen=!timeStopBound(599,px,py);
        }
        return corpse.step(frozen,events);
    },hooks)||(run_.effectsSucceeded=false);
}

// Alarm 0 creates fxJobutsu 242 with explosionFx (102) and destroys the
// corpse; 1 starts the flashing, 2 clears hit, 3 activates. None draws RNG.
bool GameplayWorld::advanceCompactCorpseAlarm(unsigned alarm){
    struct Hooks{} hooks;
    return compactCorpses_.dispatch(compactCorpses_.beginPhase(),[&](auto,downwell::CorpseAnimation& corpse){
        return run_.advanceCorpseAlarm(corpse,alarm,[](int id){return id==102?12u:0u;},[]{});
    },hooks)||(run_.effectsSucceeded=false);
}

// End Step scrOutofview, then release every corpse destroyed this update.
bool GameplayWorld::endStepCompactCorpses(long viewTop){
    struct Events{void destroy(){}} events;
    struct Hooks{bool retire(std::uint32_t,const downwell::CorpseAnimation&){return true;}} hooks;
    const long top=viewTop/16;
    return (compactCorpses_.dispatch(compactCorpses_.beginPhase(),[&](auto,downwell::CorpseParticle& corpse){
        return corpse.endStep(true,top,events);
    },hooks)&&compactCorpses_.retireRequested(hooks))||(run_.effectsSucceeded=false);
}

// objControlerN 37 room_speed writers (momentDelay and scrPDamage's WITH
// body) and its Alarm 0, which restores 60. The registered build owns these
// through RunControllers; the compact world keeps the controller's alarm.
// room_speed is the time-stop global, which the Amiga pacing presents.
void GameplayWorld::compactMomentDelay(){
    if(runControllers_||timeStop_.roomSpeed!=60)return;
    timeStop_.roomSpeed=30;compactControllerAlarm0_=1;
}
void GameplayWorld::compactDamageSlowdown(){
    if(runControllers_)return;
    timeStop_.roomSpeed=40;compactControllerAlarm0_=40;
}
void GameplayWorld::advanceCompactControllerAlarm(){
    if(compactControllerAlarm0_>0&&--compactControllerAlarm0_==0)timeStop_.roomSpeed=60;
}

// scrBulCheckSolid's unbreakable-wall branch: step by a tenth of the velocity
// (at most 101 times) until collision_point meets the wall, then
// scrEffectSpawn(hitWallFx 101, 0.5, 0, 0). The bullet is destroyed either
// way, so the effect's position never feeds back into the simulation. The
// tenth truncates toward zero in Q20 (GameMaker divides the double).
int GameplayWorld::shopWallOn(const downwell::ProjectileSegment& path,bool cases)const{
    if(!run_.shops.allocatedCount)return -1;
    auto x=path.x,y=path.y;x.pixel+=240;y.pixel+=176;
    return run_.shops.wallMaterialOn(downwell::ProjectileSegment(x,y,path.dx,path.dy),cases);
}
bool GameplayWorld::compactBulletWallHit(const downwell::ProjectileSegment& path,int material){
    auto x=path.x,y=path.y;
    const std::int32_t vx=path.dx/10,vy=path.dy/10;
    if(!solidResolver_)return true;
    // collision_point(x, y, subparentSolidWall): terrain, or near a shop its
    // table and invisible wall.
    const auto solid=[&](int px,int py){return solidResolver_(solidResolverContext_,px,py)||
        (run_.shops.allocatedCount&&run_.shops.wallMaterialAt(px+240,py+176,false)>=0);};
    for(unsigned step=0;!solid(x.pixel,y.pixel);){
        y.advance(vy);x.advance(vx);
        if(++step>100)break;
    }
    // thatWall at the stop point: a spike trap is metal (C1.2).
    if(material==2&&scenery_.trapEnd&&spikeTrapCellAt(x.pixel+240,y.pixel+176))material=4;
    downwell::Fixed16 wx,wy;
    if(!shotQ16(x,240,wx)||!shotQ16(y,176,wy)||!compactWallEffect(wx,wy,101,0))return run_.effectsSucceeded=false;
    // soundBullet(thatWall): objWall_n is foliage, a single-sample table
    // whose irandom_range(1, 1) still consumes two words; the shop's rock
    // wall and metal table choose between two (initSfxBhit).
    const int first=material==3?34:material==4?32:29;
    run_.soundPlayOL(first+int(enemyRandom_.irandomSmall(material>=3?1:0)),60,false,true,"gunwall");
    return run_.effectsSucceeded;
}

// A full no-loop pool drops the cosmetic puff rather than latching failure.
bool GameplayWorld::compactWallEffect(downwell::Fixed16 x,downwell::Fixed16 y,int sprite,int depth){
    return compactCosmeticEffect(x,y,sprite,half,depth);
}
bool GameplayWorld::compactCosmeticEffect(downwell::Fixed16 x,downwell::Fixed16 y,int sprite,
    downwell::RunnerImageValue speed,int depth){
    if(compactEffects_.noLoopFull())return true;
    (void)depth;
    return compactEffects_.spawnNoLoop(x,y,sprite,speed,{})||(run_.effectsSucceeded=false);
}

// levelBeginCue (scrPlMovement's landing, scrEnemyDeath): outside pTimeStop,
// the first call of a level creates levelNumber 372 and sets firstLand. Area
// 5 only sets firstLand. BGM and sfxFalling are W2. A stored-owner cue
// (beginLevelCueWithTitle) sets firstLand first, so neither creates twice.
void GameplayWorld::compactLevelBeginCue(){
    if(run_.firstLand||stopped())return;
    run_.firstLand=true;
    if(run_.stage.area==5||!compactAreaTitles_)return;
    const downwell::AreaTitle* title=nullptr;
    for(unsigned i=0;i<compactAreaTitleCount_&&!title;++i){
        const auto& t=compactAreaTitles_[i];
        if(t.area!=run_.stage.area||!t.language)continue;
        const char *a=t.language,*b=compactLanguage_;
        while(*a&&*a==*b){++a;++b;}
        if(*a==*b)title=&t;
    }
    if(!compactTitle_.create(title?title->characters:nullptr,title?title->length:0,run_.stage.level,run_.hardMode))
        compactTitle_={};
    compactLevelBeginMusic();
}
// levelBeginCue after levelNumber's Create: stop sfxFalling, then start the
// area's song unless it plays (music is silent until WM; the request and
// its voice are kept so the log and the voice count match the original).
void GameplayWorld::compactLevelBeginMusic(){
    run_.stopSound(186);
    int music;
    if(!downwell::RunSession::areaMusic(run_.stage.area,music))return;
    run_.backgroundMusicId=music;
    if(run_.voices.playing(music))return;
    run_.setSoundGain(music,downwell::audio_level::one);
    run_.soundPlayOL(music,100,true,true,"music");
}

// comboDone's instance_create(xx, view y + 64 + 64, comboRewardText); Create
// destroys it at once while global.death. A full store drops the text.
bool GameplayWorld::createCompactComboReward(){
    // Create's milestone sounds precede its global.death destroy: sfxCombo1
    // with nonGemGainGem's sfxGemGet, sfxCombo2, sfxCombo3 with gainHp's.
    const unsigned mask=run_.combo.reward.soundMask;
    if(mask&1){run_.soundPlayOL(315,80,false,true,"UI");run_.soundPlay(167,80,false,true);}
    if(mask&2){
        run_.soundPlayOL(316,80,false,true,"UI");
        // W1.31: the ammo milestone's scrEffectSpawn(plx, ply, 111, 1, 0, -50500).
        if(compactDamageEffectsAdmitted&&!compactEffects_.noLoopFull()&&!compactEffects_.spawnNoLoop(
               downwell::Fixed16{std::int32_t((240L*256+player_.frameStartXFixed())<<8)},
               downwell::Fixed16{std::int32_t((176L*256+player_.frameStartYFixed())<<8)},111,unitSpeed,{}))
            return run_.effectsSucceeded=false;
    }
    if(mask&4){run_.soundPlayOL(317,80,false,true,"UI");run_.soundPlay(3,90,false,true);}
    if(dead())return true;
    for(auto& r:compactRewards_)if(!r.live){
        const long viewX=long(160+cameraPixelX_)<<16,viewY=long(34+cameraPixelY_)<<16;
        r.create((240L<<16)+(run_.combo.rewardXQ8<<8),viewX,viewY,viewY+(142L<<16),
            run_.combo.reward.combo,int(run_.combo.reward.showBonusMax));
        ++liveRewards_;
        return true;
    }
    return true;
}

// Alarms, then Step (relativey against the camera, the flash toggle).
void GameplayWorld::advanceCompactHudAlarms(){
    // objPlayer_n Alarm 7 (afterImageInterval 1): shift the history, then
    // record the previous Step's sprite, subimage, xscale and position, which
    // are what that update's Draw showed.
    if(playerInstance_.lifetimeId){
        afterImageHead_=afterImageHead_?afterImageHead_-1:afterImageCount-1;
        afterImages_[afterImageHead_]=presentedPose_;
    }
    compactTitle_.advanceAlarms();
    // objEnterDither 73 Alarm 0: instance_destroy, before its Step.
    if(compactEntryLive_){
        if(!compactEntry_.advanceAlarm())run_.effectsSucceeded=false;
        else if(compactEntry_.destroyRequested)compactEntryLive_=false;
    }
    if(!liveRewards_)return;
    const long camera=long(34+142+cameraPixelY_)<<16;
    for(auto& r:compactRewards_)if(r.live){
        r.advanceAlarms();
        if(r.live)r.step(camera);else --liveRewards_;
    }
}

// objPlayer_n Create: x = the new camMain's x (its Create x, the player's),
// y = view_yview[0] of the room's serialized view.
bool GameplayWorld::createCompactEntryDither(){
    const auto* view=roomEntryViews_.get(0);
    compactEntry_={};compactEntryLive_=false;
    if(!view||!compactEntry_.create([&](downwell::RunnerImageValue& x){
            return x.assignInteger(playerInstance_.x);
        },[&](downwell::RunnerImageValue& y){y=view->y;return true;}))return false;
    compactEntryLive_=true;return true;
}

// The previous update's Draw mutations (letter offsets, slide-ins, flash).
void GameplayWorld::advanceCompactHudDraw(){
    compactTitle_.advanceDraw();
    if(liveRewards_)for(auto& r:compactRewards_)if(r.live)r.advanceDraw();
}

// scrPlayerInit: nine records of sprite 31, subimage 0, xscale 1 at x/y,
// and flickerTime 0.
void GameplayWorld::resetCompactAfterImages(int x,int y){
    const long xFixed=long(x-240)<<8,yFixed=long(y-176)<<8;
    for(auto& a:afterImages_)a={31,0,1,xFixed,yFixed};
    presentedPose_={31,0,1,xFixed,yFixed};
    afterImageHead_=0;
    afterImagesDrawn_=0;
    flickerTime_=0;lowHealthRed_=false; // flickerTime = 0
}

// playerDraw while gemStreak >= gemStreakThreshold and !global.death:
// round(min(8, 8 * timer / 300)) + 1 images, newest last, each jittered by
// irandom_range(-1,1) and irandom_range(-2,1) from the world RNG in Draw.
void GameplayWorld::drawCompactAfterImages(){
    afterImagesDrawn_=0;
    if(playerInstance_.lifetimeId){
        const bool deadPose=death_.movementDead();
        presentedPose_={player_.spriteId(deadPose),player_.spriteFrame(deadPose,death_.animation),
            player_.facing(),player_.offsetXFixed(),player_.offsetYFixed()};
        if(gardenRoom_&&gardenNapping_){presentedPose_.sprite=12;presentedPose_.frame=gardenNapFrame_;}
    }
    lowHealthRed_=false;
    if(!playerInstance_.lifetimeId||run_.goalStopped)return;
    if(currencyAccount_.streak>=downwell::CompactGemStreakHud::threshold&&!dead()){
        const unsigned timer=currencyAccount_.timer;
        unsigned amount=timer>=300?8:unsigned(downwell::CompactGemStreakHud::roundRatio(8UL*timer,300));
        if(amount>8)amount=8;
        for(int i=int(amount);i>=0;--i){
            afterImageDx_[i]=int(enemyRandom_.irandomSmall(2))-1;
            afterImageDy_[i]=int(enemyRandom_.irandomSmall(3))-2;
        }
        afterImagesDrawn_=amount+1;
    }
    // Then, through !dFlash at global.playerHp == 1: flickerTime counts
    // Draws; from flickerAt 45 two shaderPlayerRed copies replace the
    // player, and at flickerAt + flickerDur (51) the count restarts. Each
    // draw_sprite_ext evaluates its arguments right to left: y's
    // irandom_range(-1,1), then x's irandom_range(-2,2).
    if(!playerVisible()||health_!=1)return;
    if(++flickerTime_<45)return;
    if(flickerTime_>=51)flickerTime_=0;
    for(unsigned i=0;i<2;++i){
        lowHealthDy_[i]=int(enemyRandom_.irandomSmall(2))-1;
        lowHealthDx_[i]=int(enemyRandom_.irandomSmall(4))-2;
    }
    lowHealthRed_=true;
}

#include "GameplayWorldUpgrades.inc"

// bulletCasing's subparentEnemy collision with Hot Casing: scrTypicalBulletDamage
// at bdmg 5 and the inherited bDir 0; the casing lives on.
bool GameplayWorld::collideHotCasings(){
    for(unsigned i=0;i<guns_.casingEnd;++i){const auto& c=guns_.casings[i];
        if(!c.live||!c.hot)continue;
        const int cx=int((c.x+(1L<<15))>>16),cy=int((c.y+(1L<<15))>>16);
        const auto casing=downwell::contactPixelBounds(cx,cy,1,1,467);
        for(unsigned e=0;e<enemyCount_;++e){auto& enemy=enemies_[e];
            if(!enemy.active||enemy.destroyRequested||enemy.health<=0)continue;
            const auto target=downwell::contactWorldBounds({(enemy.x+240L)*256,(enemy.y+176L)*256,
                enemy.objectId==117?enemy.motionState:enemy.facing,enemy.imageScaleY(),
                downwell::enemyContactMask(enemy.objectId,enemy.spriteId,enemy.maskId)});
            if(!downwell::contactBoundsOverlap(casing,target))continue;
            bool consumed=false;
            if(!typicalBulletDamage(enemy,c.damage,downwell::RangedShot::degreesToTurns(0),
                downwell::Fixed16::fromInteger(cx),downwell::Fixed16::fromInteger(cy),consumed))return false;
        }
    }
    return run_.effectsSucceeded;
}
