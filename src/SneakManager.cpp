#include "SneakManager.h"

#include "DebugLog.h"
#include "Settings.h"

namespace
{
    // speed: -1 is the quickest follower, +1 the slowest. The result never drops
    // below 0.2 s or exceeds a_maxSeconds unless the base delay already does.
    [[nodiscard]] std::chrono::milliseconds ScaleDelay(float a_speed, float a_strength, float a_maxSeconds)
    {
        const float base = Settings::GetSingleton()->reactionDelaySeconds;
        const float multiplier = 1.0f + a_strength * a_speed * (a_speed < 0.0f ? 0.75f : 0.5f);
        const float seconds =
            std::clamp(base * multiplier, std::min(base, 0.2f), std::max(base, a_maxSeconds));
        return std::chrono::milliseconds(std::lround(seconds * 1000.0f));
    }

    // Confidence: 0 Cowardly .. 4 Foolhardy. Bolder followers draw sooner.
    [[nodiscard]] std::chrono::milliseconds DrawDelay(RE::Actor* a_actor)
    {
        const auto* settings = Settings::GetSingleton();
        auto* values = a_actor->AsActorValueOwner();
        if (!settings->personalityDelay || !values) {
            return ScaleDelay(0.0f, 0.0f, 0.0f);
        }
        const float confidence = std::clamp(values->GetActorValue(RE::ActorValue::kConfidence), 0.0f, 4.0f);
        return ScaleDelay((2.0f - confidence) / 2.0f, settings->confidenceStrength, 1.5f);
    }

    // Morality: 0 Any crime .. 3 No crime. Less scrupulous followers sneak sooner.
    [[nodiscard]] std::chrono::milliseconds SneakDelay(RE::Actor* a_actor)
    {
        const auto* settings = Settings::GetSingleton();
        auto* values = a_actor->AsActorValueOwner();
        if (!settings->personalityDelay || !values) {
            return ScaleDelay(0.0f, 0.0f, 0.0f);
        }
        const float morality = std::clamp(values->GetActorValue(RE::ActorValue::kMorality), 0.0f, 3.0f);
        return ScaleDelay((morality - 1.5f) / 1.5f, settings->moralityStrength, 0.8f);
    }

    [[nodiscard]] bool IsWithinViewCone(
        const RE::Actor* a_observer,
        const RE::Actor* a_target,
        float a_maxViewAngleDegrees)
    {
        if (a_maxViewAngleDegrees >= 360.0f) {
            return true;
        }

        const auto observerPos = a_observer->GetPosition();
        const auto targetPos = a_target->GetPosition();

        const float dx = targetPos.x - observerPos.x;
        const float dy = targetPos.y - observerPos.y;
        const float lenSq = dx * dx + dy * dy;
        if (lenSq < 1e-4f) {
            return true;
        }

        const float invLen = 1.0f / std::sqrt(lenSq);
        const float dirX = dx * invLen;
        const float dirY = dy * invLen;

        // Skyrim's Z angle (radians) measures clockwise from +Y (north).
        const float heading = a_observer->GetAngleZ();
        const float forwardX = std::sin(heading);
        const float forwardY = std::cos(heading);

        const float dot = std::clamp(forwardX * dirX + forwardY * dirY, -1.0f, 1.0f);
        const float halfConeRad = (a_maxViewAngleDegrees * 0.5f) * (std::numbers::pi_v<float> / 180.0f);
        return dot >= std::cos(halfConeRad);
    }

    struct ScopedTeammateSuppress
    {
        RE::Actor* actor = nullptr;
        bool active = false;

        ScopedTeammateSuppress(RE::Actor* a_actor, bool a_suppress) :
            actor(a_actor), active(a_suppress && a_actor != nullptr)
        {
            if (active) {
                actor->GetActorRuntimeData().boolBits.reset(RE::Actor::BOOL_BITS::kPlayerTeammate);
            }
        }

        ~ScopedTeammateSuppress()
        {
            if (active) {
                actor->GetActorRuntimeData().boolBits.set(RE::Actor::BOOL_BITS::kPlayerTeammate);
            }
        }

