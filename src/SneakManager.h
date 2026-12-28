#pragma once

class SneakManager
{
public:
    static SneakManager* GetSingleton();

    static void InstallHooks();

    void Reset();

    [[nodiscard]] bool CanFollowerDetectPlayer(RE::Actor* a_follower, RE::PlayerCharacter* a_player) const;

private:
    struct FollowerState
    {
        bool desiredSneak = false;
        bool lastAppliedSneak = false;
        bool desiredWeaponDrawn = false;
        bool lastAppliedWeaponDrawn = false;
        bool initialized = false;
        std::chrono::steady_clock::time_point lastCheck{};
    };

    SneakManager() = default;

    void HandleCharacterUpdate(RE::Character* a_actor, float a_delta);
    static void CharacterUpdateHook(RE::Character* a_this, float a_delta);

    static inline REL::Relocation<decltype(&CharacterUpdateHook)> _origUpdate;

    mutable std::mutex _mutex;
    std::unordered_map<RE::FormID, FollowerState> _states;
};
