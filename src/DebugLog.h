#pragma once

// Diagnostics for bug reports: environment info and which animation clips
// (including Open Animation Replacer replacements) the player and followers play.
namespace DebugLog
{
    // Call at kDataLoaded: logs the environment, connects to OAR, hooks clips.
    void Install();

    // Keep recording this actor even while its teammate flag is temporarily hidden.
    void Watch(RE::FormID a_formID);

    // Forget recorded clips (load / new game).
    void Clear();

    // Animation clips currently active on this actor.
    [[nodiscard]] std::string ActiveClips(RE::FormID a_formID);
}
