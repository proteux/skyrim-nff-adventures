#include "Version.h"
#include "game/ActivateSink.h"
#include "game/Depart.h"
#include "game/GearTrace.h"
#include "game/KeepGear.h"
#include "game/Nff.h"
#include "game/Papyrus.h"
#include "game/Park.h"
#include "game/Rewards.h"
#include "game/Task.h"
#include "mission/Engine.h"
#include "mission/Serialize.h"
#include "mutation/Apply.h"
#include "mutation/BeastForm.h"
#include "mutation/CatalogData.h"
#include "mutation/Cures.h"
#include "mutation/OverlayApply.h"
#include "mutation/SoftDeps.h"
#include "mutation/UserMutations.h"
#include "portrait/Settings.h"
#include "portrait/Portrait.h"
#include "ui/Board.h"

namespace {
    constexpr RE::FormID kHoldMarkerLocalId = 0x831;
    constexpr RE::FormID kHaulChestLocalId = 0x849;
    constexpr RE::FormID kDepartTravelLocalId = 0x880;
    constexpr RE::FormID kDepartQuestLocalId = 0x881;
    constexpr const char* kEsp = "NFFAdventures.esp";

    void InitLogging() {
        auto dir = SKSE::log::log_directory();
        if (!dir) {
            return;
        }
        try {
#ifdef NFFADVENTURES_DEBUG
            constexpr auto level = spdlog::level::debug;
#else
            constexpr auto level = spdlog::level::info;
#endif
            auto path = *dir / "NFFAdventures.log";
            // Keep the last session's: a bad save shows up in the next one.
            std::error_code ec;
            std::filesystem::rename(path, *dir / "NFFAdventures.1.log", ec);
            auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path.string(), true);
            auto log = std::make_shared<spdlog::logger>("global", std::move(sink));
            log->set_level(level);
            log->flush_on(spdlog::level::info);
            log->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v");
            spdlog::set_default_logger(std::move(log));
        } catch (...) {
        }
    }

    void ResolveHoldMarker() {
        auto* data = RE::TESDataHandler::GetSingleton();
        auto* marker = data ? data->LookupForm<RE::TESObjectREFR>(kHoldMarkerLocalId, kEsp) : nullptr;
        if (!marker) {
            logger::warn("Hold marker {:06X} not found in {}", kHoldMarkerLocalId, kEsp);
            return;
        }
        nffa::game::SetHoldMarker(marker);
    }

    void ResolveHaulChest() {
        auto* data = RE::TESDataHandler::GetSingleton();
        auto* chest = data ? data->LookupForm<RE::TESObjectREFR>(kHaulChestLocalId, kEsp) : nullptr;
        if (!chest) {
            logger::warn("Haul chest {:06X} not found in {}", kHaulChestLocalId, kEsp);
            return;
        }
        nffa::game::SetHaulChest(chest);
    }

    void ResolveDepartTravel() {
        auto* data = RE::TESDataHandler::GetSingleton();
        auto* pack = data ? data->LookupForm<RE::TESPackage>(kDepartTravelLocalId, kEsp) : nullptr;
        if (!pack) {
            logger::warn("Depart travel package {:06X} not found in {}", kDepartTravelLocalId, kEsp);
            return;
        }
        nffa::game::SetDepartTravelPackage(pack);
    }

    void ResolveDepartQuest() {
        auto* data = RE::TESDataHandler::GetSingleton();
        auto* quest = data ? data->LookupForm<RE::TESQuest>(kDepartQuestLocalId, kEsp) : nullptr;
        if (!quest) {
            logger::warn("Depart quest {:06X} not found in {}", kDepartQuestLocalId, kEsp);
            return;
        }
        nffa::game::SetDepartQuest(quest);
        if (!quest->IsRunning()) {
            quest->Start();
        }
    }

    void OnDataLoaded() {
        nffa::mutation::NoteArchivesMounted();
        nffa::game::RegisterActivateSink();
        nffa::game::InitGearTrace();
        nffa::mutation::RegisterBeastFormSink();
        nffa::ui::InitMagelight();
        nffa::portrait::Init();
        nffa::mutation::ProbeSoftDeps();
        nffa::mutation::LogSoftDeps();
        nffa::mutation::InitAppearanceApis();
        ResolveHoldMarker();
        ResolveHaulChest();
        ResolveDepartTravel();
        ResolveDepartQuest();
        nffa::game::RebuildGearLootPool();
        nffa::game::RebuildSpellLearnPool();
        nffa::mission::Engine::Get().RefreshOffers(true);
        logger::info("NFF Adventures {} data loaded (NFF {})", nffa::kVersion,
            nffa::game::NffPresent() ? "yes" : "no");
    }

    void OnMessage(SKSE::MessagingInterface::Message* msg) {
        switch (msg->type) {
        case SKSE::MessagingInterface::kDataLoaded:
            try {
                OnDataLoaded();
            } catch (const std::exception& e) {
                logger::error("kDataLoaded failed: {}", e.what());
            } catch (...) {
                logger::error("kDataLoaded failed (unknown exception)");
            }
            break;
        case SKSE::MessagingInterface::kPostPostLoad:
            nffa::portrait::InitBodyApis();
            nffa::mutation::InitAppearanceApis();
            // Re-log after Override probe (often not ready at kDataLoaded).
            nffa::mutation::LogSoftDeps();
            break;
        case SKSE::MessagingInterface::kSaveGame:
            nffa::portrait::OnSaveGame();
            nffa::game::RunOnGame([] { nffa::game::GearTraceAudit("game saved"); });
            break;
        case SKSE::MessagingInterface::kPostLoadGame:
            nffa::game::GearTraceAudit("save loaded");
            nffa::mission::Engine::Get().ReconcileAfterLoad();
            nffa::portrait::OnLoadGame();
            break;
        case SKSE::MessagingInterface::kPreLoadGame:
            nffa::game::GearTraceBeforeLoad();
            nffa::mutation::SuspendAppearanceWrites();
            nffa::portrait::OnLoadGame();
            break;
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
    logger::info("NFF Adventures {} starting, runtime {}", nffa::kVersion, REL::Module::get().version().string("."));
    SKSE::InitInfo init;
    init.log = false;  // or it replaces our log with its own, which drops [debug] lines
    init.trampoline = true;
    init.trampolineSize = nffa::game::kKeepGearTrampoline;
    SKSE::Init(skse, init);
    nffa::game::InstallKeepGear();
    {
        const auto path = nffa::portrait::GameDir() / "Data" / "SKSE" / "Plugins" / "NFFAdventures" / "mutations.json";
        std::string err;
        if (nffa::mutation::LoadMutationCatalogFile(path, &err)) {
            logger::info("Loaded mutation catalog ({} entries) from {}", nffa::mutation::MutationCatalog().size(),
                path.string());
        } else {
            nffa::mutation::LoadEmbeddedMutationCatalog();
            logger::warn("mutations.json unavailable ({}) — using embedded catalog ({} entries)", err,
                nffa::mutation::MutationCatalog().size());
        }
        logger::info("Cures: {} items", nffa::mutation::CureCatalog().size());
        for (const auto& w : nffa::mutation::CureWarnings()) {
            logger::warn("mutations.json: skipped in {}", w);
        }
        const auto& user = nffa::mutation::LoadUserMutationsFile(path.parent_path() / "mutations.user.json");
        if (!user.error.empty()) {
            logger::warn("mutations.user.json ignored: {}", user.error);
        } else if (user.present) {
            logger::info("mutations.user.json: {} off, {} with other odds", user.off.size(), user.changed.size());
            for (const auto& id : user.off) {
                logger::info("mutations.user.json: {} is off", id);
            }
        }
        for (const auto& w : user.warnings) {
            logger::warn("mutations.user.json: skipped a row: {}", w);
        }
    }
    nffa::mission::Engine::Get().ReloadScoring();
    nffa::mission::RegisterSerialization();
    if (!SKSE::GetPapyrusInterface()->Register(nffa::game::RegisterPapyrus)) {
        logger::error("Papyrus Register failed");
        return false;
    }
    if (!SKSE::GetMessagingInterface()->RegisterListener(OnMessage)) {
        logger::error("Messaging RegisterListener failed");
        return false;
    }
    return true;
}
