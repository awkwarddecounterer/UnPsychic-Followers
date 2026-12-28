#include "Settings.h"

namespace
{
    constexpr auto kIniPath = "Data/SKSE/Plugins/FollowerSneakDetection.ini";
}

Settings* Settings::GetSingleton()
{
    static Settings singleton;
    return &singleton;
}

void Settings::Load()
{
    CSimpleIniA ini;
    ini.SetUnicode();

    const SI_Error rc = ini.LoadFile(kIniPath);
    if (rc < 0) {
        logger::warn("Could not load '{}', using default settings.", kIniPath);
        return;
    }

    enabled = ini.GetBoolValue("General", "bEnabled", enabled);
    syncSneak = ini.GetBoolValue("General", "bSyncSneak", syncSneak);
    syncWeaponDraw = ini.GetBoolValue("General", "bSyncWeaponDraw", syncWeaponDraw);
    debugLogging = ini.GetBoolValue("General", "bDebugLogging", debugLogging);
    updateIntervalSeconds = static_cast<float>(
        std::clamp(ini.GetDoubleValue("General", "fUpdateIntervalSeconds", updateIntervalSeconds), 0.05, 2.0));

    useEngineDetection = ini.GetBoolValue("Detection", "bUseEngineDetection", useEngineDetection);
    minDetectionLevel = static_cast<std::int32_t>(
        ini.GetLongValue("Detection", "iMinDetectionLevel", minDetectionLevel));
    requireLineOfSight = ini.GetBoolValue("Detection", "bRequireLineOfSight", requireLineOfSight);
    requireViewCone = ini.GetBoolValue("Detection", "bRequireViewCone", requireViewCone);
    respectInvisibility = ini.GetBoolValue("Detection", "bRespectInvisibility", respectInvisibility);
    maxViewAngleDegrees = static_cast<float>(
        std::clamp(ini.GetDoubleValue("Detection", "fMaxViewAngleDegrees", maxViewAngleDegrees), 10.0, 360.0));
    maxDetectionDistance = static_cast<float>(
        std::max(100.0, ini.GetDoubleValue("Detection", "fMaxDetectionDistance", maxDetectionDistance)));
    syncOnCombat = ini.GetBoolValue("Detection", "bSyncOnCombat", syncOnCombat);

    logger::info(
        "Loaded settings: enabled={}, useEngineDetection={}, minDetectionLevel={}, requireLOS={}, requireViewCone={}, maxViewAngle={}, maxDist={}, interval={}, debug={}",
        enabled,
        useEngineDetection,
        minDetectionLevel,
        requireLineOfSight,
        requireViewCone,
        maxViewAngleDegrees,
        maxDetectionDistance,
        updateIntervalSeconds,
        debugLogging);
}