        ScopedTeammateSuppress(const ScopedTeammateSuppress&) = delete;
        ScopedTeammateSuppress& operator=(const ScopedTeammateSuppress&) = delete;
    };
    thread_local bool t_allowDrawWeapon = false;

    struct ScopedAllowDrawWeapon
    {
        bool prev = false;
        ScopedAllowDrawWeapon() : prev(t_allowDrawWeapon) { t_allowDrawWeapon = true; }
        ~ScopedAllowDrawWeapon() { t_allowDrawWeapon = prev; }
    };
}

SneakManager* SneakManager::GetSingleton()
{
    static SneakManager singleton;
    return &singleton;
}

void SneakManager::InstallHooks()
{
    REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_Character[0] };
    _origUpdate = vtbl.write_vfunc(0x0AD, CharacterUpdateHook);
    _origDrawWeaponMagicHands = vtbl.write_vfunc(0x0A6, DrawWeaponMagicHandsHook);
    logger::info("Installed Character hooks: Update (0x0AD), DrawWeaponMagicHands (0x0A6).");
}

void SneakManager::Reset()
{
    std::scoped_lock lock(_mutex);
    _states.clear();
}

bool SneakManager::CanFollowerDetectPlayer(RE::Actor* a_follower, RE::PlayerCharacter* a_player) const
{
    const auto* settings = Settings::GetSingleton();
    if (!a_follower || !a_player) {
        return false;
    }

    const bool inCombat = settings->syncOnCombat && a_follower->IsInCombat();
    const bool playerInvisible =
        settings->respectInvisibility && a_player->AsActorValueOwner() &&
        a_player->AsActorValueOwner()->GetActorValue(RE::ActorValue::kInvisibility) > 0.0f;

    const float distance = a_follower->GetPosition().GetDistance(a_player->GetPosition());
    const bool inDist = distance <= settings->maxDetectionDistance;
    const bool inCone = !settings->requireViewCone ||
                        IsWithinViewCone(a_follower, a_player, settings->maxViewAngleDegrees);

    bool hasLOS = true;
    if (settings->requireLineOfSight) {
        bool arg2 = false;
        hasLOS = a_follower->HasLineOfSight(a_player, arg2);
    }

    std::int32_t detectionLevel = 0;
    bool engineDetected = true;
    if (settings->useEngineDetection) {
        detectionLevel = a_follower->RequestDetectionLevel(a_player);
        engineDetected = detectionLevel >= settings->minDetectionLevel;
    }

    const bool detected = inCombat || (!playerInvisible && inDist && inCone && hasLOS && engineDetected);

    if (settings->debugLogging) {
        static std::unordered_map<RE::FormID, std::chrono::steady_clock::time_point> lastLog;
        const auto now = std::chrono::steady_clock::now();
        auto& prev = lastLog[a_follower->GetFormID()];
        if (now - prev >= std::chrono::seconds(1)) {
            prev = now;
            const bool pDrawn = a_player->AsActorState() ? a_player->AsActorState()->IsWeaponDrawn() : false;
            const bool fDrawn = a_follower->AsActorState() ? a_follower->AsActorState()->IsWeaponDrawn() : false;
            logger::info(
                "[DBG] {:08X} ({}) dist={:.1f} inCone={} hasLOS={} inv={} combat={} => detected={} pSneak={} fSneak={} pDrawn={} fDrawn={}",
                a_follower->GetFormID(),
                a_follower->GetDisplayFullName(),
                distance,
                inCone,
                hasLOS,
                playerInvisible,
                inCombat,
                detected,
                a_player->IsSneaking(),
                a_follower->IsSneaking(),
                pDrawn,
                fDrawn);
        }
    }

    return detected;
}

