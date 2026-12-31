#include "ui/Board.h"

#include "Debug.h"
#include "Version.h"
#include "game/Nff.h"
#include "game/OutfitKit.h"
#include "game/Park.h"
#include "game/Task.h"
#include "game/TutorialNotify.h"
#include "mission/Catalog.h"
#include "mission/Chance.h"
#include "mission/CharacterLevel.h"
#include "mission/ConsumableFormulas.h"
#include "mission/Engine.h"
#include "mission/PhaseDelay.h"
#include "mission/Progression.h"
#include "mission/Rest.h"
#include "mission/GearFormulas.h"
#include "mission/Score.h"
#include "model/FormRef.h"
#include "model/Slots.h"
#include "mutation/SoftDeps.h"
#include "portrait/BoothUi.h"
#include "portrait/History.h"
#include "portrait/Portrait.h"
#include "portrait/PoseConfig.h"
#include "portrait/PoseScan.h"
#include "portrait/Settings.h"
#include "portrait/Stage.h"
#include "portrait/Stem.h"
#include "portrait/Writer.h"
#include "ui/UiScale.h"
#include "ui/UiSettings.h"

#include "magelight/MagelightUI_Mod.h"

namespace nffa::ui {
    namespace {
        MAGELIGHT_API::MagelightMod g_mod;
        MAGELIGHT_API::ViewId g_view = 0;

        std::string PagePath() {
            auto p = portrait::GameDir() / L"Data" / L"Magelight" / L"NFFAdventures" / L"views" / L"board" /
                     L"index.html";
            const auto u = p.u8string();
            return std::string(reinterpret_cast<const char*>(u.data()), u.size());
        }

        std::string DumpJson(const nlohmann::json& j) {
            return j.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
        }

        nlohmann::json PortraitListJson(std::string_view stem) {
            nlohmann::json arr = nlohmann::json::array();
            if (stem.empty()) {
                return arr;
            }
            const auto base = portrait::MagelightPortraitBase();
            for (const auto& e : portrait::ListPortraits(portrait::ActiveRoot(), stem)) {
                const auto mugName = e.mug.filename().string();
                const auto dosName = e.dossier.filename().string();
                const auto q = e.rev ? std::format("?v={}", e.rev) : std::string{};
                arr.push_back({
                    { "id", e.id },
                    { "mug", std::format("{}portraits/{}{}", base, mugName, q) },
                    { "dossier", std::format("{}dossiers/{}{}", base, dosName, q) },
                    { "rev", e.rev },
                });
            }
            return arr;
        }

        void PushPortraitList(std::string_view stem) {
            if (!g_view || !g_mod.v4()) {
                return;
            }
            const auto script = std::format(
                "window.__nffa && window.__nffa.setPortraits && window.__nffa.setPortraits({})",
                DumpJson(PortraitListJson(stem)));
            g_mod.v4()->InvokeJS(g_view, script.c_str());
        }

        std::vector<portrait::PoseMod> InstalledPoses() {
            return portrait::ScanFnisLists(
                portrait::GameDir() / "Data" / "meshes" / "actors" / "character" / "animations");
        }

        void PushBoothPoses() {
            if (!g_view || !g_mod.v4()) {
                return;
            }
            const auto config = portrait::LoadPoseConfig(portrait::PoseConfigPath());
            std::unordered_set<std::string> installed;
            if (!config.poses.empty()) {
                for (const auto& mod : InstalledPoses()) {
                    for (const auto& pose : mod.poses) {
                        installed.insert(portrait::PoseId(mod.name, pose.event));
                    }
                }
            }
            nlohmann::json j;
            j["builtins"] = nlohmann::json::array();
            for (std::size_t i = 0; i < portrait::kBuiltinPoses.size(); ++i) {
                const auto& pose = portrait::kBuiltinPoses[i];
                j["builtins"].push_back({ { "id", pose.id }, { "label", pose.label }, { "enabled", config.builtins[i] } });
            }
            j["poses"] = portrait::PoseConfigToJson(config)["poses"];
            j["hideShield"] = config.hideShield;
            for (auto& row : j["poses"]) {
                // Poses added by name have no list to check against.
                row["missing"] = row["source"] != "" && !installed.contains(row["id"].get<std::string>());
            }
            const auto script = std::format(
                "window.__nffa && window.__nffa.setBoothPoses && window.__nffa.setBoothPoses({})", DumpJson(j));
            g_mod.v4()->InvokeJS(g_view, script.c_str());
        }

        void PushStuckCopies(const std::vector<portrait::Stage::StuckCopy>& copies) {
            if (!g_view || !g_mod.v4()) {
                return;
            }
            auto list = nlohmann::json::array();
            for (const auto& copy : copies) {
                list.push_back({ { "id", copy.id }, { "name", copy.name } });
            }
            const auto script = std::format(
                "window.__nffa && window.__nffa.setStuckCopies && window.__nffa.setStuckCopies({})", DumpJson(list));
            g_mod.v4()->InvokeJS(g_view, script.c_str());
        }

        void PushPoseScan() {
            if (!g_view || !g_mod.v4()) {
                return;
            }
            nlohmann::json mods = nlohmann::json::array();
            std::size_t total = 0;
            for (const auto& mod : InstalledPoses()) {
                nlohmann::json poses = nlohmann::json::array();
                for (const auto& pose : mod.poses) {
                    // Only the flags that are set: a large load order lists thousands of these.
                    nlohmann::json row{ { "event", pose.event }, { "label", portrait::TidyPoseLabel(pose.event) } };
                    if (pose.once) {
                        row["once"] = true;
                    }
                    if (pose.object) {
                        row["object"] = true;
                    }
                    if (pose.moves) {
                        row["moves"] = true;
                    }
                    if (pose.scene) {
                        row["scene"] = true;
                    }
                    poses.push_back(std::move(row));
                }
                total += mod.poses.size();
                mods.push_back({ { "mod", mod.name }, { "poses", std::move(poses) } });
            }
            logger::info("Booth pose scan: {} animations in {} mods", total, mods.size());
            const auto script = std::format(
                "window.__nffa && window.__nffa.setPoseScan && window.__nffa.setPoseScan({})", DumpJson(mods));
            g_mod.v4()->InvokeJS(g_view, script.c_str());
        }

        std::string StemForFormId(std::uint32_t id) {
            auto* actor = id ? game::ActorByFormId(id) : nullptr;
            if (actor) {
                const auto stem = portrait::StemFor(actor);
                portrait::PrepareStem(stem, portrait::LegacyStem(id));
                return stem;
            }
            return portrait::LegacyStem(id);
        }

        float ActorSkill(RE::Actor* actor, RE::ActorValue av) {
            if (!actor) {
                return 0.0f;
            }
            auto* owner = actor->AsActorValueOwner();
            // Match Score.cpp: ignore temporary fortify so roster skills aren't stuck at 100.
            return owner ? owner->GetPermanentActorValue(av) : 0.0f;
        }

        // Resists come mostly from gear, so use the same value as DemandMet.
        float ActorResist(RE::Actor* actor, RE::ActorValue av, const mission::Kit& gear) {
            return mission::ResistWith(actor, av, gear);
        }

        // Permanent pool sizes (not live fill) — board bars show each as a share of H+S+M.
        void PushVitals(nlohmann::json& row, RE::Actor* actor) {
            using AV = RE::ActorValue;
            row["health"] = ActorSkill(actor, AV::kHealth);
            row["stamina"] = ActorSkill(actor, AV::kStamina);
            row["magicka"] = ActorSkill(actor, AV::kMagicka);
        }

