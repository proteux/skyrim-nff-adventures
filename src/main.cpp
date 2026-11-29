#include "Version.h"
#include "game/ActivateSink.h"
#include "game/Nff.h"
#include "game/Papyrus.h"
#include "mission/Engine.h"
#include "mission/Serialize.h"
#include "portrait/Portrait.h"
#include "ui/Board.h"

namespace {
    void InitLogging() {
        auto dir = SKSE::log::log_directory();
        if (!dir) {
            return;
        }
        try {
            auto path = *dir / "NFFAdventures.log";
            auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path.string(), true);
            auto log = std::make_shared<spdlog::logger>("global", std::move(sink));
            log->set_level(spdlog::level::info);
            log->flush_on(spdlog::level::info);
            log->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v");
            spdlog::set_default_logger(std::move(log));
        } catch (...) {
        }
    }

    void OnMessage(SKSE::MessagingInterface::Message* msg) {
        switch (msg->type) {
        case SKSE::MessagingInterface::kDataLoaded:
            nffa::game::RegisterActivateSink();
            nffa::ui::InitMagelight();
            nffa::portrait::Init();
            nffa::mission::Engine::Get().RefreshOffers(true);
            logger::info("NFF Adventures {} data loaded (NFF {})", nffa::kVersion,
                nffa::game::NffPresent() ? "yes" : "no");
            break;
        case SKSE::MessagingInterface::kPostPostLoad:
            nffa::portrait::InitBodyApis();
            break;
        case SKSE::MessagingInterface::kSaveGame:
            nffa::portrait::OnSaveGame();
            break;
        case SKSE::MessagingInterface::kPreLoadGame:
        case SKSE::MessagingInterface::kNewGame:
            nffa::portrait::OnLoadGame();
            break;
        default:
            break;
        }
    }
}

SKSEPluginLoad(const SKSE::LoadInterface* skse) {
    InitLogging();
    logger::info("NFF Adventures {} starting", nffa::kVersion);
    SKSE::Init(skse);
    nffa::mission::RegisterSerialization();
    SKSE::GetPapyrusInterface()->Register(nffa::game::RegisterPapyrus);
    SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
    return true;
}
