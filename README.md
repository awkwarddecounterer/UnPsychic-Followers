# Follower Sneak Detection (SKSE / CommonLibSSE-NG)

Makes Skyrim followers **keep their current stance** (sneaking or standing) when the player toggles sneak while **undetected by the follower** (behind the follower, behind a wall, out of range, or hidden).

Built with **CommonLibSSE-NG** so a single compiled DLL targets **all SKSE-supported Skyrim versions** (SE 1.5.97, AE 1.6.x including **1.6.1179 GOG**, and VR) via **Address Library for SKSE Plugins**.

## Why SKSE instead of pure Papyrus/ESP?

Skyrim's engine hardcodes player-teammate sneak mirroring inside `SkyrimSE.exe` for any actor flagged with `IsPlayerTeammate()`. Pure Papyrus scripts and AI packages cannot cleanly intercept that without clearing the teammate flag (which breaks dialogue, trading, and command mode).

## Current Status & Honesty Note

This project was scaffolded on a machine without Visual Studio Build Tools, CMake, or Git installed, so the `.dll` has **not** yet been compiled or tested in-game.

The current implementation uses SKSE's main-thread task interface (`SKSE::GetTaskInterface()->AddTask`) plus `RequestDetectionLevel`, `HasLineOfSight`, view-cone, and distance checks, and enforces each follower's remembered stance via `actorState1.sneaking` + `NotifyAnimationGraph("SneakStart" / "SneakStop")`. This avoids relying on any unverified hardcoded engine offsets.

> **Testing note:** Because Skyrim's engine may briefly re-apply teammate sneak mirroring between polling ticks, if you see a quick twitch when crouching behind a follower, keep `fUpdateIntervalSeconds = 0.05` in the `.ini`. For zero-twitch suppression, the next refinement after verifying your build environment is hooking the teammate sneak-mirroring call site directly using verified Address Library IDs from your CommonLibSSE-NG toolchain.

## Requirements (for playing)

- **SKSE64** matching your game version (for `1.6.1179` GOG, use the GOG AE build of SKSE64)
- **Address Library for SKSE Plugins** (All-in-One)

## Requirements (for building)

1. **Visual Studio 2022** (or Build Tools) with **Desktop development with C++**
2. **CMake** 3.23+
3. **Git**
4. **vcpkg** with the `VCPKG_ROOT` environment variable set to your vcpkg directory

## Build Steps

From the `FollowerSneakDetection` folder in PowerShell:

```powershell
cmake -B build -S . -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" -DVCPKG_TARGET_TRIPLET=x64-windows
cmake --build build --config Release
```

## Installing in Mod Organizer 2

Create a new empty mod folder in MO2 (e.g., `Follower Sneak Detection`) with:

```text
SKSE/
  Plugins/
    FollowerSneakDetection.dll   (from build/Release/)
    FollowerSneakDetection.ini   (from Data/SKSE/Plugins/)
```

Enable it in MO2 and launch Skyrim 1.6.1179 via SKSE.

## Configuration

Edit `Data/SKSE/Plugins/FollowerSneakDetection.ini` to tune detection level, view cone angle, line of sight, distance, update interval, and debug logging.