        // Hold-cell / mission park hides the real place; otherwise location → cell → worldspace.
        std::string ActorPlaceName(RE::Actor* actor) {
            if (!actor) {
                return {};
            }
            if (game::IsInHoldingCell(actor) || game::IsParked(actor->GetFormID())) {
                return {};
            }
            if (auto* loc = actor->GetCurrentLocation()) {
                if (const char* n = loc->GetFullName(); n && n[0]) {
                    return n;
                }
            }
            if (auto* cell = actor->GetParentCell()) {
                if (const char* n = cell->GetFullName(); n && n[0]) {
                    return n;
                }
            }
            if (auto* ws = actor->GetWorldspace()) {
                if (const char* n = ws->GetFullName(); n && n[0]) {
                    return n;
                }
            }
            return {};
        }

        const char* PillarName(int pillar) {
            switch (pillar) {
            case 1:
                return "Stealth";
            case 2:
                return "Arcane";
            case 3:
                return "Excavation";
            default:
                return "Combat";
            }
        }

        nlohmann::json SkillJson(RE::Actor* actor, const mission::Kit& gear) {
            using AV = RE::ActorValue;
            return {
                { "OneHanded", ActorSkill(actor, AV::kOneHanded) },
                { "TwoHanded", ActorSkill(actor, AV::kTwoHanded) },
                { "Archery", ActorSkill(actor, AV::kArchery) },
                { "Block", ActorSkill(actor, AV::kBlock) },
                { "HeavyArmor", ActorSkill(actor, AV::kHeavyArmor) },
                { "LightArmor", ActorSkill(actor, AV::kLightArmor) },
                { "Sneak", ActorSkill(actor, AV::kSneak) },
                { "Pickpocket", ActorSkill(actor, AV::kPickpocket) },
                { "Lockpicking", ActorSkill(actor, AV::kLockpicking) },
                { "Destruction", ActorSkill(actor, AV::kDestruction) },
                { "Conjuration", ActorSkill(actor, AV::kConjuration) },
                { "Alteration", ActorSkill(actor, AV::kAlteration) },
                { "Illusion", ActorSkill(actor, AV::kIllusion) },
                { "Restoration", ActorSkill(actor, AV::kRestoration) },
                { "Smithing", ActorSkill(actor, AV::kSmithing) },
                { "Alchemy", ActorSkill(actor, AV::kAlchemy) },
                { "Enchanting", ActorSkill(actor, AV::kEnchanting) },
                { "Speech", ActorSkill(actor, AV::kSpeech) },
                // Full Skyrim resist set (Damage = armor rating points; rest are %).
                { "DamageResist", ActorResist(actor, AV::kDamageResist, gear) },
                { "ResistDisease", ActorResist(actor, AV::kResistDisease, gear) },
                { "PoisonResist", ActorResist(actor, AV::kPoisonResist, gear) },
                { "ResistFire", ActorResist(actor, AV::kResistFire, gear) },
                { "ResistShock", ActorResist(actor, AV::kResistShock, gear) },
                { "ResistFrost", ActorResist(actor, AV::kResistFrost, gear) },
                { "ResistMagic", ActorResist(actor, AV::kResistMagic, gear) },
            };
        }

        constexpr std::array<std::pair<const char*, mission::Family>, 5> kFamilies{ {
            { "Combat", mission::Family::Combat },
            { "Stealth", mission::Family::Stealth },
            { "Arcane", mission::Family::Arcane },
            { "Excavation", mission::Family::Dig },
            { "Social", mission::Family::Social },
        } };

        nlohmann::json FamilyJson(RE::Actor* actor) {
            nlohmann::json out = nlohmann::json::object();
            for (const auto& [name, family] : kFamilies) {
                out[name] = mission::SkillScore(actor, family);
            }
            return out;
        }

        // Same order as SpellScoring::schools.
        constexpr std::array kSchoolNames{ "Destruction", "Conjuration", "Restoration", "Alteration", "Illusion" };

        // Power of each spell before the school's weight, which depends on the mission type: the page
        // applies that itself (spellScoring), so the list isn't sent once per type.
        nlohmann::json SpellsJson(const std::vector<mission::KnownSpell>& known) {
            const auto cfg = mission::CurrentScoring();
            nlohmann::json out = nlohmann::json::array();
            for (const auto& k : known) {
                const char* name = k.spell->GetName();
                out.push_back({ { "name", name ? name : "" }, { "school", kSchoolNames[k.school] },
                    { "required", k.required },
                    { "power", mission::SpellPoints(k.required, k.skill, 1.0f, cfg->spells) * cfg->power.spells } });
            }
            return out;
        }

        nlohmann::json SpellScoringJson() {
            const auto cfg = mission::CurrentScoring();
            nlohmann::json weights = nlohmann::json::object();
            for (const auto& [name, family] : kFamilies) {
                auto& row = weights[name] = nlohmann::json::object();
                for (std::size_t i = 0; i < kSchoolNames.size(); ++i) {
                    row[kSchoolNames[i]] = cfg->spells.schools[static_cast<std::size_t>(family)][i];
                }
            }
            return { { "slots", static_cast<int>(cfg->spells.slots) }, { "weights", std::move(weights) } };
        }

        void PushPlayerGearJson(std::uint32_t followerId) {
            if (!g_view || !g_mod.v4()) {
                return;
            }
            const auto script = std::format(
                "window.__nffa && window.__nffa.setPlayerGear && window.__nffa.setPlayerGear({})",
                DumpJson({ { "formId", followerId },
                    { "items", game::PlayerGearJson(followerId ? game::ActorByFormId(followerId) : nullptr) } }));
            g_mod.v4()->InvokeJS(g_view, script.c_str());
        }

        void PushOutfitKitJson(std::uint32_t formId) {
            if (!g_view || !g_mod.v4()) {
                return;
            }
            auto* actor = formId ? game::ActorByFormId(formId) : nullptr;
            nlohmann::json payload = {
                { "formId", formId },
                { "hasKit", actor && game::HasAdventureKit(actor) },
                { "hasNormalChest", actor && game::HasNormalOutfitChest(actor) },
                { "items", actor ? game::AdventureKitJson(actor) : nlohmann::json::array() },
            };
            const auto script = std::format(
                "window.__nffa && window.__nffa.setOutfitKit && window.__nffa.setOutfitKit({})",
                DumpJson(payload));
            g_mod.v4()->InvokeJS(g_view, script.c_str());
        }

        void PushEnergy(nlohmann::json& row, std::uint32_t id) {
            const auto e = mission::Engine::Get().EnergyOf(id);
            row["energy"] = e.value;
            row["tired"] = e.tired;
            row["leaveHours"] = e.leaveHours;
            row["leaveDone"] = e.leaveDone;
            row["leaveAt"] = e.leaveAt;
            row["boon"] = e.boonPercent;
            row["boonMissions"] = e.boonMissions;
        }

        // What the page needs to show a contract as an R&R trip. Nothing for the others.
        void PushRest(nlohmann::json& row, const std::string& restId) {
            if (const auto* trip = mission::FindRestTrip(restId)) {
                row["restId"] = restId;
                row["place"] = trip->place;
                row["joke"] = trip->joke;
                const auto cfg = mission::CurrentScoring();
                row["boon"] = mission::TripBoon(trip->rarity, cfg->stamina);
                row["boonMissions"] = static_cast<int>(cfg->stamina.boonMissions);
            }
        }

        std::string FollowerStatus(RE::Actor* actor, const std::vector<mission::ActiveMission>& active) {
            if (!actor) {
                return "Available";
            }
            auto& eng = mission::Engine::Get();
            const auto id = actor->GetFormID();
            // First, because an R&R trip also takes people on leave.
            if (!game::IsInPlayerParty(actor)) {
                for (const auto& m : active) {
                    if (!m.completed && std::ranges::contains(m.memberFormIds, id)) {
                        return m.pending ? "Pending" : "OnMission";
                    }
                }
            }
            // Recruited while on leave, they show as Busy like anyone else in the party.
            if (eng.EnergyOf(id).leaveHours > 0.0f && !game::IsInPlayerParty(actor)) {
                return "Vacation";
            }
            if (eng.HasUnclaimedLoot(id)) {
                return "HasLoot";
            }
            if (eng.IsInjured(id)) {
                return "Injured";
            }
            if (game::IsInPlayerParty(actor) || game::IsOnLotdDig(actor)) {
                return "Busy";
            }
            return "Available";
        }

