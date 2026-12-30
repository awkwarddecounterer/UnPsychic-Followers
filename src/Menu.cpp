#include "Menu.h"

#include "SKSEMenuFramework.h"
#include "Settings.h"

void Menu::Register()
{
    if (!SKSEMenuFramework::IsInstalled()) {
        logger::info("SKSE Menu Framework is not installed; skipping menu registration.");
        return;
    }

    SKSEMenuFramework::SetSection("UnPsychic Followers");
    SKSEMenuFramework::AddSectionItem("Settings", Render);
    logger::info("Registered SKSE Menu Framework menu: UnPsychic Followers.");
}

void __stdcall Menu::Render()
{
    auto* settings = Settings::GetSingleton();
    bool changed = false;

    changed |= ImGuiMCP::Checkbox("Enable Mod", &settings->enabled);

    const bool disableRest = !settings->enabled;
    ImGuiMCP::BeginDisabled(disableRest);

    changed |= ImGuiMCP::Checkbox("Followers must see you to copy sneaking", &settings->syncSneak);
    changed |= ImGuiMCP::Checkbox("Followers must see you to draw or sheathe", &settings->syncWeaponDraw);
    changed |= ImGuiMCP::Checkbox("Followers won't copy you while invisible", &settings->respectInvisibility);
    changed |= ImGuiMCP::Checkbox(
        "Followers don't look at you while invisible (disable headtracking)",
        &settings->disableHeadtrackingWhenInvisible);
    changed |= ImGuiMCP::Checkbox(
        "Followers stay put while you're invisible",
        &settings->stopFollowingWhenInvisible);

    changed |= ImGuiMCP::Checkbox("Delay follower reactions", &settings->enableReactionDelay);
    ImGuiMCP::SameLine();
    float delay = settings->reactionDelaySeconds;
    if (ImGuiMCP::SliderFloat("##DelayFollowerMovementSlider", &delay, 0.0f, 2.0f, "%.2f s")) {
        // Snap dragged slider values to 0.1s increments.
        settings->reactionDelaySeconds = std::clamp(std::round(delay * 10.0f) * 0.1f, 0.0f, 2.0f);
        changed = true;
    }

    ImGuiMCP::EndDisabled();

    if (changed) {
        settings->Save();
    }
}
