# UnPsychic Followers (SKSE / CommonLibSSE-NG)

Makes Skyrim followers **keep their current sneak/stand stance and sheathe/unsheathe weapon state** until they actually see the player (respecting view cone, line of sight, distance, and invisibility from any source).

Built with **CommonLibSSE-NG** so a single compiled DLL works across **all SKSE-supported Skyrim versions** (SE 1.5.97, AE 1.6.x including **1.6.1179 GOG**, and VR) via **Address Library for SKSE Plugins**.

## Features

- **Followers must see you to copy sneaking** — via `Character::Update` vtable hook (`0x0AD`), keeping sneaking followers crouched (`forceSneak`) and standing followers standing (`ScopedTeammateSuppress` only during `Character::Update`).
- **Followers must see you to draw or sheathe** — via `DrawWeaponMagicHands` vtable hook (`0x0A6`), blocking psychic weapon draw/sheathe calls while undetected and syncing as soon as the follower sees you.
- **Invisibility Support** — treats the player as undetected while `kInvisibility > 0` from any source (spells, potions, perks, powers, enchantments, scripts).
- **SKSE Menu Framework (SMF) Menu** — optional in-game settings panel under **UnPsychic Followers → Settings** with 8 persistent toggles and 3 sliders:
  1. `Enable Mod`
  2. `Followers must see you to copy sneaking`
  3. `Followers must see you to draw or sheathe`
  4. `Followers won't copy you while invisible`
  5. `Followers don't look at you while invisible (disable headtracking)`
  6. `Followers stay put while you're invisible`
  7. `Delay follower reactions` (slider: 0.0 to 2.0 seconds)
  8. `Followers react according to their personality` (sliders: `Confidence strength` for drawing, `Morality strength` for sneaking)

## Reporting a bug

Set `bDebugLogging = true` in `UnPsychicFollowers.ini`, start the game, reproduce the problem, then attach `Documents/My Games/Skyrim Special Edition/SKSE/UnPsychicFollowers.log`. Turn it off afterwards, as the log grows quickly.

## Requirements

- **SKSE64** matching your game version
- **Address Library for SKSE Plugins** (All-in-One)
- **SKSE Menu Framework** *(optional, for the in-game settings menu)*

## Installing in Mod Organizer 2

Create a mod folder in MO2 (e.g., `UnPsychic Followers`) containing:

```text
SKSE/
  Plugins/
    UnPsychicFollowers.dll
    UnPsychicFollowers.ini
```

*(Note: remove the older `FollowerSneakDetection.dll` / `.ini` when upgrading to v2.0.0.)*

## Building

Builds automatically via GitHub Actions (`.github/workflows/build.yml`) with a release-only vcpkg triplet and binary cache. To build locally:

```powershell
cmake -S . -B build -A x64 -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" -DVCPKG_OVERLAY_TRIPLETS="$PWD/triplets" -DVCPKG_TARGET_TRIPLET=x64-windows-static-md-rel
cmake --build build --config Release
```