        nlohmann::json RosterJson() {
            nlohmann::json arr = nlohmann::json::array();
            auto& eng = mission::Engine::Get();
            const auto active = eng.Active();
            for (auto* actor : game::EnumerateStoredFollowers()) {
                if (!actor) {
                    continue;
                }
                const auto id = actor->GetFormID();
                auto* chest = game::NormalOutfitChest(actor);
                const auto gear = game::MissionKit(actor);
                const auto power = mission::ScoreMember(actor, mission::Family::Combat, gear);
                const auto families = FamilyJson(actor);
                const auto knownSpells = mission::KnownSpells(actor);
                // Skills and spells depend on the mission type; level and gear don't.
                const float perSkill = mission::CurrentScoring()->power.perSkillPoint;
                nlohmann::json powerByFamily = nlohmann::json::object();
                nlohmann::json spellsByFamily = nlohmann::json::object();
                for (const auto& [name, family] : kFamilies) {
                    const float spells = mission::SpellbookScore(knownSpells, family);
                    spellsByFamily[name] = spells;
                    powerByFamily[name] = power.level + power.gear + spells + families[name].get<float>() * perSkill;
                }
                const char* name = actor->GetDisplayFullName();
                // Portrait file stem (model::FormRef stem); migrate/import into this save's scope.
                const auto stem = portrait::StemFor(actor);
                portrait::PrepareStem(stem, portrait::LegacyStem(id));
                // Magelight caches portrait PNGs by URL — bust with file mtime when present.
                std::uint64_t portraitRev = 0;
                {
                    const auto png = portrait::ActiveRoot() / L"portraits" /
                                     (std::wstring(stem.begin(), stem.end()) + L".png");
                    std::error_code ec;
                    if (std::filesystem::is_regular_file(png, ec)) {
                        const auto ft = std::filesystem::last_write_time(png, ec);
                        if (!ec) {
                            portraitRev = static_cast<std::uint64_t>(
                                ft.time_since_epoch().count());
                        }
                    }
                }
                const auto actorLevel = actor->GetLevel();
                std::uint16_t playerLevel = 0;
                if (auto* player = RE::PlayerCharacter::GetSingleton()) {
                    playerLevel = player->GetLevel();
                }
                const bool levelCapped = playerLevel > 0 && actorLevel >= playerLevel;
                nlohmann::json row = { { "formId", id }, { "formIdHex", stem }, { "name", name ? name : "" },
                    { "level", actorLevel }, { "powerByFamily", powerByFamily },
                    { "powerParts", { { "level", power.level }, { "gear", power.gear }, { "spells", spellsByFamily } } },
                    { "suits", game::SuitsJson(actor) },
                    { "outfitPending", game::IsOutfitPending(actor) },
                    { "pillar", power.pillar }, { "specialty", PillarName(power.pillar) },
                    { "families", families }, { "skills", SkillJson(actor, gear) },
                    { "spells", SpellsJson(knownSpells) },
                    { "equipment", game::AdventureKitJson(actor) },
                    { "hasAdventureKit", game::HasAdventureKit(actor) },
                    { "hasNormalChest", chest != nullptr },
                    { "status", FollowerStatus(actor, active) }, { "injuryHours", eng.InjuryRemainingHours(id) },
                    { "injuryDone", eng.InjuryDone(id) },
                    { "canCapture", portrait::CanCaptureNearPlayer(actor) },
                    { "nearby", portrait::IsNearPlayer(actor) },
                    { "tracked", eng.IsRosterTracked(id) },
                    { "focusSkill", eng.EnsureSkillFocus(id) },
                    { "levelProgress", eng.CharLevelProgress(id) },
                    { "levelProgressMax", mission::kCharLevelProgressThreshold },
                    { "levelCapped", levelCapped },
                    { "portraitRev", portraitRev },
                    // Small copy of the dossier for the roster and bays (file name; empty until made).
                    { "card", portrait::RosterCard(portrait::ActiveRoot(), stem) },
                    { "location", ActorPlaceName(actor) } };
                PushVitals(row, actor);
                PushEnergy(row, id);
                arr.push_back(std::move(row));
            }
            return arr;
        }

        // Live-only roster fields for the tick channel (no skills/equipment).
        nlohmann::json RosterLiveJson() {
            nlohmann::json arr = nlohmann::json::array();
            auto& eng = mission::Engine::Get();
            const auto active = eng.Active();
            for (auto* actor : game::EnumerateStoredFollowers()) {
                if (!actor) {
                    continue;
                }
                const auto id = actor->GetFormID();
                arr.push_back({ { "formId", id }, { "status", FollowerStatus(actor, active) },
                    { "injuryHours", eng.InjuryRemainingHours(id) }, { "injuryDone", eng.InjuryDone(id) },
                    { "canCapture", portrait::CanCaptureNearPlayer(actor) },
                    { "nearby", portrait::IsNearPlayer(actor) },
                    { "tracked", eng.IsRosterTracked(id) },
                    { "location", ActorPlaceName(actor) } });
                PushEnergy(arr.back(), id);
            }
            return arr;
        }

        nlohmann::json ActiveJson(float nowDays) {
            nlohmann::json arr = nlohmann::json::array();
            for (const auto& m : mission::Engine::Get().Active()) {
                const float durationHours = m.durationHours > 0.0f
                    ? m.durationHours
                    : std::max(0.0001f, m.endGameDays - m.startGameDays) * 24.0f;
                const float workHours = m.workHours > 0.0f ? m.workHours : durationHours;
                float oneWayHours = m.oneWayHours;
                if (oneWayHours <= 0.0f && durationHours > workHours) {
                    oneWayHours = std::max(0.0f, (durationHours - workHours) * 0.5f);
                }
                float remainingHours = 0.0f;
                float progress = 0.0f;
                float elapsedHours = 0.0f;
                if (m.completed) {
                    remainingHours = 0.0f;
                    progress = 1.0f;
                    elapsedHours = durationHours;
                } else if (m.pending) {
                    remainingHours = durationHours;
                    progress = 0.0f;
                } else {
                    const float span = std::max(0.0001f, m.endGameDays - m.startGameDays);
                    remainingHours = std::max(0.0f, (m.endGameDays - nowDays) * 24.0f);
                    progress = std::clamp((nowDays - m.startGameDays) / span, 0.0f, 1.0f);
                    elapsedHours = std::max(0.0f, (nowDays - m.startGameDays) * 24.0f);
                }
                mission::PhaseClock clock;
                clock.oneWayHours = oneWayHours;
                clock.workHours = workHours;
                clock.delayOutbound = m.delayOutbound;
                clock.delayWork = m.delayWork;
                clock.delayReturn = m.delayReturn;
                const auto view = mission::ComputePhaseView(clock, elapsedHours, m.pending, m.completed,
                    m.setbackOutbound, m.setbackWork, m.setbackReturn);
                nlohmann::json dem = nlohmann::json::array();
                for (const auto& d : m.demands) {
                    dem.push_back({ { "label", d.label }, { "minimum", d.minimum } });
                }
                nlohmann::json types = nlohmann::json::array();
                for (auto rt : m.rewardTypes) {
                    types.push_back(mission::RewardTypeName(rt));
                }
                nlohmann::json cons = nlohmann::json::array();
                for (const auto& c : m.consumables) {
                    cons.push_back({ { "memberFormId", c.memberFormId }, { "name", c.name }, { "plugin", c.plugin },
                        { "localId", c.localId }, { "formId", c.formId }, { "quality", c.quality },
                        { "appropriateness", c.appropriateness }, { "power", c.power },
                        { "match", mission::AppropriatenessHint(c.appropriateness) }, { "treatMut", c.treatMut } });
                }
                arr.push_back({ { "id", m.id }, { "offerId", m.offerId }, { "title", m.title }, { "tier", m.tier },
                    { "members", m.memberFormIds }, { "startGameDays", m.startGameDays },
                    { "endGameDays", m.endGameDays }, { "durationHours", durationHours },
                    { "remainingHours", remainingHours }, { "progress", progress }, { "chance", m.successChance },
                    { "pending", m.pending }, { "completed", m.completed }, { "success", m.success },
                    { "claimed", m.claimed }, { "zone", m.zone },
                    { "family", mission::FamilyName(m.family) }, { "difficulty", m.difficulty },
                    { "rarity", m.rarity }, { "rewardTypes", types }, { "requirement", m.requirement },
                    { "workHours", workHours }, { "oneWayHours", oneWayHours },
                    { "delayOutbound", m.delayOutbound }, { "delayWork", m.delayWork },
                    { "delayReturn", m.delayReturn }, { "phase", mission::MissionPhaseName(view.phase) },
                    { "phaseProgress", view.phaseProgress },
                    { "baselineDurationHours", clock.BaselineDurationHours() },
                    { "revealedDurationHours", view.revealedDurationHours },
                    { "revealedRemainingHours", view.revealedRemainingHours },
                    { "setback", std::string(view.setback) },
                    { "baseGold", m.baseGold }, { "goldSpent", m.goldSpent }, { "demands", dem },
                    { "consumables", cons } });
                PushRest(arr.back(), m.restId);
            }
            return arr;
        }

