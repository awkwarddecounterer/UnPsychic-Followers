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
        bool hasPendingSneak = false;
        bool pendingSneak = false;
        std::chrono::steady_clock::time_point pendingSneakAt{};
        bool hasPendingWeaponDraw = false;
        bool pendingWeaponDraw = false;
        std::chrono::steady_clock::time_point pendingWeaponDrawAt{};
        bool stoppedForInvisibility = false;
        bool forcingSneak = false;
        std::string lastStatus;
        std::chrono::steady_clock::time_point mismatchSince{};
        bool mismatchReported = false;
        std::chrono::steady_clock::time_point cancelWindowStart{};
        int cancelCount = 0;
        std::chrono::steady_clock::time_point sneakMissingSince{};
        int sneakRetries = 0;
        bool initialized = false;
        std::chrono::steady_clock::time_point lastCheck{};
    };

    SneakManager() = default;

    void HandleCharacterUpdate(RE::Character* a_actor, float a_delta);
    void ReleaseFollower(RE::Character* a_actor);
    void LogStatus(RE::Character* a_actor, const std::string& a_status, bool a_stanceMismatch);
    void CountSneakCancel(RE::Character* a_actor);
    void RetrySneak(RE::Character* a_actor, bool a_missing);
    bool ShouldBlockWeaponDraw(RE::Character* a_actor, bool a_draw);

    static void CharacterUpdateHook(RE::Character* a_this, float a_delta);
    static void DrawWeaponMagicHandsHook(RE::Character* a_this, bool a_draw);

    static inline REL::Relocation<decltype(&CharacterUpdateHook)> _origUpdate;
    static inline REL::Relocation<decltype(&DrawWeaponMagicHandsHook)> _origDrawWeaponMagicHands;

    mutable std::mutex _mutex;
    std::unordered_map<RE::FormID, FollowerState> _states;
};
