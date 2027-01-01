#include "PCH.h"

#include "DebugLog.h"
#include "Menu.h"
#include "Settings.h"
#include "SneakManager.h"

namespace
{
    void InitializeLogging()
    {
        auto path = logger::log_directory();
        if (!path) {
            return;
        }

        *path /= "UnPsychicFollowers.log"sv;
        auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(), true);
        auto log = std::make_shared<spdlog::logger>("global log"s, std::move(sink));

        log->set_level(spdlog::level::info);
        log->flush_on(spdlog::level::info);

        spdlog::set_default_logger(std::move(log));
        spdlog::set_pattern("[%H:%M:%S.%e] [%l] %v"s);
    }

    void OnSKSEMessage(SKSE::MessagingInterface::Message* a_msg)
    {
        if (!a_msg) {
            return;
        }

        switch (a_msg->type) {
        case SKSE::MessagingInterface::kDataLoaded:
            Settings::GetSingleton()->Load();
            SneakManager::InstallHooks();
            DebugLog::Install();
            Menu::Register();
            logger::info("kDataLoaded: settings loaded, hooks installed, menu registered.");
            break;
        case SKSE::MessagingInterface::kPreLoadGame:
        case SKSE::MessagingInterface::kNewGame:
            SneakManager::GetSingleton()->Reset();
            DebugLog::Clear();
            logger::info(
                "===== {}: state reset =====",
                a_msg->type == SKSE::MessagingInterface::kNewGame ? "NEW GAME" : "LOADING SAVE");
            break;
        default:
            break;
        }
    }
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
    InitializeLogging();
    logger::info("UnPsychic Followers v2.3.9 loading...");

    SKSE::Init(a_skse);

    if (const auto* messaging = SKSE::GetMessagingInterface()) {
        messaging->RegisterListener(OnSKSEMessage);
    } else {
        logger::error("Failed to acquire SKSE messaging interface.");
        return false;
    }

    return true;
}