        // Digests board-structure changes (missions completing, offers rotating, status flips…).
        // Excludes ticking timers / canCapture so the tick channel stays cheap.
        std::string StructureKey() {
            auto& eng = mission::Engine::Get();
            nlohmann::json j;
            j["rank"] = eng.OrderRank();
            j["wins"] = eng.Successes();
            j["gm"] = eng.GuildMasterId();
            j["tut"] = eng.TutorialStep();
            j["tutDone"] = eng.TutorialDone();
            j["trackSera"] = eng.TrackSera();
            nlohmann::json offers = nlohmann::json::array();
            for (const auto& o : eng.Offers()) {
                offers.push_back(o.id);
            }
            j["offers"] = std::move(offers);
            nlohmann::json active = nlohmann::json::array();
            for (const auto& m : eng.Active()) {
                active.push_back({ { "id", m.id }, { "done", m.completed }, { "ok", m.success }, { "claimed", m.claimed },
                    { "pending", m.pending }, { "members", m.memberFormIds } });
            }
            j["active"] = std::move(active);
            nlohmann::json reports = nlohmann::json::array();
            for (const auto& r : eng.Reports()) {
                reports.push_back({ { "id", r.missionId }, { "ok", r.success }, { "claimed", r.claimed } });
            }
            j["reports"] = std::move(reports);
            const auto missions = eng.Active();
            nlohmann::json roster = nlohmann::json::array();
            for (auto* actor : game::EnumerateStoredFollowers()) {
                if (!actor) {
                    continue;
                }
                roster.push_back(
                    { { "id", actor->GetFormID() }, { "status", FollowerStatus(actor, missions) } });
            }
            j["roster"] = std::move(roster);
            return j.dump();
        }

        nlohmann::json FullState() {
            auto& eng = mission::Engine::Get();
            eng.Tick();
            nlohmann::json j;
            j["version"] = nffa::kVersion;
            j["tutorialDone"] = eng.TutorialDone();
            j["tutorialStep"] = eng.TutorialStep();
            j["nffPresent"] = game::NffPresent();
            j["portraitBase"] = portrait::MagelightPortraitBase();
            j["orderRank"] = eng.OrderRank();
            j["successes"] = eng.Successes();
            {
                std::int32_t gold = 0;
                if (auto* player = RE::PlayerCharacter::GetSingleton()) {
                    gold = player->GetGoldAmount();
                }
                j["playerGold"] = gold;
            }
            {
                const int xp = eng.AdventureXp();
                const int level = eng.OrderRank();
                j["adventureXp"] = xp;
                j["xpIntoLevel"] = mission::XpIntoCurrentLevel(xp);
                j["xpToNext"] = mission::XpToNextLevel(level);
            }
            j["guildMasterId"] = eng.GuildMasterId();
            j["guildMasterName"] = "Sera Halden";
            if (auto* sera = game::ActorByFormId(eng.GuildMasterId())) {
                if (const char* n = sera->GetDisplayFullName(); n && n[0]) {
                    j["guildMasterName"] = n;
                }
            }
            {
                const auto cfg = mission::CurrentScoring();
                j["odds"] = { { "min", cfg->odds.min }, { "max", cfg->odds.max },
                    { "unmetRequirementCost", cfg->team.unmetRequirementCost } };
                j["spellScoring"] = SpellScoringJson();
                j["rarityAmount"] = cfg->loot.rarityAmount;
                j["durationScale"] = cfg->mission.durationScale;
            }
            j["trackSera"] = eng.TrackSera();
            {
                const auto info = CurrentScale(g_mod.v4());
                j["ui"] = { { "scaleSupported", info.supported }, { "setting", UiSettings::Get().scalePercent },
                    { "effective", info.effective }, { "auto", info.autoScale }, { "maxFit", info.maxFit },
                    { "width", info.width }, { "height", info.height } };
            }
            j["mutationChancePercent"] = eng.MutationChancePercent();
            j["mutationWeights"] = eng.MutationWeightConfigJson();
            j["config"] = mutation::ConfigStatusJson();
            j["config"]["mutationChancePercent"] = eng.MutationChancePercent();
            j["config"]["mutationWeights"] = eng.MutationWeightConfigJson();
#ifdef NFFADVENTURES_DEBUG
            j["debugCommands"] = true;
            j["mutationsDebug"] = eng.MutationsDebugJson();
#else
            j["debugCommands"] = false;
#endif
            j["recipesMissing"] = eng.RecipesMissing();
            j["roster"] = RosterJson();
            auto* calendar = RE::Calendar::GetSingleton();
            const float nowDays = calendar ? calendar->GetCurrentGameTime() : 0.0f;

            j["offers"] = nlohmann::json::array();
            const auto offers = eng.Offers();
            for (const auto& o : offers) {
                nlohmann::json dem = nlohmann::json::array();
                for (const auto& d : o.demands) {
                    dem.push_back({ { "label", d.label }, { "minimum", d.minimum } });
                }
                nlohmann::json types = nlohmann::json::array();
                for (auto rt : o.rewardTypes) {
                    types.push_back(mission::RewardTypeName(rt));
                }
                const auto haulGold =
                    mission::EstGoldHaul(o.tier, o.rarity, o.rewardTypes, false, mission::CurrentScoring()->loot);
                const bool hasGear = mission::HasRewardType(o.rewardTypes, mission::RewardType::Gear);
                const float relicChance =
                    hasGear ? mission::CritEnchantChance(o.rarity, 1.0f, mission::CurrentScoring()->loot) : 0.0f;
                j["offers"].push_back({ { "id", o.id }, { "title", o.title }, { "zone", o.zone },
                    { "family", mission::FamilyName(o.family) }, { "tier", o.tier },
                    { "durationHours", o.durationHours }, { "workHours", o.durationHours },
                    { "requirement", o.requirement }, { "baseGold", o.baseGold }, { "estGold", o.baseGold },
                    { "estHaulGold", haulGold },
                    { "hasGearReward", hasGear },
                    { "relicChance", relicChance },
                    { "difficulty", o.difficulty }, { "rarity", o.rarity }, { "rewardTypes", types },
                    { "demands", dem }, { "firstMission", o.firstMission } });
                PushRest(j["offers"].back(), o.restId);
            }
            j["active"] = ActiveJson(nowDays);
            j["draftConsumables"] = eng.DraftConsumablesJson();
            j["reports"] = nlohmann::json::array();
            const auto reports = eng.Reports();
            // Each report shows the portrait the member had when sent; deleted since means no picture.
            const auto portraitRoot = portrait::ActiveRoot();
            const auto portraitBase = portrait::MagelightPortraitBase();
            std::unordered_map<std::string, std::vector<portrait::PortraitEntry>> portraitsByStem;
            for (const auto& r : reports) {
                nlohmann::json details = nlohmann::json::array();
                for (const auto& md : r.memberDetails) {
                    nlohmann::json skills = nlohmann::json::array();
                    for (const auto& g : md.skills) {
                        skills.push_back({ { "skill", g.skill }, { "amount", g.amount } });
                    }
                    nlohmann::json row = { { "formId", md.formId }, { "name", md.name }, { "skills", std::move(skills) },
                        { "learnedSpells", md.learnedSpells }, { "levelsGained", md.levelsGained },
                        { "wantsTalk", md.wantsTalk }, { "leaveAt", md.leaveAt }, { "injured", md.injured }, { "curedOf", md.curedOf },
                        { "curedWith", md.curedWith } };
                    if (md.portraitRecorded) {
                        const portrait::PortraitEntry* shot = nullptr;
                        if (md.portraitRev != 0) {
                            const auto stem = portrait::StemForId(md.formId);
                            auto it = portraitsByStem.find(stem);
                            if (it == portraitsByStem.end()) {
                                it = portraitsByStem.emplace(stem, portrait::ListPortraits(portraitRoot, stem)).first;
                            }
                            shot = portrait::FindByRev(it->second, md.portraitRev);
                        }
                        if (shot) {
                            const auto q = std::format("?v={}", shot->rev);
                            row["portraitMug"] = std::format("{}portraits/{}{}", portraitBase, shot->mug.filename().string(), q);
                            row["portraitDossier"] =
                                std::format("{}dossiers/{}{}", portraitBase, shot->dossier.filename().string(), q);
                        } else {
                            row["portraitGone"] = true;
                        }
                    }
                    details.push_back(std::move(row));
                }
                nlohmann::json loot = nlohmann::json::array();
                for (const auto& line : r.loot) {
                    loot.push_back({ { "name", line.name }, { "category", line.category }, { "count", line.count } });
                }
                nlohmann::json types = nlohmann::json::array();
                for (auto rt : r.rewardTypes) {
                    types.push_back(mission::RewardTypeName(rt));
                }
                nlohmann::json memIds = nlohmann::json::array();
                for (auto id : r.members) {
                    memIds.push_back(id);
                }
                j["reports"].push_back({ { "missionId", r.missionId }, { "title", r.title }, { "success", r.success },
                    { "claimed", r.claimed }, { "recalled", r.recalled }, { "summary", r.summary },
                    { "when", r.whenGameDays }, { "adventureXpGain", r.adventureXpGain },
                    { "adventureLevelBefore", r.adventureLevelBefore },
                    { "adventureLevelAfter", r.adventureLevelAfter },
                    { "adventureLeveled", r.adventureLevelAfter > r.adventureLevelBefore },
                    { "memberDetails", std::move(details) }, { "loot", std::move(loot) },
                    { "goldLoot", r.goldLoot }, { "members", std::move(memIds) }, { "zone", r.zone },
                    { "family", mission::FamilyName(r.family) }, { "tier", r.tier },
                    { "difficulty", r.difficulty }, { "rarity", r.rarity }, { "rewardTypes", std::move(types) } });
                PushRest(j["reports"].back(), r.restId);
            }
            return j;
        }

