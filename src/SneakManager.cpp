#include "SneakManager.h"

#include "Settings.h"

namespace
{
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
    logger::info("Installed Character::Update vfunc hook (0x0AD).");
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

    const bool detected = inCombat || (inDist && inCone && hasLOS && engineDetected);

    if (settings->debugLogging) {
        static std::unordered_map<RE::FormID, std::chrono::steady_clock::time_point> lastLog;
        const auto now = std::chrono::steady_clock::now();
        auto& prev = lastLog[a_follower->GetFormID()];
        if (now - prev >= std::chrono::seconds(1)) {
            prev = now;
            logger::info(
                "[DBG] {:08X} ({}) dist={:.1f} inCone={} hasLOS={} combat={} => detected={} pSneak={} fSneak={}",
                a_follower->GetFormID(),
                a_follower->GetDisplayFullName(),
                distance,
                inCone,
                hasLOS,
                inCombat,
                detected,
                a_player->IsSneaking(),
                a_follower->IsSneaking());
        }
    }

    return detected;
}

void SneakManager::HandleCharacterUpdate(RE::Character* a_actor, float a_delta)
{
    const auto* settings = Settings::GetSingleton();
    if (!settings->enabled || !a_actor || a_actor->IsDead() || a_actor->IsDisabled() || !a_actor->Is3DLoaded() ||
        !a_actor->IsPlayerTeammate()) {
        _origUpdate(a_actor, a_delta);
        return;
    }

    auto* player = RE::PlayerCharacter::GetSingleton();
    if (!player || a_actor == player || !player->Is3DLoaded()) {
        _origUpdate(a_actor, a_delta);
        return;
    }

    const auto formID = a_actor->GetFormID();
    const bool playerSneaking = player->IsSneaking();
    const auto now = std::chrono::steady_clock::now();
    const auto checkInterval = std::chrono::milliseconds(
        static_cast<std::int64_t>(std::max(50.0f, settings->updateIntervalSeconds * 1000.0f)));

    bool shouldCheck = false;
    bool desiredSneak = false;
    bool prevApplied = false;
    bool wasInitialized = false;

    {
        std::scoped_lock lock(_mutex);
        auto& st = _states[formID];
        if (!st.initialized || (now - st.lastCheck) >= checkInterval) {
            shouldCheck = true;
            st.lastCheck = now;
        }
        desiredSneak = st.desiredSneak;
        prevApplied = st.lastAppliedSneak;
        wasInitialized = st.initialized;
    }

    if (shouldCheck) {
        const bool detected = CanFollowerDetectPlayer(a_actor, player);
        std::scoped_lock lock(_mutex);
        auto& st = _states[formID];
        if (!st.initialized) {
            st.desiredSneak = detected ? playerSneaking : a_actor->IsSneaking();
            st.lastAppliedSneak = st.desiredSneak;
            st.initialized = true;
            wasInitialized = true;
        } else if (detected) {
            st.desiredSneak = playerSneaking;
        }
        desiredSneak = st.desiredSneak;
    }

    const bool suppressTeammateMirror = wasInitialized && !desiredSneak && playerSneaking;
    const bool forceKeepSneaking = wasInitialized && desiredSneak && !playerSneaking;

    if (auto* state = a_actor->AsActorState()) {
        if (forceKeepSneaking) {
            state->actorState2.forceSneak = 1;
        } else {
            state->actorState2.forceSneak = 0;
        }
    }

    {
        // Only suppress kPlayerTeammate for the exact duration of Character::Update
        // when the player is sneaking undetected behind a standing follower.
        // Dialogue, trading, crime, and external mods always see kPlayerTeammate=true.
        ScopedTeammateSuppress guard(a_actor, suppressTeammateMirror);
        _origUpdate(a_actor, a_delta);
    }

    if (suppressTeammateMirror && a_actor->IsSneaking()) {
        if (auto* state = a_actor->AsActorState()) {
            state->actorState1.sneaking = 0;
        }
    }

    if (wasInitialized && prevApplied != desiredSneak) {
        a_actor->NotifyAnimationGraph(desiredSneak ? "SneakStart"sv : "SneakStop"sv);
        {
            std::scoped_lock lock(_mutex);
            _states[formID].lastAppliedSneak = desiredSneak;
        }
        if (settings->debugLogging) {
            logger::info(
                "Transition {:08X} ({}) -> desiredSneak={} (pSneak={}, suppress={}, force={})",
                formID,
                a_actor->GetDisplayFullName(),
                desiredSneak,
                playerSneaking,
                suppressTeammateMirror,
                forceKeepSneaking);
        }
    }
}

void SneakManager::CharacterUpdateHook(RE::Character* a_this, float a_delta)
{
    GetSingleton()->HandleCharacterUpdate(a_this, a_delta);
}