void SneakManager::LogStatus(RE::Character* a_actor, const std::string& a_status, bool a_stanceMismatch)
{
    const auto formID = a_actor->GetFormID();
    const auto now = std::chrono::steady_clock::now();
    bool changed = false;
    bool stuck = false;
    {
        std::scoped_lock lock(_mutex);
        auto& st = _states[formID];
        if (st.lastStatus != a_status) {
            st.lastStatus = a_status;
            changed = true;
        }
        if (!a_stanceMismatch) {
            st.mismatchSince = {};
            st.mismatchReported = false;
        } else if (st.mismatchSince == std::chrono::steady_clock::time_point{}) {
            st.mismatchSince = now;
        } else if (!st.mismatchReported && now - st.mismatchSince >= std::chrono::seconds(3)) {
            st.mismatchReported = true;
            stuck = true;
        }
    }

    if (changed) {
        logger::info("[STATE] {:08X} ({}) {}", formID, a_actor->GetDisplayFullName(), a_status);
        logger::info("[ANIM] {:08X} {}", formID, DebugLog::ActiveClips(formID));
    }
    if (stuck) {
        logger::warn("{:08X} ({}) has not matched the wanted stance for 3 s: {}", formID,
            a_actor->GetDisplayFullName(), a_status);
        logger::warn("[ANIM] {:08X} {}", formID, DebugLog::ActiveClips(formID));
    }
}

// Repeated cancelling means something keeps putting the follower back into sneak.
// Reported even without debug logging, at most once per 5 seconds.
void SneakManager::CountSneakCancel(RE::Character* a_actor)
{
    const auto formID = a_actor->GetFormID();
    const auto now = std::chrono::steady_clock::now();
    bool report = false;
    {
        std::scoped_lock lock(_mutex);
        auto& st = _states[formID];
        if (now - st.cancelWindowStart >= std::chrono::seconds(5)) {
            st.cancelWindowStart = now;
            st.cancelCount = 0;
        }
        report = ++st.cancelCount == 20;
    }

    if (report) {
        logger::warn(
            "{:08X} ({}) had sneak cancelled 20 times within 5 s. Something else may be forcing it.",
            formID,
            a_actor->GetDisplayFullName());
        logger::warn("[ANIM] {:08X} {}", formID, DebugLog::ActiveClips(formID));
    }
}

// SneakStart is only sent when the wanted stance changes, and an idle animation
// can swallow it. If the follower is still standing a second later, end the idle
// and ask again, up to three times per episode.
void SneakManager::RetrySneak(RE::Character* a_actor, bool a_missing)
{
    constexpr auto kRetryDelay = std::chrono::seconds(1);
    constexpr int kMaxRetries = 3;

    // Never pull a follower out of a chair, bed, mount, fight and the like.
    const auto* state = a_actor->AsActorState();
    const bool busy = !state || state->GetSitSleepState() != RE::SIT_SLEEP_STATE::kNormal ||
                      state->GetKnockState() != RE::KNOCK_STATE_ENUM::kNormal || state->IsSwimming() ||
                      state->IsBleedingOut() || a_actor->IsOnMount() || a_actor->IsInCombat();

    int attempt = 0;
    {
        std::scoped_lock lock(_mutex);
        auto& st = _states[a_actor->GetFormID()];
        if (!a_missing || busy) {
            st.sneakMissingSince = {};
            if (!a_missing) {
                st.sneakRetries = 0;
            }
            return;
        }

        const auto now = std::chrono::steady_clock::now();
        if (st.sneakMissingSince == std::chrono::steady_clock::time_point{}) {
            st.sneakMissingSince = now;
        } else if (st.sneakRetries < kMaxRetries && now - st.sneakMissingSince >= kRetryDelay) {
            st.sneakMissingSince = now;
            attempt = ++st.sneakRetries;
        }
    }

    if (attempt > 0) {
        a_actor->NotifyAnimationGraph("IdleForceDefaultState"sv);
        a_actor->NotifyAnimationGraph("SneakStart"sv);
        if (Settings::GetSingleton()->debugLogging) {
            logger::info(
                "[RETRY] {:08X} ({}) still standing, ended idle and re-sent SneakStart (attempt {}).",
                a_actor->GetFormID(),
                a_actor->GetDisplayFullName(),
                attempt);
        }
    }
}