        nlohmann::json TickState() {
            auto* calendar = RE::Calendar::GetSingleton();
            const float nowDays = calendar ? calendar->GetCurrentGameTime() : 0.0f;
            nlohmann::json j;
            j["active"] = ActiveJson(nowDays);
            j["roster"] = RosterLiveJson();
            return j;
        }

        std::string g_sentStructure;  // StructureKey of the last full state

        void SendState() {
            if (!g_view || !g_mod.v4()) {
                return;
            }
            mission::Engine::Get().RefreshPendingOdds();
            const auto dump = DumpJson(FullState());
            const auto script = std::format("window.__nffa && window.__nffa.setState && window.__nffa.setState({})", dump);
            g_mod.v4()->InvokeJS(g_view, script.c_str());
            g_sentStructure = StructureKey();
        }

        // Gear is fixed while they are out: their odds were set at Dispatch, so moving a kit to
        // another team mid-mission would count it twice. Otherwise gear is handed over in person.
        bool KitLocked(std::uint32_t followerId) {
            for (const auto& m : mission::Engine::Get().Active()) {
                if (!m.completed && !m.pending && std::ranges::find(m.memberFormIds, followerId) != m.memberFormIds.end()) {
                    Notify("They are on a mission - change their gear when they return");
                    return true;
                }
            }
            auto* actor = game::ActorByFormId(followerId);
            if (!portrait::IsNearPlayer(actor)) {
                Notify("Travel to them to change their gear");
                return true;
            }
            return false;
        }

        // Cheap while-open updates. If the board structure changed since the last full state, send that.
        void SendTick() {
            if (!g_view || !g_mod.v4()) {
                return;
            }
            mission::Engine::Get().Tick();
            if (StructureKey() != g_sentStructure) {
                SendState();
                return;
            }
            const auto dump = DumpJson(TickState());
            const auto script = std::format("window.__nffa && window.__nffa.setTick && window.__nffa.setTick({})", dump);
            g_mod.v4()->InvokeJS(g_view, script.c_str());
        }

        // Everything parsed on the Magelight callback thread; all game access happens later.
        struct Request {
            std::string cmd;
            std::string text;  // payload as plain string (offer id, form id, flag, ...)
            std::string offerId;
            std::vector<std::uint32_t> members;
            std::string missionId;
            bool success = true;
        };

        std::uint32_t ParseFormId(const std::string& s) {
            return static_cast<std::uint32_t>(std::strtoul(s.c_str(), nullptr, 10));
        }

