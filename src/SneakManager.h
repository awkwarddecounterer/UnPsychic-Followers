#pragma once

class SneakManager
{
public:
    static SneakManager* GetSingleton();

    void Reset();
    void Update();

    [[nodiscard]] bool CanFollowerDetectPlayer(RE::Actor* a_follower, RE::PlayerCharacter* a_player) const;
    [[nodiscard]] bool GetDesiredSneakState(RE::Actor* a_follower, RE::PlayerCharacter* a_player);

private:
    SneakManager() = default;

    void ApplySneakState(RE::Actor* a_follower, bool a_shouldSneak) const;

    mutable std::mutex _mutex;
    std::unordered_map<RE::FormID, bool> _knownPlayerSneakState;
};
