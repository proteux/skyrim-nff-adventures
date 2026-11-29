#include "ui/Board.h"

#include "Debug.h"
#include "Version.h"
#include "game/Nff.h"
#include "game/TutorialNotify.h"
#include "mission/Catalog.h"
#include "mission/Engine.h"
#include "mission/Score.h"
#include "portrait/Portrait.h"

#include "magelight/MagelightUI_Mod.h"

namespace nffa::ui {
    namespace {
        MAGELIGHT_API::MagelightMod g_mod;
        MAGELIGHT_API::ViewId g_view = 0;

        std::string PagePath() {
            wchar_t buf[MAX_PATH]{};
            GetModuleFileNameW(nullptr, buf, MAX_PATH);
            auto p = std::filesystem::path(buf).parent_path() / L"Data" / L"Magelight" / L"NFFAdventures" / L"views" /
                     L"board" / L"index.html";
            const auto u = p.u8string();
            return std::string(reinterpret_cast<const char*>(u.data()), u.size());
        }

        nlohmann::json RosterJson() {
            nlohmann::json arr = nlohmann::json::array();
            auto& eng = mission::Engine::Get();
            for (auto* actor : game::EnumerateStoredFollowers()) {
                if (!actor) {
                    continue;
                }
                const auto id = actor->GetFormID();
                std::string status = "Available";
                if (eng.HasUnclaimedLoot(id)) {
                    status = "HasLoot";
                } else if (eng.IsInjured(id)) {
                    status = "Injured";
                } else if (game::IsInPlayerParty(actor) || game::IsOnLotdDig(actor)) {
                    status = "Busy";
                } else {
                    for (const auto& m : eng.Active()) {
                        if (!m.completed) {
                            for (auto mid : m.memberFormIds) {
                                if (mid == id) {
                                    status = "OnMission";
                                }
                            }
                        }
                    }
                }
                const auto power = mission::ScoreMember(actor, mission::Family::Combat, game::NormalOutfitChest(actor));
                const char* name = actor->GetDisplayFullName();
                arr.push_back({ { "formId", id }, { "formIdHex", std::format("{:08x}", id) }, { "name", name ? name : "" },
                    { "level", actor->GetLevel() }, { "gearScore", power.gear }, { "skillScore", power.skills },
                    { "status", status }, { "injuryHours", eng.InjuryRemainingHours(id) },
                    { "isGuildMaster", eng.GuildMasterId() == id },
                    { "canCapture", portrait::CanCaptureNearPlayer(actor) } });
            }
            return arr;
        }