        void Handle(const Request& req) {
            auto& eng = mission::Engine::Get();
            const auto& cmd = req.cmd;

            if (cmd == "refresh") {
                SendState();
                return;
            }
            if (cmd == "tick") {
                SendTick();
                return;
            }
            if (cmd == "skip") {
                eng.SkipOffer(req.text);
                SendState();
                return;
            }
            if (cmd == "preview") {
                auto preview = eng.PreviewTeam(req.offerId, req.members);
                if (g_view && g_mod.v4()) {
                    const auto script = std::format(
                        "window.__nffa && window.__nffa.setPreview && window.__nffa.setPreview({})", DumpJson(preview));
                    g_mod.v4()->InvokeJS(g_view, script.c_str());
                }
                return;
            }
            if (cmd == "previewPending") {
                auto preview = eng.PreviewPending(req.missionId, req.members);
                if (g_view && g_mod.v4()) {
                    const auto script = std::format(
                        "window.__nffa && window.__nffa.setPreview && window.__nffa.setPreview({})", DumpJson(preview));
                    g_mod.v4()->InvokeJS(g_view, script.c_str());
                }
                return;
            }
            if (cmd == "start") {
                const auto err = eng.StartMission(req.offerId, req.members);
                if (err != "ok") {
                    Notify(err);
                } else {
                    game::NotifyMainQuest("OnFirstMissionStarted");
                }
                SendState();
                return;
            }
            if (cmd == "updatePending") {
                const auto err = eng.UpdatePendingMission(req.missionId, req.members);
                if (err != "ok") {
                    Notify(err);
                }
                SendState();
                return;
            }
            if (cmd == "recall") {
                eng.RecallMission(req.text);
                SendState();
                return;
            }
            if (cmd == "forceComplete") {
#ifdef NFFADVENTURES_DEBUG
                eng.ForceComplete(req.missionId, req.success);
                SendState();
#else
                Notify("Debug commands disabled");
#endif
                return;
            }
            if (cmd == "unstickFollowers") {
                const auto n = eng.UnstickFollowers();
                Notify(n == 0 ? std::string("No stuck followers found")
                              : std::format("Bringing {} stuck follower{} to you", n, n == 1 ? "" : "s"));
                SendState();
                return;
            }
            if (cmd == "setEnergy" || cmd == "endLeave" || cmd == "postRest") {
#ifdef NFFADVENTURES_DEBUG
                std::string result = "ok";
                if (cmd == "endLeave") {
                    result = eng.DebugEndLeave();
                } else if (cmd == "postRest") {
                    result = eng.DebugPostRest();
                } else {
                    const auto j = nlohmann::json::parse(req.text);
                    for (auto id : j.value("members", std::vector<std::uint32_t>{})) {
                        if (const auto err = eng.DebugSetEnergy(id, j.value("energy", 100.0f)); err != "ok") {
                            result = err;
                        }
                    }
                }
                if (result != "ok") {
                    Notify(result);
                }
                SendState();
#else
                Notify("Debug commands disabled");
#endif
                return;
            }
            if (cmd == "resetAll") {
#ifdef NFFADVENTURES_DEBUG
                eng.ResetAll();
                SendState();
#else
                Notify("Debug commands disabled");
#endif
                return;
            }
            if (cmd == "resetMutations") {
#ifdef NFFADVENTURES_DEBUG
                std::string key;
                std::uint32_t id = 0;
                try {
                    const auto j = nlohmann::json::parse(req.text.empty() ? "{}" : req.text);
                    if (j.is_object()) {
                        key = j.value("key", "");
                        id = j.value("formId", 0u);
                        if (id == 0 && j.contains("formId") && j["formId"].is_string()) {
                            id = ParseFormId(j["formId"].get<std::string>());
                        }
                    } else if (j.is_number_unsigned() || j.is_number_integer()) {
                        id = j.get<std::uint32_t>();
                    } else if (j.is_string()) {
                        key = j.get<std::string>();
                        if (key.find(':') == std::string::npos) {
                            id = ParseFormId(key);
                            key.clear();
                        }
                    }
                } catch (...) {
                    id = ParseFormId(req.text);
                }
                logger::info("Board: resetMutations key='{}' formId={:08X}", key, id);
                const auto err = eng.ClearFollowerMutations(key, id);
                if (err != "ok") {
                    Notify(err);
                } else {
                    Notify("Mutations cleared");
                }
                SendState();
#else
                Notify("Debug commands disabled");
#endif
                return;
            }
            if (cmd == "forceBeastForm" || cmd == "revertBeastForm") {
#ifdef NFFADVENTURES_DEBUG
                std::string key;
                std::uint32_t id = 0;
                try {
                    const auto j = nlohmann::json::parse(req.text.empty() ? "{}" : req.text);
                    if (j.is_object()) {
                        key = j.value("key", "");
                        id = j.value("formId", 0u);
                        if (id == 0 && j.contains("formId") && j["formId"].is_string()) {
                            id = ParseFormId(j["formId"].get<std::string>());
                        }
                    } else if (j.is_string()) {
                        key = j.get<std::string>();
                        if (key.find(':') == std::string::npos) {
                            id = ParseFormId(key);
                            key.clear();
                        }
                    }
                } catch (...) {
                    id = ParseFormId(req.text);
                }
                const bool enter = cmd == "forceBeastForm";
                const auto err = eng.ForceWereBeastForm(key, id, enter);
                Notify(err == "ok" ? (enter ? "Beast Form" : "Reverted") : err);
                SendState();
#else
                Notify("Debug commands disabled");
#endif
                return;
            }
            if (cmd == "setMutationChance") {
#ifdef NFFADVENTURES_DEBUG
                int pct = -1;
                try {
                    pct = std::stoi(req.text);
                } catch (...) {
                    pct = -1;
                }
                eng.SetMutationChancePercent(pct);
                SendState();
#endif
                return;
            }
            if (cmd == "setMutationWeight") {
#ifdef NFFADVENTURES_DEBUG
                try {
                    const auto j = nlohmann::json::parse(req.text.empty() ? "{}" : req.text);
                    const auto id = j.value("id", "");
                    if (j.contains("weight") && j["weight"].is_number()) {
                        eng.SetMutationWeightOverride(id, j["weight"].get<float>());
                    } else {
                        eng.SetMutationWeightOverride(id, -1.0f);
                    }
                } catch (...) {
                }
                SendState();
#endif
                return;
            }
            if (cmd == "soloMutationWeight") {
#ifdef NFFADVENTURES_DEBUG
                try {
                    const auto j = nlohmann::json::parse(req.text.empty() ? "{}" : req.text);
                    eng.SoloMutationWeight(j.value("id", ""), j.value("weight", 100.0f));
                } catch (...) {
                }
                SendState();
#endif
                return;
            }
            if (cmd == "clearMutationWeights") {
#ifdef NFFADVENTURES_DEBUG
                eng.ClearMutationWeightOverrides();
                SendState();
#endif
                return;
            }
            if (cmd == "setUiScale") {
                UiSettings::Get().SaveScale(ParseUiScale(req.text));
                // A new scale rebuilds the page; onDomReady sends the state again. Same scale: nothing reloads.
                ApplyViewScale(g_mod.v4(), g_view, "board");
                SendState();
                return;
            }
            if (cmd == "setTrackSera") {
                eng.SetTrackSera(req.text == "1" || req.text == "true");
                SendState();
                return;
            }
            if (cmd == "toggleTrack") {
                const auto id = ParseFormId(req.text);
                auto* actor = id ? game::ActorByFormId(id) : nullptr;
                if (!actor || !game::IsNffFollower(actor)) {
                    Notify("Not an NFF follower");
                    return;
                }
                const auto result = eng.ToggleRosterTrack(actor->GetFormID());
                if (result == "full") {
                    Notify("You can only track three followers at a time");
                } else if (result.empty()) {
                    Notify("Could not track follower");
                }
                SendState();
                return;
            }
            if (cmd == "setFocusSkill") {
                std::uint32_t id = 0;
                std::string skill;
                try {
                    const auto j = nlohmann::json::parse(req.text.empty() ? "{}" : req.text);
                    id = j.value("formId", 0u);
                    if (id == 0 && j.contains("formId") && j["formId"].is_string()) {
                        id = ParseFormId(j["formId"].get<std::string>());
                    }
                    skill = j.value("skill", "");
                } catch (...) {
                    Notify("Could not set focus skill");
                    return;
                }
                auto* actor = id ? game::ActorByFormId(id) : nullptr;
                if (!actor || !game::IsNffFollower(actor)) {
                    Notify("Not an NFF follower");
                    return;
                }
                const auto result = eng.SetSkillFocus(actor->GetFormID(), skill);
                if (result == "bad") {
                    Notify("Unknown skill");
                    return;
                }
                if (result.empty()) {
                    Notify("Could not set focus skill");
                    return;
                }
                SendState();
                return;
            }
            if (cmd == "dispatch") {
                const auto err = mission::Engine::Get().ActivatePendingMissions();
                if (err != "ok") {
                    Notify(err);
                    SendState();
                    return;
                }
                CloseBoard();
                return;
            }
            if (cmd == "close") {
                CloseBoard();
                return;
            }
            if (cmd == "capturePortrait") {
                const auto id = ParseFormId(req.text);
                auto* actor = id ? game::ActorByFormId(id) : nullptr;
                if (!actor || !game::IsNffFollower(actor)) {
                    Notify("Not an NFF follower");
                    return;
                }
                if (!portrait::CanCaptureNearPlayer(actor)) {
                    Notify("Follower must be in the same cell or worldspace");
                    return;
                }
                // Exit board UI mode first so MagelightFocus finishes tearing down before Present capture.
                CloseBoard();
                portrait::RequestReopenBoardAfterReview();
                const RE::FormID formId = actor->GetFormID();
                SKSE::GetTaskInterface()->AddTask([formId] {
                    auto* target = game::ActorByFormId(formId);
                    if (!target || !game::IsNffFollower(target)) {
                        Notify("Follower no longer available for portrait");
                        return;
                    }
                    std::string error;
                    if (!portrait::CaptureActor(target, error)) {
                        Notify(error.empty() ? "Could not capture portrait" : error);
                    }
                });
                return;
            }
            if (cmd == "listBoothPoses") {
                PushBoothPoses();
                return;
            }
            if (cmd == "scanBoothPoses") {
                PushPoseScan();
                return;
            }
            if (cmd == "saveBoothPoses") {
                // No push after a good save: the page may already be ahead of this one.
                const auto j = nlohmann::json::parse(req.text, nullptr, false);
                if (!j.is_object() ||
                    !portrait::SavePoseConfig(portrait::PoseConfigPath(), portrait::PoseConfigFromJson(j))) {
                    logger::error("Could not save {}", portrait::PoseConfigPath().string());
                    Notify("Could not save the booth poses");
                    PushBoothPoses();
                }
                return;
            }
            if (cmd == "findStuckCopies") {
                PushStuckCopies(portrait::Stage::Get().FindStuckCopies());
                return;
            }
            if (cmd == "removeStuckCopies") {
                const auto j = nlohmann::json::parse(req.text, nullptr, false);
                std::vector<RE::FormID> ids;
                if (j.is_array()) {
                    for (const auto& id : j) {
                        if (id.is_number_unsigned()) {
                            ids.push_back(id.get<RE::FormID>());
                        }
                    }
                }
                const auto removed = portrait::Stage::Get().RemoveStuckCopies(ids);
                Notify(removed == 1 ? "Removed 1 stuck photo copy"
                                    : std::format("Removed {} stuck photo copies", removed));
                return;
            }
            if (cmd == "listPortraits") {
                const auto id = ParseFormId(req.text);
                PushPortraitList(StemForFormId(id));
                return;
            }
            if (cmd == "deletePortrait") {
                std::uint32_t id = 0;
                std::string entryId;
                try {
                    const auto j = nlohmann::json::parse(req.text.empty() ? "{}" : req.text);
                    id = j.value("formId", 0u);
                    if (id == 0 && j.contains("formId") && j["formId"].is_string()) {
                        id = ParseFormId(j["formId"].get<std::string>());
                    }
                    entryId = j.value("id", "");
                } catch (...) {
                    Notify("Could not delete portrait");
                    return;
                }
                const auto stem = StemForFormId(id);
                if (stem.empty() || !portrait::DeleteEntry(portrait::ActiveRoot(), stem, entryId)) {
                    Notify("Portrait not found");
                }
                PushPortraitList(stem);
                // Refresh roster mtimes so the card shot updates after deleting latest.
                SendState();
                return;
            }
            if (cmd == "listPlayerConsumables") {
                std::string offerId;
                std::string missionId;
                std::uint32_t memberId = 0;
                try {
                    const auto j = nlohmann::json::parse(req.text.empty() ? "{}" : req.text);
                    offerId = j.value("offerId", "");
                    missionId = j.value("missionId", "");
                    memberId = j.value("memberFormId", 0u);
                } catch (...) {
                }
                if (offerId.empty()) {
                    offerId = req.offerId;
                }
                if (missionId.empty()) {
                    missionId = req.missionId;
                }
                if (g_view && g_mod.v4()) {
                    const auto list = eng.ListPlayerConsumables(offerId, missionId, memberId);
                    const auto script = std::format(
                        "window.__nffa && window.__nffa.setPlayerConsumables && window.__nffa.setPlayerConsumables({})",
                        DumpJson(list));
                    g_mod.v4()->InvokeJS(g_view, script.c_str());
                }
                return;
            }
            if (cmd == "setConsumable" || cmd == "clearConsumable") {
                std::string offerId;
                std::string missionId;
                std::uint32_t memberId = 0;
                std::string plugin;
                std::uint32_t localId = 0;
                std::uint32_t formId = 0;
                std::string treatMut;
                try {
                    const auto j = nlohmann::json::parse(req.text.empty() ? "{}" : req.text);
                    treatMut = j.value("treatMut", "");
                    offerId = j.value("offerId", req.offerId);
                    missionId = j.value("missionId", req.missionId);
                    memberId = j.value("memberFormId", 0u);
                    if (memberId == 0 && j.contains("memberFormId") && j["memberFormId"].is_string()) {
                        memberId = ParseFormId(j["memberFormId"].get<std::string>());
                    }
                    plugin = j.value("plugin", "");
                    if (j.contains("localId")) {
                        if (j["localId"].is_string()) {
                            localId = static_cast<std::uint32_t>(
                                          std::stoul(j["localId"].get<std::string>(), nullptr, 0)) &
                                      0xFFFFFFu;
                        } else {
                            localId = j.value("localId", 0u) & 0xFFFFFFu;
                        }
                    }
                    if (j.contains("formId")) {
                        if (j["formId"].is_string()) {
                            formId = ParseFormId(j["formId"].get<std::string>());
                        } else {
                            formId = j.value("formId", 0u);
                        }
                    }
                } catch (...) {
                    Notify(cmd == "setConsumable" ? "Could not pack supply" : "Could not clear supply");
                    return;
                }
                const auto err = cmd == "setConsumable"
                                     ? eng.SetConsumable(offerId, missionId, memberId, plugin, localId, formId, treatMut)
                                     : eng.ClearConsumable(offerId, missionId, memberId);
                if (err != "ok") {
                    Notify(err);
                }
                SendState();
                return;
            }
            if (cmd == "releaseDraftConsumables") {
                eng.ReleaseDraftConsumables();
                SendState();
                return;
            }
            if (cmd == "getPlayerGear") {
                PushPlayerGearJson(ParseFormId(req.text));
                return;
            }
            if (cmd == "getOutfitKit") {
                PushOutfitKitJson(ParseFormId(req.text));
                return;
            }
            if (cmd == "sendKit" || cmd == "recallKit" || cmd == "pinKit") {
                std::uint32_t followerId = 0;
                std::uint32_t itemId = 0;
                std::string copy;
                std::int32_t count = 1;
                bool pin = false;
                try {
                    const auto j = nlohmann::json::parse(req.text.empty() ? "{}" : req.text);
                    pin = j.value("pin", false);
                    followerId = j.value("formId", 0u);
                    if (followerId == 0 && j.contains("formId") && j["formId"].is_string()) {
                        followerId = ParseFormId(j["formId"].get<std::string>());
                    }
                    itemId = j.value("itemFormId", 0u);
                    if (itemId == 0 && j.contains("itemFormId") && j["itemFormId"].is_string()) {
                        itemId = static_cast<std::uint32_t>(std::strtoul(j["itemFormId"].get<std::string>().c_str(),
                                                                         nullptr, 0));
                    }
                    if (itemId == 0 && j.contains("plugin") && j.contains("localId")) {
                        model::FormRef ref;
                        ref.plugin = j.value("plugin", "");
                        if (j["localId"].is_string()) {
                            ref.localId = static_cast<std::uint32_t>(
                                              std::stoul(j["localId"].get<std::string>(), nullptr, 0)) &
                                          0xFFFFFFu;
                        } else {
                            ref.localId = j.value("localId", 0u) & 0xFFFFFFu;
                        }
                        itemId = model::ResolveRuntimeId(ref);
                    }
                    copy = j.value("copy", "");
                    count = j.value("count", 1);
                } catch (...) {
                    Notify(cmd == "sendKit"  ? "Could not send kit piece"
                           : cmd == "pinKit" ? "Could not lock kit piece"
                                             : "Could not recall kit piece");
                    return;
                }
                if (KitLocked(followerId)) {
                    return;
                }
                bool needsRefresh = false;
                const auto result =
                    cmd == "sendKit"  ? game::SendToAdventureKit(followerId, itemId, copy, count)
                    : cmd == "pinKit" ? game::SetGearPin({ followerId, itemId, copy }, pin, needsRefresh)
                                      : game::RecallFromAdventureKit(followerId, itemId, copy, count, needsRefresh);
                const bool changed =
                    result == "ok" || result.rfind("Sent to", 0) == 0 || result.rfind("Recalled", 0) == 0;
                if (result != "ok") {
                    Notify(result.c_str());
                }
                if (cmd == "sendKit") {
                    PushPlayerGearJson(followerId);
                }
                if (!changed) {
                    SendState();
                    PushOutfitKitJson(followerId);
                    return;
                }
                if (cmd != "pinKit") {
                    eng.CountStat(followerId, cmd == "sendKit" ? "gearGiven" : "gearTaken");
                }
                auto* follower = game::ActorByFormId(followerId);
                auto* movedForm = RE::TESForm::LookupByID(itemId);
                // Rebuild Normal outfit only when armor landed in the chest (weapons stay in inv).
                const bool dressChest = follower && game::HasNormalOutfitChest(follower) && movedForm &&
                                        movedForm->As<RE::TESObjectARMO>() && (cmd == "sendKit" || needsRefresh);
                if (dressChest) {
                    game::RefreshAdventureOutfit(followerId, [followerId](std::string refresh) {
                        game::RunOnGame([followerId, refresh = std::move(refresh)] {
                            if (refresh.rfind("ok", 0) == 0) {
                                Notify("Adventure outfit applied");
                            } else {
                                Notify(refresh.c_str());
                            }
                            SendState();
                            PushOutfitKitJson(followerId);
                            PushPlayerGearJson(followerId);
                        });
                    });
                } else {
                    SendState();
                    PushOutfitKitJson(followerId);
                }
                return;
            }
            if (cmd == "keepBestKit") {
                std::uint32_t id = 0;
                try {
                    const auto j = nlohmann::json::parse(req.text.empty() ? "{}" : req.text);
                    id = j.value("formId", 0u);
                    if (id == 0 && j.contains("formId") && j["formId"].is_string()) {
                        id = ParseFormId(j["formId"].get<std::string>());
                    }
                } catch (...) {
                    id = ParseFormId(req.text);
                }
                if (id == 0) {
                    Notify("Could not trim adventure kit");
                    return;
                }
                if (KitLocked(id)) {
                    return;
                }
                std::int32_t returned = 0;
                bool needsRefresh = false;
                const auto result = game::KeepBestAndReturnUnused(id, returned, needsRefresh);
                Notify(result.c_str());
                PushPlayerGearJson(id);
                if (needsRefresh) {
                    game::RefreshAdventureOutfit(id, [id](std::string refresh) {
                        game::RunOnGame([id, refresh = std::move(refresh)] {
                            if (refresh.rfind("ok", 0) == 0) {
                                Notify("Adventure outfit applied");
                            } else {
                                Notify(refresh.c_str());
                            }
                            SendState();
                            PushOutfitKitJson(id);
                        });
                    });
                } else {
                    SendState();
                    PushOutfitKitJson(id);
                }
                return;
            }
            if (cmd == "refreshOutfit") {
                std::uint32_t id = 0;
                try {
                    const auto j = nlohmann::json::parse(req.text.empty() ? "{}" : req.text);
                    if (j.is_object()) {
                        id = j.value("formId", 0u);
                        if (id == 0 && j.contains("formId") && j["formId"].is_string()) {
                            id = ParseFormId(j["formId"].get<std::string>());
                        }
                    } else if (j.is_number_unsigned() || j.is_number_integer()) {
                        id = j.get<std::uint32_t>();
                    } else if (j.is_string()) {
                        id = ParseFormId(j.get<std::string>());
                    }
                } catch (...) {
                    id = ParseFormId(req.text);
                }
                if (id == 0) {
                    Notify("Could not refresh adventure outfit");
                    return;
                }
                if (KitLocked(id)) {
                    return;
                }
                game::RefreshAdventureOutfit(id, [id](std::string result) {
                    game::RunOnGame([id, result = std::move(result)] {
                        if (result.rfind("ok", 0) == 0) {
                            Notify("Adventure outfit applied");
                        } else {
                            Notify(result.c_str());
                        }
                        SendState();
                        PushOutfitKitJson(id);
                    });
                });
                return;
            }
        }

