// Aquifer scenery events share the compact room's RNG and phase cutoffs.
bool GameplayWorld::createAquiferScenery(const downwell::DeferredCreateInstance& command){
    if(command.objectId==381)
        return aquifer_.addBubble(downwell::AquiferBubble::fromBuilder(command))||(run_.effectsSucceeded=false);
    if(command.objectId==298){
        if(aquifer_.coralCount==sizeof aquifer_.corals/sizeof *aquifer_.corals)return run_.effectsSucceeded=false;
        aquifer_.corals[aquifer_.coralCount++]={short(command.x),short(command.y),
            static_cast<unsigned char>(command.integerImageIndex)};
        return true;
    }
    if(aquifer_.clamCount==sizeof aquifer_.clams/sizeof *aquifer_.clams)return run_.effectsSucceeded=false;
    auto& clam=aquifer_.clams[aquifer_.clamCount++];
    clam={};
    clam.x=command.x; clam.y=command.y; clam.type=command.auxiliaryState; clam.serial=++aquifer_.serial;
    return true;
}

bool GameplayWorld::createAquiferBubble(int x,int y,bool small,bool rupture,bool active){
    using Q=downwell::Fixed16;
    downwell::AquiferBubble bubble;
    bubble.active=active;
    bubble.drawMotion(enemyRandom_,small);
    if(small){
        // airBubbleS Create's retry loop runs before the image RNG. Each
        // irandom_range word pair is consumed even when the probe succeeds.
        bool blocked;
        if(!solidMeetingPixel(722,x,y,false,blocked))return false;
        if(blocked){
            x=((x+8)>>4)*16; y=((y+8)>>4)*16; // move_snap(16,16)
            unsigned radius=4;
            for(unsigned attempt=0;attempt<=32;++attempt){
                const int dx=int(enemyRandom_.irandomSmall(2*radius))-int(radius);
                const int dy=int(enemyRandom_.irandomSmall(2*radius))-int(radius);
                if(!solidMeetingPixel(722,x+dx,y+dy,false,blocked))return false;
                if(!blocked||attempt==32){x+=dx;y+=dy;break;}
                if(radius<=32)radius+=4;
            }
            bubble.live=!blocked;
        }
    }
    bubble.xx=Q::fromInteger(x).v; bubble.yy=Q::fromInteger(y).v;
    bubble.x=x; bubble.y=y;
    bubble.drawAnimation(enemyRandom_);
    if(rupture){
        bubble.vx=downwell::aquiferRandom(enemyRandom_,-98304,196608);
        bubble.vy=downwell::aquiferRandom(enemyRandom_,-2*65536,65536);
    }
    return aquifer_.addBubble(bubble)||(run_.effectsSucceeded=false);
}

bool GameplayWorld::emitSquidInk(int x,int y,downwell::Fixed16 direction,int speed){
    using Q=downwell::Fixed16;
    downwell::AquiferInk ink;
    // Create draws both fields before emitSquidInk assigns heading and speed.
    const auto rate=downwell::aquiferRandom(enemyRandom_,9830,3277);
    ink.scale=downwell::aquiferRandom(enemyRandom_,13107,52429);
    if(aquifer_.inkCount==sizeof aquifer_.ink/sizeof *aquifer_.ink)return true; // cosmetic
    ink.rate=rate<<(downwell::Binary32Timeline::fraction-16);
    ink.xx=Q::fromInteger(x).v;ink.yy=Q::fromInteger(y).v;
    ink.angle=direction.v;ink.speed=speed;
    ink.serial=++aquifer_.serial;
    aquifer_.ink[aquifer_.inkCount++]=ink;
    return true;
}

bool GameplayWorld::payClamReward(downwell::AquiferClam& clam){
    using Q=downwell::Fixed16;
    const auto x=Q::fromInteger(clam.x),y=Q::fromInteger(clam.y);
    for(unsigned i=0;i<3;++i)
        if(!createAquiferBubble(clam.x,clam.y,false,true))return false;
    if(!run_.stopSound(run_.overlapSounds[1])||
       !downwell::smokeBurstScript<2,1>(x,y,enemyRandom_,[&](int,Q px,Q py){
           return run_.smokeEffects.create(px,py,enemyRandom_)!=0;
       })||!run_.emitFlash<2,1,3>(x,y,enemyRandom_))return run_.effectsSucceeded=false;
    run_.soundPlay(183,85,false,true);
    run_.soundPlayOL(309,85,false,true,"waterThings");
    if(spawnCompactCurrency(2,clam.x-240,clam.y-176,false)<0||
       !run_.smokeEffects.emitDirected(Q::fromInteger(clam.x+8),y,Q::fromInteger(10),Q::fromInteger(3),enemyRandom_)||
       !run_.smokeEffects.emitDirected(Q::fromInteger(clam.x-8),y,Q::fromInteger(170),Q::fromInteger(3),enemyRandom_))
        return run_.effectsSucceeded=false;
    unsigned count=2+unsigned(enemyRandom_.chooseIndexSmall(3)==2);
    if(run_.oxygen.v<50*65536)count=2+enemyRandom_.chooseIndexSmall(2);
    if(run_.oxygen.v<30*65536)count=3;
    for(unsigned i=0;i<count;++i)
        if(!createAquiferBubble(clam.x,clam.y,true))return false;
    clam.active=false;
    return run_.effectsSucceeded;
}