void SneakManager::ReleaseFollower(RE::Character* a_actor)
{
    // Release anything the mod is still holding, then forget the follower so
    // tracking them again starts from their current state instead of a stale one.
    bool shouldRestoreMove = false;
    bool shouldReleaseSneak = false;
    {
        std::scoped_lock lock(_mutex);
        auto it = _states.find(a_actor->GetFormID());
        if (it == _states.end()) {
            return;
        }
        shouldRestoreMove = it->second.stoppedForInvisibility;
        shouldReleaseSneak = it->second.forcingSneak;
        _states.erase(it);
    }

    if (Settings::GetSingleton()->debugLogging) {
        logger::info(
            "[RELEASE] {:08X} ({}) enabled={} teammate={} dead={} disabled={} loaded={} releaseSneak={} releaseMovement={}",
            a_actor->GetFormID(),
            a_actor->GetDisplayFullName(),
            Settings::GetSingleton()->enabled,
            a_actor->IsPlayerTeammate(),
            a_actor->IsDead(),
            a_actor->IsDisabled(),
            a_actor->Is3DLoaded(),
            shouldReleaseSneak,
            shouldRestoreMove);
    }

    if (shouldReleaseSneak) {
        if (auto* state = a_actor->AsActorState()) {
            state->actorState2.forceSneak = 0;
        }
    }
    // Clearing forceSneak does not stand up a dismissed follower: they no longer
    // mirror the player, so end the sneak explicitly.
    if (!a_actor->IsPlayerTeammate() && !a_actor->IsDead() && a_actor->IsSneaking()) {
        if (auto* state = a_actor->AsActorState()) {
            state->actorState2.forceSneak = 0;
            state->actorState1.sneaking = 0;
        }
        a_actor->NotifyAnimationGraph("SneakStop"sv);
    }
    if (shouldRestoreMove) {
        a_actor->GetActorRuntimeData().boolFlags.reset(RE::Actor::BOOL_FLAGS::kMovementBlocked);
        if (!a_actor->IsDead()) {
            a_actor->EvaluatePackage(true, false);
        }
    }
}