        nlohmann::json FullState() {
            auto& eng = mission::Engine::Get();
            eng.Tick();
            nlohmann::json j;
            j["version"] = nffa::kVersion;
            j["tutorialDone"] = eng.TutorialDone();
            j["tutorialStep"] = eng.TutorialStep();
            j["nffPresent"] = game::NffPresent();
            j["orderRank"] = eng.OrderRank();
            j["successes"] = eng.Successes();
            j["guildMasterId"] = eng.GuildMasterId();
            j["showChanceDetails"] = eng.ShowChanceDetails();
            j["roster"] = RosterJson();
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* data = RE::TESDataHandler::GetSingleton();
            auto* calendar = RE::Calendar::GetSingleton();
            const float nowDays = calendar ? calendar->GetCurrentGameTime() : 0.0f;

            j["offers"] = nlohmann::json::array();
            for (const auto& o : eng.Offers()) {
                nlohmann::json dem = nlohmann::json::array();
                for (const auto& d : o.demands) {
                    dem.push_back({ { "label", d.label }, { "minimum", d.minimum } });
                }
                nlohmann::json sup = nlohmann::json::array();
                std::int32_t estGold = o.baseGold;
                for (const auto& s : o.supplies) {
                    std::int32_t have = 0;
                    if (player && data) {
                        if (auto* form = data->LookupForm(s.formId, s.plugin)) {
                            if (auto* bound = form->As<RE::TESBoundObject>()) {
                                have = player->GetItemCount(bound);
                            }
                        }
                    }
                    const std::int32_t missing = std::max(0, s.count - have);
                    estGold += missing * s.goldEach;
                    sup.push_back({ { "label", s.label }, { "count", s.count }, { "goldEach", s.goldEach },
                        { "have", have }, { "missing", missing } });
                }
                j["offers"].push_back({ { "id", o.id }, { "title", o.title }, { "zone", o.zone },
                    { "family", mission::FamilyName(o.family) }, { "tier", o.tier }, { "durationHours", o.durationHours },
                    { "requirement", o.requirement }, { "baseGold", o.baseGold }, { "estGold", estGold },
                    { "demands", dem }, { "supplies", sup } });
            }
            j["active"] = nlohmann::json::array();
            for (const auto& m : eng.Active()) {
                const float span = std::max(0.0001f, m.endGameDays - m.startGameDays);
                const float remainingHours =
                    m.completed ? 0.0f : std::max(0.0f, (m.endGameDays - nowDays) * 24.0f);
                const float progress = m.completed ? 1.0f
                                                  : std::clamp((nowDays - m.startGameDays) / span, 0.0f, 1.0f);
                j["active"].push_back({ { "id", m.id }, { "title", m.title }, { "tier", m.tier }, { "members", m.memberFormIds },
                    { "startGameDays", m.startGameDays }, { "endGameDays", m.endGameDays },
                    { "durationHours", span * 24.0f }, { "remainingHours", remainingHours }, { "progress", progress },
                    { "chance", m.successChance }, { "completed", m.completed }, { "success", m.success },
                    { "claimed", m.claimed } });
            }
            j["reports"] = nlohmann::json::array();
            for (const auto& r : eng.Reports()) {
                j["reports"].push_back({ { "missionId", r.missionId }, { "title", r.title }, { "success", r.success },
                    { "claimed", r.claimed }, { "summary", r.summary } });
            }
            return j;
        }

        void SendState() {
            if (!g_view || !g_mod.v4()) {
                return;
            }
            const auto dump = FullState().dump();
            const auto script = std::format("window.__nffa && window.__nffa.setState && window.__nffa.setState({})", dump);
            g_mod.v4()->InvokeJS(g_view, script.c_str());
        }

        void OnJs(const char* /*listener*/, const char* arg) {
            auto& eng = mission::Engine::Get();
            try {
                nlohmann::json msg = nlohmann::json::parse(arg && arg[0] ? arg : "{}");
                const std::string cmd = msg.value("cmd", msg.value("n", ""));
                const auto payload = msg.contains("a") ? msg["a"] : msg.value("payload", nlohmann::json());

                if (cmd == "refresh") {
                    SendState();
                    return;
                }
                if (cmd == "skip") {
                    eng.SkipOffer(payload.is_string() ? payload.get<std::string>() : payload.dump());
                    SendState();
                    return;
                }
                if (cmd == "preview") {
                    nlohmann::json j = payload.is_string() ? nlohmann::json::parse(payload.get<std::string>()) : payload;
                    auto preview = eng.PreviewTeam(j.value("offerId", ""), j.value("members", std::vector<std::uint32_t>{}));
                    const auto script =
                        std::format("window.__nffa && window.__nffa.setPreview && window.__nffa.setPreview({})", preview.dump());
                    g_mod.v4()->InvokeJS(g_view, script.c_str());
                    return;
                }
                if (cmd == "start") {
                    nlohmann::json j = payload.is_string() ? nlohmann::json::parse(payload.get<std::string>()) : payload;
                    const auto err = eng.StartMission(j.value("offerId", ""), j.value("members", std::vector<std::uint32_t>{}));
                    if (err != "ok") {
                        Notify(err);
                    } else {
                        game::NotifyMainQuest("OnFirstMissionStarted");
                    }
                    SendState();
                    return;
                }
                if (cmd == "recall") {
                    eng.RecallMission(payload.is_string() ? payload.get<std::string>() : "");
                    SendState();
                    return;
                }
                if (cmd == "forceComplete") {
                    nlohmann::json j = payload.is_string() ? nlohmann::json::parse(payload.get<std::string>()) : payload;
                    eng.ForceComplete(j.value("id", ""), j.value("success", true));
                    SendState();
                    return;
                }
                if (cmd == "setGuildMaster") {
                    const auto s = payload.is_string() ? payload.get<std::string>() : payload.dump();
                    eng.SetGuildMasterId(static_cast<std::uint32_t>(std::strtoul(s.c_str(), nullptr, 10)));
                    SendState();
                    return;
                }
                if (cmd == "resetAll") {
                    eng.ResetAll();
                    SendState();
                    return;
                }
                if (cmd == "setShowChance") {
                    const auto s = payload.is_string() ? payload.get<std::string>() : payload.dump();
                    eng.SetShowChanceDetails(s == "1" || s == "true");
                    SendState();
                    return;
                }
                if (cmd == "close") {
                    CloseBoard();
                    return;
                }
                if (cmd == "capturePortrait") {
                    const auto s = payload.is_string() ? payload.get<std::string>() : payload.dump();
                    const auto id = static_cast<std::uint32_t>(std::strtoul(s.c_str(), nullptr, 10));
                    auto* actor = game::ActorByFormId(id);
                    if (!portrait::CanCaptureNearPlayer(actor)) {
                        Notify("Follower must be in the same cell or worldspace");
                        return;
                    }
                    CloseBoard();
                    std::string error;
                    if (!portrait::BeginBooth(actor, error)) {
                        Notify(error.empty() ? "Could not open portrait booth" : error);
                    }
                    return;
                }
            } catch (const std::exception& e) {
                logger::error("Board JS handler error: {}", e.what());
            }
        }
    }