        void OnJs(const char* /*listener*/, const char* arg) {
            Request req;
            try {
                nlohmann::json msg = nlohmann::json::parse(arg && arg[0] ? arg : "{}");
                req.cmd = msg.value("cmd", msg.value("n", ""));
                const auto payload = msg.contains("a") ? msg["a"] : msg.value("payload", nlohmann::json());
                req.text = payload.is_string() ? payload.get<std::string>() : payload.dump();

                if (req.cmd == "preview" || req.cmd == "previewPending" || req.cmd == "start" ||
                    req.cmd == "updatePending" || req.cmd == "forceComplete") {
                    nlohmann::json j = payload.is_string() ? nlohmann::json::parse(payload.get<std::string>()) : payload;
                    req.offerId = j.value("offerId", "");
                    req.members = j.value("members", std::vector<std::uint32_t>{});
                    req.missionId = j.value("missionId", j.value("id", ""));
                    req.success = j.value("success", true);
                }
                if (req.cmd == "recall" && !payload.is_string()) {
                    req.text.clear();
                }
            } catch (const std::exception& e) {
                logger::error("Board JS handler error: {}", e.what());
                return;
            }
            if (req.cmd.empty()) {
                return;
            }

            game::PostFromMagelight(g_mod.v4(), [req]() {
                try {
                    Handle(req);
                } catch (const std::exception& e) {
                    logger::error("Board command '{}' failed: {}", req.cmd, e.what());
                } catch (...) {
                    logger::error("Board command '{}' failed", req.cmd);
                }
            });
        }
    }