void SneakManager::HandleCharacterUpdate(RE::Character* a_actor, float a_delta)
{
    const auto* settings = Settings::GetSingleton();
    if (!a_actor) {
        _origUpdate(a_actor, a_delta);
        return;
    }

    // Covers the mod being disabled as well as a follower who was dismissed, died
    // or was unloaded while the mod was still holding their stance or movement.
    if (!settings->enabled || a_actor->IsDead() || a_actor->IsDisabled() || !a_actor->Is3DLoaded() ||
        !a_actor->IsPlayerTeammate()) {
        ReleaseFollower(a_actor);
        _origUpdate(a_actor, a_delta);
        return;
    }

    const auto formID = a_actor->GetFormID();
    DebugLog::Watch(formID);
    auto* player = RE::PlayerCharacter::GetSingleton();
    if (!player || a_actor == player || !player->Is3DLoaded()) {
        _origUpdate(a_actor, a_delta);
        return;
    }

    const bool playerSneaking = player->IsSneaking();
    const bool playerWeaponDrawn = player->AsActorState() ? player->AsActorState()->IsWeaponDrawn() : false;
    const bool followerWeaponDrawn = a_actor->AsActorState() ? a_actor->AsActorState()->IsWeaponDrawn() : false;
    const auto now = std::chrono::steady_clock::now();
    const auto checkInterval = std::chrono::milliseconds(
        static_cast<std::int64_t>(std::max(50.0f, settings->updateIntervalSeconds * 1000.0f)));

    bool shouldCheck = false;
    bool desiredSneak = false;
    bool prevAppliedSneak = false;
    bool desiredWeaponDrawn = false;
    bool prevAppliedWeaponDrawn = false;
    bool wasInitialized = false;

    {
        std::scoped_lock lock(_mutex);
        auto& st = _states[formID];
        if (!st.initialized || (now - st.lastCheck) >= checkInterval) {
            shouldCheck = true;
            st.lastCheck = now;
        }
        desiredSneak = st.desiredSneak;
        prevAppliedSneak = st.lastAppliedSneak;
        desiredWeaponDrawn = st.desiredWeaponDrawn;
        prevAppliedWeaponDrawn = st.lastAppliedWeaponDrawn;
        wasInitialized = st.initialized;
    }

    if (shouldCheck) {
        const bool detected = CanFollowerDetectPlayer(a_actor, player);
        const bool inCombat = settings->syncOnCombat && a_actor->IsInCombat();
        const bool useDelay =
            settings->enableReactionDelay && settings->reactionDelaySeconds > 0.0f && !inCombat;
        const auto sneakDelay = SneakDelay(a_actor);
        const auto drawDelay = DrawDelay(a_actor);

        std::scoped_lock lock(_mutex);
        auto& st = _states[formID];
        if (!st.initialized) {
            st.desiredSneak = detected ? playerSneaking : a_actor->IsSneaking();
            st.lastAppliedSneak = st.desiredSneak;
            st.desiredWeaponDrawn = detected ? playerWeaponDrawn : followerWeaponDrawn;
            st.lastAppliedWeaponDrawn = st.desiredWeaponDrawn;
            st.initialized = true;
            wasInitialized = true;
        } else if (detected) {
            if (useDelay) {
                if (playerSneaking != st.desiredSneak) {
                    if (!st.hasPendingSneak || st.pendingSneak != playerSneaking) {
                        st.hasPendingSneak = true;
                        st.pendingSneak = playerSneaking;
                        st.pendingSneakAt = now + sneakDelay;
                    } else if (now >= st.pendingSneakAt) {
                        st.desiredSneak = st.pendingSneak;
                        st.hasPendingSneak = false;
                    }
                } else {
                    st.hasPendingSneak = false;
                }

                if (playerWeaponDrawn != st.desiredWeaponDrawn) {
                    if (!st.hasPendingWeaponDraw || st.pendingWeaponDraw != playerWeaponDrawn) {
                        st.hasPendingWeaponDraw = true;
                        st.pendingWeaponDraw = playerWeaponDrawn;
                        st.pendingWeaponDrawAt = now + drawDelay;
                    } else if (now >= st.pendingWeaponDrawAt) {
                        st.desiredWeaponDrawn = st.pendingWeaponDraw;
                        st.hasPendingWeaponDraw = false;
                    }
                } else {
                    st.hasPendingWeaponDraw = false;
                }
            } else {
                st.desiredSneak = playerSneaking;
                st.hasPendingSneak = false;
                st.desiredWeaponDrawn = playerWeaponDrawn;
                st.hasPendingWeaponDraw = false;
            }
        } else {
            // Lost sight or player became invisible: cancel any pending delayed transitions.
            st.hasPendingSneak = false;
            st.hasPendingWeaponDraw = false;
        }
        desiredSneak = st.desiredSneak;
        desiredWeaponDrawn = st.desiredWeaponDrawn;
    }

    const bool playerInvisible =
        player->AsActorValueOwner() &&
        player->AsActorValueOwner()->GetActorValue(RE::ActorValue::kInvisibility) > 0.0f;
    const bool inCombat = settings->syncOnCombat && a_actor->IsInCombat();
    const bool freezeForInvisibility = settings->respectInvisibility && playerInvisible && !inCombat;
    const bool shouldStopFollowing = settings->stopFollowingWhenInvisible && playerInvisible && !inCombat;

    const bool suppressSneakMirror =
        settings->syncSneak && wasInitialized && !desiredSneak && (playerSneaking || freezeForInvisibility);
    const bool suppressWeaponMirror =
        settings->syncWeaponDraw && wasInitialized && (desiredWeaponDrawn != playerWeaponDrawn);
    const bool suppressTeammateMirror =
        suppressSneakMirror || suppressWeaponMirror || freezeForInvisibility;

    // Hold forceSneak whenever desiredSneak is true AND either:
    //  - the player stood up undetected, OR
    //  - we are suppressing kPlayerTeammate (weapon-draw delay/freeze or invisibility), OR
    //  - we are blocking the follower's movement because the player is invisible
    //    (independent of respectInvisibility).
    const bool forceKeepSneaking = settings->syncSneak && wasInitialized && desiredSneak &&
                                   (!playerSneaking || suppressTeammateMirror || shouldStopFollowing);

    if (auto* state = a_actor->AsActorState()) {
        state->actorState2.forceSneak = forceKeepSneaking ? 1 : 0;
        std::scoped_lock lock(_mutex);
        _states[formID].forcingSneak = forceKeepSneaking;
    }

    {
        // Only suppress kPlayerTeammate for the exact duration of Character::Update
        // when the player's stance or weapon-draw state differs from what an
        // undetected follower remembers (or while the player is invisible).
        // Dialogue, trading, crime, and other mods always see kPlayerTeammate=true.
        ScopedTeammateSuppress guard(a_actor, suppressTeammateMirror);
        _origUpdate(a_actor, a_delta);
    }

    if (suppressSneakMirror && a_actor->IsSneaking()) {
        if (auto* state = a_actor->AsActorState()) {
            state->actorState1.sneaking = 0;
        }
        a_actor->NotifyAnimationGraph("SneakStop"sv);
        CountSneakCancel(a_actor);
    }

    if (settings->disableHeadtrackingWhenInvisible && playerInvisible && !inCombat) {
        if (auto* process = a_actor->GetActorRuntimeData().currentProcess) {
            if (auto* high = process->high) {
                for (std::uint32_t i = 0; i < RE::HighProcessData::HEAD_TRACK_TYPE::kTotal; ++i) {
                    const auto target = high->headTrackTarget[i].get();
                    if (target && target.get() == player) {
                        high->ClearHeadtrackTarget(
                            static_cast<RE::HighProcessData::HEAD_TRACK_TYPE>(i),
                            false);
                        high->headTracked[i] = false;
                    }
                }
            }
        }
    }

    bool wasStoppedForInvis = false;
    {
        std::scoped_lock lock(_mutex);
        auto& st = _states[formID];
        wasStoppedForInvis = st.stoppedForInvisibility;
        if (shouldStopFollowing != st.stoppedForInvisibility) {
            st.stoppedForInvisibility = shouldStopFollowing;
        }
    }

    if (shouldStopFollowing) {
        a_actor->GetActorRuntimeData().boolFlags.set(RE::Actor::BOOL_FLAGS::kMovementBlocked);
        a_actor->StopMoving(a_delta);
    } else if (wasStoppedForInvis) {
        a_actor->GetActorRuntimeData().boolFlags.reset(RE::Actor::BOOL_FLAGS::kMovementBlocked);
        a_actor->EvaluatePackage(true, false);
    }

    if (settings->syncSneak && wasInitialized && prevAppliedSneak != desiredSneak) {
        a_actor->NotifyAnimationGraph(desiredSneak ? "SneakStart"sv : "SneakStop"sv);
        {
            std::scoped_lock lock(_mutex);
            _states[formID].lastAppliedSneak = desiredSneak;
        }
        if (settings->debugLogging) {
            logger::info(
                "Sneak transition {:08X} ({}) -> desiredSneak={} (pSneak={}, suppress={}, force={})",
                formID,
                a_actor->GetDisplayFullName(),
                desiredSneak,
                playerSneaking,
                suppressSneakMirror,
                forceKeepSneaking);
        }
    }

    if (settings->syncWeaponDraw && wasInitialized && prevAppliedWeaponDrawn != desiredWeaponDrawn) {
        {
            ScopedAllowDrawWeapon allow;
            a_actor->DrawWeaponMagicHands(desiredWeaponDrawn);
        }
        {
            std::scoped_lock lock(_mutex);
            _states[formID].lastAppliedWeaponDrawn = desiredWeaponDrawn;
        }
        if (settings->debugLogging) {
            logger::info(
                "Weapon transition {:08X} ({}) -> desiredWeaponDrawn={} (pDrawn={}, suppress={})",
                formID,
                a_actor->GetDisplayFullName(),
                desiredWeaponDrawn,
                playerWeaponDrawn,
                suppressWeaponMirror);
        }
    }

    if (settings->syncSneak && wasInitialized) {
        RetrySneak(a_actor, desiredSneak && !a_actor->IsSneaking());
    }

    if (settings->debugLogging) {
        const bool sneaking = a_actor->IsSneaking();
        const bool drawn = a_actor->AsActorState() && a_actor->AsActorState()->IsWeaponDrawn();
        const auto status = fmt::format(
            "wantSneak={} isSneak={} wantDrawn={} isDrawn={} forceSneak={} teammateHidden={} movementBlocked={} "
            "playerSneak={} playerDrawn={} playerInvisible={} combat={}",
            desiredSneak, sneaking, desiredWeaponDrawn, drawn, forceKeepSneaking, suppressTeammateMirror,
            shouldStopFollowing, playerSneaking, playerWeaponDrawn, playerInvisible, inCombat);
        const bool mismatch = wasInitialized && ((settings->syncSneak && desiredSneak != sneaking) ||
                                                    (settings->syncWeaponDraw && desiredWeaponDrawn != drawn));
        auto* values = a_actor->AsActorValueOwner();
        const auto personality = fmt::format(
            " confidence={:.0f} morality={:.0f} sneakDelayMs={} drawDelayMs={}",
            values ? values->GetActorValue(RE::ActorValue::kConfidence) : -1.0f,
            values ? values->GetActorValue(RE::ActorValue::kMorality) : -1.0f,
            SneakDelay(a_actor).count(), DrawDelay(a_actor).count());
        LogStatus(a_actor, status + personality, mismatch);
    }
}

