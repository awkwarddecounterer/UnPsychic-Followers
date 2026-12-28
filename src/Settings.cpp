#include "Settings.h"

namespace
{
    constexpr auto kIniPath = "Data/SKSE/Plugins/UnPsychicFollowers.ini";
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
    disableHeadtrackingWhenInvisible =
        ini.GetBoolValue("Detection", "bDisableHeadtrackingWhenInvisible", disableHeadtrackingWhenInvisible);
    stopFollowingWhenInvisible =
        ini.GetBoolValue("Detection", "bStopFollowingWhenInvisible", stopFollowingWhenInvisible);
    enableReactionDelay = ini.GetBoolValue("General", "bEnableReactionDelay", enableReactionDelay);
    reactionDelaySeconds = static_cast<float>(
        std::clamp(ini.GetDoubleValue("General", "fReactionDelaySeconds", reactionDelaySeconds), 0.0, 2.0));
    maxViewAngleDegrees = static_cast<float>(
        std::clamp(ini.GetDoubleValue("Detection", "fMaxViewAngleDegrees", maxViewAngleDegrees), 10.0, 360.0));
    maxDetectionDistance = static_cast<float>(
        std::max(100.0, ini.GetDoubleValue("Detection", "fMaxDetectionDistance", maxDetectionDistance)));
    syncOnCombat = ini.GetBoolValue("Detection", "bSyncOnCombat", syncOnCombat);

    logger::info(
        "Loaded settings: enabled={}, syncSneak={}, syncWeaponDraw={}, respectInvisibility={}, useEngineDetection={}, minDetectionLevel={}, requireLOS={}, requireViewCone={}, maxViewAngle={}, maxDist={}, interval={}, debug={}",
        enabled,
        syncSneak,
        syncWeaponDraw,
        respectInvisibility,
        useEngineDetection,
        minDetectionLevel,
        requireLineOfSight,
        requireViewCone,
        maxViewAngleDegrees,
        maxDetectionDistance,
        updateIntervalSeconds,
        debugLogging);
}

void Settings::Save() const
{
    CSimpleIniA ini;
    ini.SetUnicode();

    // Preserve existing comments/keys when the file already exists.
    ini.LoadFile(kIniPath);

    ini.SetBoolValue("General", "bEnabled", enabled);
    ini.SetBoolValue("General", "bSyncSneak", syncSneak);
    ini.SetBoolValue("General", "bSyncWeaponDraw", syncWeaponDraw);
    ini.SetBoolValue("General", "bEnableReactionDelay", enableReactionDelay);
    ini.SetDoubleValue("General", "fReactionDelaySeconds", reactionDelaySeconds);
    ini.SetBoolValue("General", "bDebugLogging", debugLogging);
    ini.SetDoubleValue("General", "fUpdateIntervalSeconds", updateIntervalSeconds);

    ini.SetBoolValue("Detection", "bUseEngineDetection", useEngineDetection);
    ini.SetLongValue("Detection", "iMinDetectionLevel", minDetectionLevel);
    ini.SetBoolValue("Detection", "bRequireLineOfSight", requireLineOfSight);
    ini.SetBoolValue("Detection", "bRequireViewCone", requireViewCone);
    ini.SetBoolValue("Detection", "bRespectInvisibility", respectInvisibility);
    ini.SetBoolValue("Detection", "bDisableHeadtrackingWhenInvisible", disableHeadtrackingWhenInvisible);
    ini.SetBoolValue("Detection", "bStopFollowingWhenInvisible", stopFollowingWhenInvisible);
    ini.SetDoubleValue("Detection", "fMaxViewAngleDegrees", maxViewAngleDegrees);
    ini.SetDoubleValue("Detection", "fMaxDetectionDistance", maxDetectionDistance);
    ini.SetBoolValue("Detection", "bSyncOnCombat", syncOnCombat);

    std::filesystem::create_directories(std::filesystem::path(kIniPath).parent_path());
    if (ini.SaveFile(kIniPath) < 0) {
        logger::error("Failed to save settings to '{}'.", kIniPath);
    }
}