bool GameplayWorld::stepClams(std::uint32_t newest){
    const int viewY=boneViewTopQ8_/256;
    for(unsigned i=0;i<aquifer_.clamCount;++i){
        auto& clam=aquifer_.clams[i];
        if(!clam.live||clam.serial>newest)continue;
        if(clam.y<viewY-160||clam.y>viewY+3000)clam.live=false; // scrOutofview
        if(clam.hit&&clam.active){
            clam.hit=false;
            clam.stunned=true;
            clam.stunAlarm=3;
            if(enemyRandom_.chooseIndexSmall(2)){
                if(!createAquiferBubble(clam.x,clam.y,false))return false;
                aquifer_.bubbles[aquifer_.bubbleCount-1].vx=downwell::aquiferRandom(enemyRandom_,-65536,2*65536);
            }
        }
        if(clam.health<=0&&clam.active&&!payClamReward(clam))return false;
        if(!clam.active){
            const unsigned last=(clam.frames()-1)*2;
            clam.animate=clam.halves<last;
            if(!clam.animate)clam.halves=last;
        }
        clam.flash=clam.stunned;
    }
    return true;
}

bool GameplayWorld::stepAquiferBubbles(std::uint32_t newest,int viewY){
    using Q=downwell::Fixed16;
    const bool hard=run_.hardMode;
    const auto player=downwell::contactPixelBounds(playerInstance_.x,playerInstance_.y,1,1,31);
    // GameMaker runs object 380 before 381, re-reading oxygen after
    // each pickup so a preceding refill can change the next pickup radius.
    static constexpr bool bubbleKinds[]={true,false};
    for(bool small:bubbleKinds)for(unsigned i=0;i<aquifer_.bubbleCount;++i){
        auto& b=aquifer_.bubbles[i];
        if(!b.live||!b.active||b.small!=small||b.serial>newest)continue;
        const bool bound=timeStopBound(b.sprite(hard),b.x,b.y);
        if(!b.step(hard,bound,water_,viewY,[this](int mask,std::int32_t x,std::int32_t y,bool& hit){
            return solidMeetingQ16(mask,x,y,false,hit);
        }))return false;
        if(!small){
            if(!b.live)--aquifer_.microCount;
            if(aquifer_.microCount>48&&enemyRandom_.chooseIndexSmall(3)==2)aquifer_.retireBubble(b);
        }else if(b.obtainable()&&playerInstance_.lifetimeId&&b.reaches(player,run_.oxygen)){
            if(!gainOxygen(Q::fromInteger(10))||
               !compactEffects_.spawnMoving(Q::fromInteger(b.x),Q::fromInteger(b.y),548,
                   {0x3e4ccccdu},Q{},Q{}))return run_.effectsSucceeded=false;
            run_.soundPlayOL(308,85,false,true,"waterThings");
            oxygen_.breathAlarm=downwell::AquiferOxygen::breathInterval(run_.oxygen);
            b.live=false;
        }
    }
    aquifer_.compactBubbles();
    return run_.effectsSucceeded;
}

downwell::AquiferClam* GameplayWorld::clamAt(const downwell::ContactBounds& bounds){
    for(unsigned i=0;i<aquifer_.clamCount;++i){
        auto& clam=aquifer_.clams[i];
        if(clam.live&&downwell::contactBoundsOverlap(bounds,clam.bounds()))return &clam;
    }
    return nullptr;
}

bool GameplayWorld::playerDamageSpark(){
    using Q=downwell::Fixed16;
    return health_<=0||compactCosmeticEffect(
        Q::raw(player_.frameStartXFixed()*256+240L*65536),
        Q::raw(player_.frameStartYFixed()*256+176L*65536),114,fourTenths,-100000);
}