bool SneakManager::ShouldBlockWeaponDraw(RE::Character* a_actor, bool a_draw)
{
    const auto* settings = Settings::GetSingleton();
    if (!settings->enabled || !settings->syncWeaponDraw || !a_actor || a_actor->IsDead() || a_actor->IsDisabled() ||
        !a_actor->Is3DLoaded() || !a_actor->IsPlayerTeammate()) {
        return false;
    }

    auto* player = RE::PlayerCharacter::GetSingleton();
    if (!player || a_actor == player || !player->Is3DLoaded()) {
        return false;
    }

    if (settings->syncOnCombat && a_actor->IsInCombat()) {
        return false;
    }

    const bool detected = CanFollowerDetectPlayer(a_actor, player);
    const bool useDelay = settings->enableReactionDelay && settings->reactionDelaySeconds > 0.0f;
    const auto now = std::chrono::steady_clock::now();
    const auto delayDuration = DrawDelay(a_actor);
    const auto formID = a_actor->GetFormID();
    const bool followerWeaponDrawn = a_actor->AsActorState() ? a_actor->AsActorState()->IsWeaponDrawn() : false;

    bool block = false;
    bool desired = followerWeaponDrawn;
    {
        std::scoped_lock lock(_mutex);
        auto& st = _states[formID];
        if (!st.initialized) {
            st.desiredSneak = detected ? player->IsSneaking() : a_actor->IsSneaking();
            st.lastAppliedSneak = st.desiredSneak;
            st.desiredWeaponDrawn = detected ? a_draw : followerWeaponDrawn;
            st.lastAppliedWeaponDrawn = st.desiredWeaponDrawn;
            st.initialized = true;
        } else if (detected) {
            if (useDelay && a_draw != st.desiredWeaponDrawn) {
                if (!st.hasPendingWeaponDraw || st.pendingWeaponDraw != a_draw) {
                    st.hasPendingWeaponDraw = true;
                    st.pendingWeaponDraw = a_draw;
                    st.pendingWeaponDrawAt = now + delayDuration;
                }
                if (now < st.pendingWeaponDrawAt) {
                    block = true;
                } else {
                    st.desiredWeaponDrawn = a_draw;
                    st.lastAppliedWeaponDrawn = a_draw;
                    st.hasPendingWeaponDraw = false;
                }
            } else {
                st.desiredWeaponDrawn = a_draw;
                st.lastAppliedWeaponDrawn = a_draw;
                st.hasPendingWeaponDraw = false;
            }
        } else {
            st.hasPendingWeaponDraw = false;
            if (a_draw != st.desiredWeaponDrawn) {
                block = true;
            }
        }

        desired = st.desiredWeaponDrawn;
    }

    if (settings->debugLogging && block) {
        logger::info(
            "Blocked weapon draw {:08X} ({}) requested={} desired={} (detected={}, delay={})",
            formID,
            a_actor->GetDisplayFullName(),
            a_draw,
            desired,
            detected,
            useDelay);
    }

    return block;
}

void SneakManager::CharacterUpdateHook(RE::Character* a_this, float a_delta)
{
    GetSingleton()->HandleCharacterUpdate(a_this, a_delta);
}

void SneakManager::DrawWeaponMagicHandsHook(RE::Character* a_this, bool a_draw)
{
    if (!t_allowDrawWeapon && GetSingleton()->ShouldBlockWeaponDraw(a_this, a_draw)) {
        return;
    }
    _origDrawWeaponMagicHands(a_this, a_draw);
}
