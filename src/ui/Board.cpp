#include "ui/Board.h"

#include "Debug.h"
#include "Version.h"
#include "game/Nff.h"
#include "mission/Catalog.h"
#include "mission/Engine.h"
#include "mission/Score.h"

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
                    { "isGuildMaster", eng.GuildMasterId() == id } });
            }
            return arr;
        }

        nlohmann::json FullState() {
            auto& eng = mission::Engine::Get();
            eng.Tick();
            nlohmann::json j;
            j["version"] = nffa::kVersion;
            j["tutorialDone"] = eng.TutorialDone();
            j["nffPresent"] = game::NffPresent();
            j["orderRank"] = eng.OrderRank();
            j["successes"] = eng.Successes();
            j["guildMasterId"] = eng.GuildMasterId();
            j["showChanceDetails"] = eng.ShowChanceDetails();
            j["roster"] = RosterJson();
            j["offers"] = nlohmann::json::array();
            for (const auto& o : eng.Offers()) {
                nlohmann::json dem = nlohmann::json::array();
                for (const auto& d : o.demands) {
                    dem.push_back({ { "label", d.label }, { "minimum", d.minimum } });
                }
                nlohmann::json sup = nlohmann::json::array();
                for (const auto& s : o.supplies) {
                    sup.push_back({ { "label", s.label }, { "count", s.count }, { "goldEach", s.goldEach } });
                }
                j["offers"].push_back({ { "id", o.id }, { "title", o.title }, { "zone", o.zone },
                    { "family", mission::FamilyName(o.family) }, { "tier", o.tier }, { "durationHours", o.durationHours },
                    { "requirement", o.requirement }, { "baseGold", o.baseGold }, { "demands", dem }, { "supplies", sup } });
            }
            j["active"] = nlohmann::json::array();
            for (const auto& m : eng.Active()) {
                j["active"].push_back({ { "id", m.id }, { "title", m.title }, { "tier", m.tier }, { "members", m.memberFormIds },
                    { "endGameDays", m.endGameDays }, { "chance", m.successChance }, { "completed", m.completed },
                    { "success", m.success }, { "claimed", m.claimed } });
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
            // F10 toggle
            g_mod.v4()->BindHotkey(g_view, 0x44, MAGELIGHT_API::kHotkeyActionToggleUIMode);
        }
        logger::info("Magelight board ready ({})", page);
        return true;
    }

    void OpenBoard() {
        if (!g_view) {
            Notify("NFF Adventures UI unavailable (Magelight?)");
            return;
        }
        if (!mission::Engine::Get().TutorialDone()) {
            Notify("Talk to the guild contact to begin");
            return;
        }
        if (g_mod.v4()) {
            g_mod.v4()->RequestUIMode(g_view, 0);
            g_mod.v4()->ShowView(g_view, true);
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