    namespace {
        // Set once the board has been opened in game: before that there is no state to send.
        std::atomic<bool> g_everOpened{ false };

        // Fires on every page load, including a RebuildViewAtScale: the new page has no data yet.
        void OnBoardDomReady(MAGELIGHT_API::ViewId) {
            if (!g_everOpened) {
                return;
            }
            game::PostFromMagelight(g_mod.v4(), [] {
                if (auto* ui = RE::UI::GetSingleton()) {
                    if (ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME) || ui->IsMenuOpen(RE::MainMenu::MENU_NAME)) {
                        return;
                    }
                }
                SendState();
            });
        }
    }

    bool InitMagelight() {
        UiSettings::Get().Load();
        if (!g_mod.acquire("NFFAdventures", "NFF Adventures", 0, 16, 0)) {
            logger::warn("Magelight UI 0.16.0+ not present — board disabled");
            return false;
        }
        const std::string page = PagePath();
        g_view = g_mod.createView("board", page.c_str(), MAGELIGHT_API::Layer::Panel, { .fullscreen = true, .onDomReady = &OnBoardDomReady });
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
            // No onClose activate: pending teams stay staged until Dispatch.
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
            // Queue: Accept-after-portrait calls OpenBoard in the same tick as review
            // ExitUIMode; without Queue, Magelight refuses ("held by NFFAdventuresBooth")
            // and the board paints with uiMode=false — game looks hung.
            g_everOpened = true;
            // Before the first show this only sets the load scale; same scale is a no-op.
            ApplyViewScale(g_mod.v4(), g_view, "board");
            g_mod.v4()->RequestUIMode(g_view, MAGELIGHT_API::kUIModeFlagQueue);
            g_mod.v4()->ShowView(g_view, true);
        }
        if (eng.TutorialStep() == 10) {
            eng.SetTutorialStep(20);
            game::NotifyMainQuest("OnBoardOpened");
        }
        eng.ReloadScoring();
        if (g_mod.v4()) {
            g_mod.v4()->InvokeJS(g_view, "window.__nffa && window.__nffa.onOpen && window.__nffa.onOpen()");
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