    bool InitMagelight() {
        if (!g_mod.acquire("NFFAdventures", "NFF Adventures", 0, 16, 0)) {
            logger::warn("Magelight UI 0.16.0+ not present — board disabled");
            return false;
        }
        const std::string page = PagePath();
        g_view = g_mod.createView("board", page.c_str(), MAGELIGHT_API::Layer::Panel, { .fullscreen = true });
        if (!g_view) {
            logger::error("CreateView failed: {}", g_mod.v4()->GetLastErrorMessage(g_mod.id()));
            return false;
        }
        if (g_mod.v4()) {
            g_mod.v4()->RegisterJSListenerEx(
                g_view, "nffa",
                [](MAGELIGHT_API::ViewId, const char* arg, void*) { OnJs("nffa", arg); }, nullptr);
            // Rarely opened: don't pay the page load until the player asks.
            if (g_mod.v4()->hostVersionNumber >= 3101 &&
                g_mod.v4()->QueryCapability("loadonshow") == 1) {
                g_mod.v4()->SetViewLoadOnShow(g_view, true);
            }
            // No BindHotkey: Magelight's toggle bypasses OpenBoard (tutorial gate
            // + SendState). Open via the lesser power or Sera.
        }
        logger::info("Magelight board ready ({})", page);
        return true;
    }

    void OpenBoard() {
        if (!g_view) {
            Notify("NFF Adventures UI unavailable (Magelight?)");
            return;
        }
        auto& eng = mission::Engine::Get();
        if (!eng.TutorialDone()) {
            Notify("Talk to the guild contact to begin");
            return;
        }
        if (auto* ui = RE::UI::GetSingleton()) {
            if (ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME) || ui->IsMenuOpen(RE::MainMenu::MENU_NAME)) {
                logger::info("OpenBoard ignored — still on a load/main menu");
                return;
            }
        }
        if (g_mod.v4()) {
            g_mod.v4()->RequestUIMode(g_view, 0);
            g_mod.v4()->ShowView(g_view, true);
        }
        if (eng.TutorialStep() == 10) {
            eng.SetTutorialStep(20);
            game::NotifyMainQuest("OnBoardOpened");
        }
        SendState();
    }

    void CloseBoard() {
        if (g_mod.v4()) {
            g_mod.v4()->ExitUIMode();
            g_mod.v4()->ShowView(g_view, false);
        }
    }

    void PushState() { SendState(); }
}
