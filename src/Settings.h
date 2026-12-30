#pragma once

class Settings
{
public:
    static Settings* GetSingleton();

    void Load();
    void Save() const;

    // Writes every setting to the log, skipping repeats. Logged even without debug logging.
    void Log(const char* a_reason) const;

    bool enabled = true;
    bool syncSneak = true;
    bool syncWeaponDraw = true;
    bool useEngineDetection = false;
    bool requireLineOfSight = true;
    bool requireViewCone = true;
    bool respectInvisibility = true;
    bool disableHeadtrackingWhenInvisible = true;
    bool stopFollowingWhenInvisible = true;
    bool enableReactionDelay = true;
    bool syncOnCombat = true;
    bool debugLogging = false;

    std::int32_t minDetectionLevel = 1;
    float maxViewAngleDegrees = 180.0f;
    float maxDetectionDistance = 1200.0f;
    float reactionDelaySeconds = 0.35f;
    float updateIntervalSeconds = 0.05f;

private:
    Settings() = default;
};
