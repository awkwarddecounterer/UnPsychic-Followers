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
    changed |= ImGuiMCP::Checkbox("Enable Sneak/Standing UnPsychicization", &settings->syncSneak);
    changed |= ImGuiMCP::Checkbox("Enable Sheathe/Unsheathe UnPsychicization", &settings->syncWeaponDraw);
    changed |= ImGuiMCP::Checkbox("Enable UnPsychicization when invisible", &settings->respectInvisibility);

    if (changed) {
        settings->Save();
    }
}
