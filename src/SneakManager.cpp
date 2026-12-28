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

    [[nodiscard]] bool IsEligibleFollower(RE::Actor* a_actor, RE::PlayerCharacter* a_player)
    {
        if (!a_actor || a_actor == a_player) {
            return false;
        }
        if (a_actor->IsDead() || a_actor->IsDisabled() || !a_actor->Is3DLoaded()) {
            return false;
        }
        return a_actor->IsPlayerTeammate();
    }
}

SneakManager* SneakManager::GetSingleton()
{
    static SneakManager singleton;
    return &singleton;
}

void SneakManager::Reset()
{
    std::scoped_lock lock(_mutex);
    _knownPlayerSneakState.clear();
}

bool SneakManager::CanFollowerDetectPlayer(RE::Actor* a_follower, RE::PlayerCharacter* a_player) const
{
    const auto* settings = Settings::GetSingleton();
    if (!a_follower || !a_player) {
        return false;
    }

    if (settings->syncOnCombat && a_follower->IsInCombat()) {
        return true;
    }

    const float distance = a_follower->GetPosition().GetDistance(a_player->GetPosition());
    if (distance > settings->maxDetectionDistance) {
        return false;
    }

    if (settings->requireViewCone && !IsWithinViewCone(a_follower, a_player, settings->maxViewAngleDegrees)) {
        return false;
    }

    if (settings->requireLineOfSight) {
        bool arg2 = false;
        if (!a_follower->HasLineOfSight(a_player, arg2)) {
            return false;
        }
    }

    if (settings->useEngineDetection) {
        const std::int32_t detectionLevel = a_follower->RequestDetectionLevel(a_player);
        if (detectionLevel < settings->minDetectionLevel) {
            return false;
        }
    }

    return true;
}

bool SneakManager::GetDesiredSneakState(RE::Actor* a_follower, RE::PlayerCharacter* a_player)
{
    const auto formID = a_follower->GetFormID();
    const bool playerSneaking = a_player->IsSneaking();
    const bool detected = CanFollowerDetectPlayer(a_follower, a_player);

    std::scoped_lock lock(_mutex);
    auto it = _knownPlayerSneakState.find(formID);
    if (it == _knownPlayerSneakState.end()) {
        // Initialize from the follower's current stance if undetected on first sight,
        // or the player's stance if currently detected.
        const bool initialState = detected ? playerSneaking : a_follower->IsSneaking();
        _knownPlayerSneakState.emplace(formID, initialState);
        return initialState;
    }

    if (detected) {
        it->second = playerSneaking;
    }

    return it->second;
}

void SneakManager::ApplySneakState(RE::Actor* a_follower, bool a_shouldSneak) const
{
    if (!a_follower) {
        return;
    }

    const bool currentlySneaking = a_follower->IsSneaking();
    if (currentlySneaking == a_shouldSneak) {
        return;
    }

    // Update both actor movement state flag and Havok behavior graph so visuals
    // and stealth state stay synchronized.
    if (auto* state = a_follower->AsActorState()) {
        state->actorState1.sneaking = a_shouldSneak ? 1 : 0;
    }

    a_follower->NotifyAnimationGraph(a_shouldSneak ? "SneakStart"sv : "SneakStop"sv);

    if (Settings::GetSingleton()->debugLogging) {
        logger::info(
            "Follower {:08X} ({}) -> sneak={}",
            a_follower->GetFormID(),
            a_follower->GetDisplayFullName(),
            a_shouldSneak);
    }
}

void SneakManager::Update()
{
    const auto* settings = Settings::GetSingleton();
    if (!settings->enabled) {
        return;
    }

    auto* player = RE::PlayerCharacter::GetSingleton();
    if (!player || !player->Is3DLoaded()) {
        return;
    }

    auto* processLists = RE::ProcessLists::GetSingleton();
    if (!processLists) {
        return;
    }

    // Iterate high-process (loaded, active AI) actors in the current area.
    for (auto& handle : processLists->highActorHandles) {
        auto actorPtr = handle.get();
        auto* actor = actorPtr.get();
        if (!IsEligibleFollower(actor, player)) {
            continue;
        }

        const bool desiredSneak = GetDesiredSneakState(actor, player);
        ApplySneakState(actor, desiredSneak);
    }
}
