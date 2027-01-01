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
    bool personalityDelay = false;
    bool syncOnCombat = true;
    bool debugLogging = false;

    std::int32_t minDetectionLevel = 1;
    float maxViewAngleDegrees = 180.0f;
    float maxDetectionDistance = 1200.0f;
    float reactionDelaySeconds = 0.5f;
    float confidenceStrength = 1.0f;  // draw/sheathe, 0..1
    float moralityStrength = 1.0f;    // sneak/stand, 0..1
    float updateIntervalSeconds = 0.05f;

private:
    Settings() = default;
};
