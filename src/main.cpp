#include "PCH.h"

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

        *path /= "FollowerSneakDetection.log"sv;
        auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(), true);
        auto log = std::make_shared<spdlog::logger>("global log"s, std::move(sink));

        log->set_level(spdlog::level::info);
        log->flush_on(spdlog::level::info);

        spdlog::set_default_logger(std::move(log));
        spdlog::set_pattern("[%H:%M:%S.%e] [%l] %v"s);
    }

    // Lightweight periodic task queued on SKSE's main-thread task interface so
    // SneakManager::Update runs safely on the game thread without fragile
    // version-specific hardcoded offsets.
    class UpdateLoop
    {
    public:
        static void Start()
        {
            if (_running.exchange(true)) {
                return;
            }

            std::thread([]() {
                while (_running.load()) {
                    const float interval = Settings::GetSingleton()->updateIntervalSeconds;
                    const auto sleepMs = static_cast<std::int64_t>(std::max(50.0f, interval * 1000.0f));
                    std::this_thread::sleep_for(std::chrono::milliseconds(sleepMs));

                    if (!_inGame.load()) {
                        continue;
                    }

                    if (auto* tasks = SKSE::GetTaskInterface()) {
                        tasks->AddTask([]() {
                            if (_inGame.load()) {
                                SneakManager::GetSingleton()->Update();
                            }
                        });
                    }
                }
            }).detach();
        }

        static void SetInGame(bool a_inGame) { _inGame.store(a_inGame); }

    private:
        static inline std::atomic_bool _running{ false };
        static inline std::atomic_bool _inGame{ false };
    };

    void OnSKSEMessage(SKSE::MessagingInterface::Message* a_msg)
    {
        if (!a_msg) {
            return;
        }

        switch (a_msg->type) {
        case SKSE::MessagingInterface::kDataLoaded:
            Settings::GetSingleton()->Load();
            UpdateLoop::Start();
            logger::info("kDataLoaded: update loop started.");
            break;
        case SKSE::MessagingInterface::kPreLoadGame:
            UpdateLoop::SetInGame(false);
            SneakManager::GetSingleton()->Reset();
            logger::info("kPreLoadGame: reset state.");
            break;
        case SKSE::MessagingInterface::kNewGame:
            SneakManager::GetSingleton()->Reset();
            UpdateLoop::SetInGame(true);
            logger::info("kNewGame: enabled update loop.");
            break;
        case SKSE::MessagingInterface::kPostLoadGame:
            UpdateLoop::SetInGame(true);
            logger::info("kPostLoadGame: enabled update loop.");
            break;
        default:
            break;
        }
    }
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
    InitializeLogging();
    logger::info("FollowerSneakDetection v1.0.0 loading...");

    SKSE::Init(a_skse);

    if (const auto* messaging = SKSE::GetMessagingInterface()) {
        messaging->RegisterListener(OnSKSEMessage);
    } else {
        logger::error("Failed to acquire SKSE messaging interface.");
        return false;
    }

    return true;
}
