#include "Capture.h"
#include "Input.h"
#include "PortraitVersion.h"
#include "Settings.h"

namespace {
    void InitLogging() {
        auto dir = SKSE::log::log_directory();
        if (!dir) {
            return;
        }
        try {
            auto path = *dir / "NFFAdventuresPortrait.log";
            auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path.string(), true);
            auto log = std::make_shared<spdlog::logger>("global", std::move(sink));
            log->set_level(spdlog::level::info);
            log->flush_on(spdlog::level::info);
            log->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v");
            spdlog::set_default_logger(std::move(log));
        } catch (...) {
            // A Documents path the ANSI code page can't hold: run without a log rather than not at all.
        }
    }

    void OnMessage(SKSE::MessagingInterface::Message* msg) {
        if (msg->type != SKSE::MessagingInterface::kDataLoaded) {
            return;
        }
        nffa_portrait::Settings::Get().Load();
        nffa_portrait::Capture::Get().InstallHook();
        nffa_portrait::InputSink::Get().Register();
    }
}

SKSEPluginLoad(const SKSE::LoadInterface* skse) {
    InitLogging();
    logger::info("NFF Adventures portrait capture {} starting", nffa_portrait::kVersion);
    SKSE::Init(skse);
    if (!SKSE::GetMessagingInterface()->RegisterListener(OnMessage)) {
        logger::error("Could not register for SKSE messages");
        return false;
    }
    return true;
}