bool GameplayWorld::damageAquiferPlayer(int x,int y,bool pushSideways){
    if(dead()||health_<=0||invulnerability_||run_.playerDamaged)return true;
    --health_;
    if(!run_.contactDamageNumber(player_.frameStartXFixed(),player_.frameStartYFixed(),x-240,y-176,240,176)||
       !playPlayerHurt())return run_.effectsSucceeded=false;
    run_.setPlayerHit();
    compactDamageSlowdown();
    invulnerability_=run_.upgrades.levels[7]?240:90;
    if(pushSideways)player_.contactKnockback(x-240,y-176); // scrTypicalDamage(1, 3, 2)
    else player_.forceJump(0,-2*256); // scrTypicalDamage(1, 0, 2)
    run_.startRechargeSounds(player_);
    if(!applyRechargeEffects()||!requestCameraShake(5,8)||!playerDamageSpark()||!compactTimeoutField())return false;
    run_.noDamage=false; run_.areaNoDamage=false;
    return true;
}

bool GameplayWorld::collideAquiferScenery(){
    const auto player=downwell::contactPixelBounds(playerInstance_.x,playerInstance_.y,1,1,31);
    if(playerInstance_.lifetimeId&&run_.shops.allocatedCount){
        // shopKeeper (280) uses the current sprite's rectangle. The collision
        // writes oxygen directly, leaving the refill flash and alarms alone.
        for(const auto& shop:run_.shops.instances){
            if(!shop.allocated)continue;
            std::int32_t x=shop.x+18,y=shop.y;
            int sprite=shop.keeper.sprite;
            if(shop.children.keeper){
                if(!shopInstances_)return run_.effectsSucceeded=false;
                const auto* keeper=shopInstances_->find(shopInstances_->sourceHandle(shop.children.keeper));
                if(!keeper||!keeper->active||keeper->destroyRequested)continue;
                if(!keeper->x.promoted().roundPixel(x)||!keeper->y.promoted().roundPixel(y))
                    return run_.effectsSucceeded=false;
                sprite=keeper->maskId>=0?keeper->maskId:keeper->spriteId;
            }else if(!shop.keeper.present)continue;
            if(!downwell::contactBoundsOverlap(player,downwell::contactPixelBounds(x,y,1,1,sprite)))continue;
            constexpr auto full=downwell::Fixed16::fromInteger(100);
            constexpr auto one=downwell::Fixed16::fromInteger(1);
            if(run_.oxygen.v<full.v)run_.oxygen.v+=one.v;
            if(run_.oxygen.v>full.v)run_.oxygen=full;
        }
    }
    // Clam collides from any side, including while swimming or time-stopped.
    for(unsigned i=0;i<aquifer_.clamCount;++i){
        auto& clam=aquifer_.clams[i];
        if(!clam.live||!clam.active||!downwell::contactBoundsOverlap(player,clam.bounds()))continue;
        clam.health=0;
        player_.stompBounce();
        run_.startRechargeSounds(player_);
        if(!applyRechargeEffects()||!requestCameraShake(2,10))return false;
        if(run_.upgrades.levels[0]){
            if(!createCompactBlast(276,clam.x,clam.y))return false;
            run_.soundPlay(91+int(enemyRandom_.chooseIndexSmall(3)),60,false,true);
        }
    }
    for(unsigned i=0;i<aquifer_.coralCount;++i){
        const auto& c=aquifer_.corals[i];
        if(c.y<player.top-8||c.y>=player.bottom+4)continue;
        if(downwell::contactBoundsOverlap(player,downwell::contactPixelBounds(c.x,c.y,1,1,547))&&
           !damageAquiferPlayer(c.x,c.y,false))return false;
    }
    // airBubbleS separates overlapping bubbles; the equal-x tie only
    // changes the younger one's velocity. airBubbleMicro's event is empty.
    for(unsigned i=0;i<aquifer_.bubbleCount;++i){
        auto& a=aquifer_.bubbles[i];
        if(!a.small||!a.active)continue;
        const auto bounds=a.bounds(run_.hardMode);
        for(unsigned j=i+1;j<aquifer_.bubbleCount;++j){
            auto& b=aquifer_.bubbles[j];
            if(!b.small||!b.active||!downwell::contactBoundsOverlap(bounds,b.bounds(run_.hardMode)))continue;
            if(a.x!=b.x)a.vx=a.x>b.x?13107:-13107;
            b.vx=b.x>=a.x?13107:-13107;
        }
    }
    return run_.effectsSucceeded;
}
