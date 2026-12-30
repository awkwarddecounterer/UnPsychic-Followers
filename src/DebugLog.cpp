#include "DebugLog.h"

#include "Settings.h"

#include <Windows.h>

namespace
{
    // Mirrors the V1 animations interface in Open Animation Replacer's public API.
    // The order of the virtual functions must not change.
    struct ReplacementAnimationInfo
    {
        RE::BSString animationPath{};
        RE::BSString projectName{};
        RE::BSString variantFilename{};
        RE::BSString subModName{};
        RE::BSString modName{};
    };

    class IAnimationsInterface
    {
    public:
        [[nodiscard]] virtual ReplacementAnimationInfo GetCurrentReplacementAnimationInfo(
            RE::hkbClipGenerator* a_clipGenerator) noexcept = 0;
        virtual void ClearConditionStateData(RE::hkbClipGenerator* a_clipGenerator) noexcept = 0;
        virtual void ClearConditionStateData(RE::TESObjectREFR* a_refr) noexcept = 0;
    };

    using RequestAnimationsAPI = IAnimationsInterface* (*)(std::uint8_t, const char*, REL::Version);

    IAnimationsInterface* g_oar = nullptr;

    struct Clip
    {
        RE::FormID actor = 0;
        std::string description;
    };

    std::mutex g_mutex;
    std::unordered_map<const RE::hkbClipGenerator*, Clip> g_clips;
    std::unordered_map<RE::FormID, bool> g_watched;

    // hkbCharacter is embedded in BShkbAnimationGraph at this offset (characterInstance).
    constexpr std::uintptr_t kCharacterOffset = 0xC0;

    [[nodiscard]] const char* Text(const char* a_text)
    {
        return a_text ? a_text : "";
    }

    [[nodiscard]] RE::Actor* GetActor(const RE::hkbContext& a_context)
    {
        if (!a_context.character) {
            return nullptr;
        }
        const auto* graph = reinterpret_cast<const RE::BShkbAnimationGraph*>(
            reinterpret_cast<std::uintptr_t>(a_context.character) - kCharacterOffset);
        auto* holder = graph->holder;
        return holder && holder->Is(RE::FormType::ActorCharacter) ? holder : nullptr;
    }

    [[nodiscard]] bool ShouldRecord(RE::Actor* a_actor)
    {
        if (a_actor->IsPlayerRef() || a_actor->IsPlayerTeammate()) {
            return true;
        }
        std::scoped_lock lock(g_mutex);
        return g_watched.contains(a_actor->GetFormID());
    }

    [[nodiscard]] std::string Describe(RE::hkbClipGenerator* a_clip)
    {
        std::string result = Text(a_clip->animationName.c_str());
        if (g_oar) {
            const auto info = g_oar->GetCurrentReplacementAnimationInfo(a_clip);
            const std::string path = Text(info.animationPath.c_str());
            if (!path.empty()) {
                result += " [OAR mod='";
                result += Text(info.modName.c_str());
                result += "' submod='";
                result += Text(info.subModName.c_str());
                result += "' file='" + path + "'";
                const std::string variant = Text(info.variantFilename.c_str());
                if (!variant.empty()) {
                    result += " variant='" + variant + "'";
                }
                result += "]";
            }
        }
        return result;
    }

    struct ClipHooks
    {
        static void Activate(RE::hkbClipGenerator* a_this, const RE::hkbContext& a_context)
        {
            _activate(a_this, a_context);  // runs OAR's hook first, so it has picked a replacement

            auto* actor = GetActor(a_context);
            if (!actor || !ShouldRecord(actor)) {
                return;
            }

            const auto formID = actor->GetFormID();
            const auto description = Describe(a_this);
            {
                std::scoped_lock lock(g_mutex);
                g_clips[a_this] = Clip{ formID, description };
            }
            if (Settings::GetSingleton()->debugLogging) {
                logger::info("[CLIP] start {:08X} {}", formID, description);
            }
        }

        static void Deactivate(RE::hkbClipGenerator* a_this, const RE::hkbContext& a_context)
        {
            {
                std::scoped_lock lock(g_mutex);
                g_clips.erase(a_this);
            }
            _deactivate(a_this, a_context);
        }

        static inline REL::Relocation<decltype(&Activate)> _activate;
        static inline REL::Relocation<decltype(&Deactivate)> _deactivate;
    };

    void ConnectToOAR()
    {
        const auto module = GetModuleHandleW(L"OpenAnimationReplacer.dll");
        if (!module) {
            logger::info("Open Animation Replacer: not loaded.");
            return;
        }

        const auto request = reinterpret_cast<RequestAnimationsAPI>(
            GetProcAddress(module, "RequestPluginAPI_Animations"));
        if (request) {
            const auto* plugin = SKSE::PluginDeclaration::GetSingleton();
            g_oar = request(0, plugin->GetName().data(), plugin->GetVersion());
        }
        logger::info("Open Animation Replacer: loaded, API {}.", g_oar ? "connected" : "unavailable");
    }
}

void DebugLog::Install()
{
    logger::info(
        "Game version {} ({}).",
        REL::Module::get().version().string(),
        REL::Module::IsVR() ? "VR" : REL::Module::IsAE() ? "AE" : "SE");

    ConnectToOAR();

    // Only hook when asked to, so normal play is unaffected. Changing
    // bDebugLogging therefore needs a game restart to record animations.
    if (!Settings::GetSingleton()->debugLogging) {
        logger::info("Debug logging is off: animation clips are not recorded.");
        return;
    }

    REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_hkbClipGenerator[0] };
    ClipHooks::_activate = vtbl.write_vfunc(0x04, ClipHooks::Activate);
    ClipHooks::_deactivate = vtbl.write_vfunc(0x07, ClipHooks::Deactivate);
    logger::info("Installed animation clip hooks.");
}

void DebugLog::Watch(RE::FormID a_formID)
{
    std::scoped_lock lock(g_mutex);
    g_watched[a_formID] = true;
}

void DebugLog::Clear()
{
    std::scoped_lock lock(g_mutex);
    g_clips.clear();
    g_watched.clear();
}

std::string DebugLog::ActiveClips(RE::FormID a_formID)
{
    std::string result;
    std::scoped_lock lock(g_mutex);
    for (const auto& [generator, clip] : g_clips) {
        if (clip.actor == a_formID) {
            if (!result.empty()) {
                result += " | ";
            }
            result += clip.description;
        }
    }
    return result.empty() ? "(none recorded)" : result;
}
