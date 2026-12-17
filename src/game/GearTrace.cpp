#include "game/GearTrace.h"

#ifdef NFFADVENTURES_DEBUG

#include "Debug.h"
#include "game/Nff.h"
#include "game/OutfitKit.h"
#include "game/Park.h"
#include "game/Task.h"

#include <spdlog/sinks/rotating_file_sink.h>

#include <atomic>
#include <chrono>
#include <format>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>

namespace nffa::game {
    namespace {
        using Clock = std::chrono::steady_clock;
        using Slot = RE::BGSBipedObjectForm::BipedObjectSlot;

        constexpr auto kWatchEvery = std::chrono::seconds(2);
        constexpr std::size_t kMaxStrangers = 4096;

        struct Seen {
            std::string status;
            std::string context;
            bool notDrawnOnce = false;  // a body being rebuilt looks the same for a moment
        };
        struct Stranger {
            std::uint64_t callerId = 0;
            int before = 0;
            int after = 0;
            Clock::time_point at;
        };

        std::shared_ptr<spdlog::logger> g_log;
        // Guards the maps only. Never call into the game while holding it.
        std::mutex g_mx;
        std::unordered_set<RE::FormID> g_known;
        std::unordered_map<RE::FormID, Seen> g_seen;
        std::unordered_map<RE::FormID, std::string> g_lastDress;
        // Dressed by the engine while they didn't count as followers.
        std::unordered_map<RE::FormID, Stranger> g_strangers;
        std::unordered_map<std::string, int> g_stacks;
        std::atomic_bool g_watchQueued = false;

        // Placed copies (portrait clones) come and go, and share their original's factions.
        bool IsTemporary(RE::FormID id) { return id >= 0xFF000000; }

        bool IsTracked(RE::Actor* actor) {
            if (!actor || actor->IsPlayerRef() || IsTemporary(actor->GetFormID())) {
                return false;
            }
            {
                std::lock_guard lock(g_mx);
                if (g_known.contains(actor->GetFormID())) {
                    return true;
                }
            }
            return IsNffFollower(actor);
        }

        std::string NameOf(RE::Actor* actor) {
            const char* name = actor->GetDisplayFullName();
            return std::format("{:08X} {}", actor->GetFormID(), name && name[0] ? name : "?");
        }

        struct Worn {
            int count = 0;
            RE::TESObjectARMO* body = nullptr;
        };

        // Reads the worn markers without creating or changing inventory data.
        Worn ReadWorn(RE::TESObjectREFR* ref) {
            Worn out;
            const auto* extra = ref ? ref->extraList.GetByType<RE::ExtraContainerChanges>() : nullptr;
            const auto* changes = extra ? extra->changes : nullptr;
            if (!changes || !changes->entryList) {
                return out;
            }
            for (const auto* entry : *changes->entryList) {
                auto* armor = entry && entry->object ? entry->object->As<RE::TESObjectARMO>() : nullptr;
                if (!armor || !entry->IsWorn()) {
                    continue;
                }
                ++out.count;
                if (armor->GetSlotMask().any(Slot::kBody)) {
                    out.body = armor;
                }
            }
            return out;
        }

        struct Carried {
            int count = 0;
            bool body = false;
        };

        Carried ReadCarried(RE::Actor* actor) {
            Carried out;
            const auto inv = actor->GetInventory([](RE::TESBoundObject& o) { return o.IsArmor(); });
            for (const auto& [form, pair] : inv) {
                const auto* armor = form && pair.first > 0 ? form->As<RE::TESObjectARMO>() : nullptr;
                if (armor) {
                    ++out.count;
                    out.body = out.body || armor->GetSlotMask().any(Slot::kBody);
                }
            }
            return out;
        }

        // Marked as worn, but their loaded body shows something else there (or nothing).
        bool BodyNotDrawn(RE::Actor* actor, const RE::TESObjectARMO* body) {
            if (!body || !actor->Is3DLoaded()) {
                return false;
            }
            const auto& biped = actor->GetCurrentBiped();
            if (!biped) {
                return true;
            }
            const auto& shown = biped->objects[RE::BIPED_OBJECTS::kBody];
            return shown.item != body || !shown.partClone;
        }

        std::string StatusOf(RE::Actor* actor, bool& notDrawn) {
            const auto worn = ReadWorn(actor);
            notDrawn = false;
            if (worn.body) {
                notDrawn = BodyNotDrawn(actor, worn.body);
                return "DRESSED";
            }
            const auto carried = ReadCarried(actor);
            if (worn.count == 0) {
                return carried.count > 0 ? "BARE" : "NOTHING CARRIED";
            }
            return carried.body ? "BODY PIECE OFF" : "NO BODY PIECE";
        }

        bool IsBad(const std::string& status) {
            return status == "BARE" || status == "NOTHING CARRIED" || status == "NOT DRAWN";
        }

        std::string ContextOf(RE::Actor* actor) {
            const auto* race = actor->GetRace();
            const auto* npc = actor->GetActorBase();
            const auto* outfit = npc ? npc->defaultOutfit : nullptr;
            const auto* state = actor->AsActorState();
            return std::format("teammate={} follower={} nffOutfitSlot={} chest={} parked={} inHold={} loaded={} "
                               "disabled={} race={:08X} sleepState={} defaultOutfit={:08X}({} items)",
                actor->IsPlayerTeammate(), IsNffFollower(actor), FollowerSlot(actor),
                NormalOutfitChest(actor) != nullptr, IsParked(actor->GetFormID()), IsInHoldingCell(actor),
                actor->Is3DLoaded(), actor->IsDisabled(), race ? race->GetFormID() : 0,
                state ? static_cast<int>(state->GetSitSleepState()) : -1, outfit ? outfit->GetFormID() : 0,
                outfit ? outfit->outfitItems.size() : 0);
        }

        std::string Snapshot(RE::Actor* actor, const std::string& status) {
            const auto worn = ReadWorn(actor);
            const auto* cell = actor->GetParentCell();
            const auto* pack = actor->GetCurrentPackage();
            return std::format("{} | worn={} body={} carried={} | {} pending={} cell={:08X} package={:08X}", status,
                worn.count, worn.body ? worn.body->GetName() : "none", ReadCarried(actor).count, ContextOf(actor),
                IsOutfitPending(actor), cell ? cell->GetFormID() : 0, pack ? pack->GetFormID() : 0);
        }

        // "module+offset" from the caller outwards. Each distinct stack is written out once.
        std::string StackTag() {
            void* frames[28]{};
            const auto count = CaptureStackBackTrace(2, static_cast<DWORD>(std::size(frames)), frames, nullptr);
            std::string text;
            for (USHORT i = 0; i < count; ++i) {
                HMODULE module = nullptr;
                char path[MAX_PATH]{};
                if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                        static_cast<LPCSTR>(frames[i]), &module) ||
                    !GetModuleFileNameA(module, path, MAX_PATH)) {
                    text += " ?";
                    continue;
                }
                std::string_view name(path);
                name = name.substr(name.find_last_of("\\/") + 1);
                text += std::format(" {}+{:X}", name,
                    reinterpret_cast<std::uintptr_t>(frames[i]) - reinterpret_cast<std::uintptr_t>(module));
            }
            int number = 0;
            bool isNew = false;
            {
                std::lock_guard lock(g_mx);
                const auto [it, added] = g_stacks.try_emplace(text, static_cast<int>(g_stacks.size()) + 1);
                number = it->second;
                isNew = added;
            }
            if (isNew) {
                g_log->info("stack #{}:{}", number, text);
            }
            return std::format("stack #{}", number);
        }

        class EquipSink final : public RE::BSTEventSink<RE::TESEquipEvent> {
        public:
            static EquipSink& Get() {
                static EquipSink s;
                return s;
            }

            // Runs on whichever thread changed the gear, partway through: don't read their inventory here.
            RE::BSEventNotifyControl ProcessEvent(const RE::TESEquipEvent* ev,
                RE::BSTEventSource<RE::TESEquipEvent>*) override {
                auto* actor = ev && ev->actor ? ev->actor->As<RE::Actor>() : nullptr;
                if (!IsTracked(actor)) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                const auto* armor = RE::TESForm::LookupByID<RE::TESObjectARMO>(ev->baseObject);
                if (armor) {
                    g_log->info("{}: {} {:08X} {} (teammate={}) {}", NameOf(actor), ev->equipped ? "on " : "OFF",
                        armor->GetFormID(), armor->GetName(), actor->IsPlayerTeammate(), StackTag());
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };

        class ResetSink final : public RE::BSTEventSink<RE::TESResetEvent> {
        public:
            static ResetSink& Get() {
                static ResetSink s;
                return s;
            }

            RE::BSEventNotifyControl ProcessEvent(const RE::TESResetEvent* ev,
                RE::BSTEventSource<RE::TESResetEvent>*) override {
                auto* actor = ev && ev->object ? ev->object->As<RE::Actor>() : nullptr;
                if (IsTracked(actor)) {
                    g_log->info("{}: RESET by the game (cell reset or script)", NameOf(actor));
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };

        std::vector<RE::Actor*> TrackedActors() {
            for (auto* actor : EnumerateStoredFollowers()) {
                if (!IsTemporary(actor->GetFormID())) {
                    std::lock_guard lock(g_mx);
                    g_known.insert(actor->GetFormID());
                }
            }
            std::vector<RE::FormID> ids;
            {
                std::lock_guard lock(g_mx);
                ids.assign(g_known.begin(), g_known.end());
            }
            std::vector<RE::Actor*> out;
            for (const auto id : ids) {
                if (auto* actor = ActorByFormId(id); actor && !actor->IsDead()) {
                    out.push_back(actor);
                }
            }
            return out;
        }

        bool InGame() {
            auto* ui = RE::UI::GetSingleton();
            auto* player = RE::PlayerCharacter::GetSingleton();
            return ui && player && player->GetParentCell() && !ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME) &&
                   !ui->IsMenuOpen(RE::MainMenu::MENU_NAME);
        }

        // Logs a follower only when something changed since the last look.
        void Watch(RE::Actor* actor) {
            const auto id = actor->GetFormID();
            bool notDrawn = false;
            auto status = StatusOf(actor, notDrawn);
            const auto context = ContextOf(actor);

            std::optional<Seen> before;
            std::optional<Stranger> stranger;
            {
                std::lock_guard lock(g_mx);
                if (const auto it = g_seen.find(id); it != g_seen.end()) {
                    before = it->second;
                } else if (const auto s = g_strangers.find(id); s != g_strangers.end()) {
                    stranger = s->second;
                }
                if (notDrawn && before && before->notDrawnOnce) {
                    status = "NOT DRAWN";
                }
                g_seen[id] = { status, context, notDrawn };
            }
            if (stranger) {
                g_log->warn("{}: the engine dressed them {:.1f}s before they counted as a follower (caller {}, "
                            "worn {} -> {})",
                    NameOf(actor), std::chrono::duration<float>(Clock::now() - stranger->at).count(),
                    stranger->callerId, stranger->before, stranger->after);
            }
            if (before && before->status == status && before->context == context) {
                return;
            }
            const bool changed = !before || before->status != status;
            const auto was = !before ? std::string("first look") : changed ? "was " + before->status : "same gear";
            g_log->info("{}: [{}] {}", NameOf(actor), was, Snapshot(actor, status));
            if (changed && IsBad(status)) {
                g_log->warn("{}: >>> {} ({})", NameOf(actor), status, was);
                logger::warn("GearTrace: {} is {} ({}), see NFFAdventures-gear.log", NameOf(actor), status, was);
            }
        }

        void WatchAll() {
            if (!InGame()) {
                return;
            }
            for (auto* actor : TrackedActors()) {
                Watch(actor);
            }
        }

        // Engine::Tick only runs every quarter of a game hour, too rarely to see what came first.
        void StartWatching() {
            std::thread([] {
                for (;;) {
                    std::this_thread::sleep_for(kWatchEvery);
                    if (!g_watchQueued.exchange(true)) {
                        RunOnGame([] {
                            WatchAll();
                            g_watchQueued = false;
                        });
                    }
                }
            }).detach();
        }
    }

    void InitGearTrace() {
        if (g_log) {
            return;
        }
        const auto dir = SKSE::log::log_directory();
        if (!dir) {
            return;
        }
        try {
            auto sink = std::make_shared<spdlog::sinks::rotating_file_sink_mt>(
                (*dir / "NFFAdventures-gear.log").string(), 5 * 1024 * 1024, 3);
            auto log = std::make_shared<spdlog::logger>("gear", std::move(sink));
            log->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%t] [%L] %v");
            log->flush_on(spdlog::level::info);
            g_log = std::move(log);
        } catch (const std::exception& e) {
            logger::warn("GearTrace: no log file ({})", e.what());
            return;
        }
        g_log->info("======== game started, runtime {}", REL::Module::get().version().string("."));
        if (auto* src = RE::ScriptEventSourceHolder::GetSingleton()) {
            src->AddEventSink<RE::TESEquipEvent>(&EquipSink::Get());
            src->AddEventSink<RE::TESResetEvent>(&ResetSink::Get());
        }
        StartWatching();
        logger::info("GearTrace: writing NFFAdventures-gear.log");
    }

    void GearTraceBeforeLoad() {
        if (!g_log) {
            return;
        }
        g_log->info("======== loading a save");
        std::lock_guard lock(g_mx);
        g_seen.clear();
        g_lastDress.clear();
        g_strangers.clear();
    }

    void GearTraceAudit(std::string_view when) {
        if (!g_log) {
            return;
        }
        int total = 0;
        int bad = 0;
        for (auto* actor : TrackedActors()) {
            bool notDrawn = false;
            const auto status = StatusOf(actor, notDrawn);
            ++total;
            if (IsBad(status)) {
                ++bad;
                g_log->info("{}: [{}] {}", NameOf(actor), when, Snapshot(actor, status));
            }
        }
        g_log->info("-------- {}: {} of {} followers wear nothing", when, bad, total);
    }

    void TraceGear(RE::Actor* actor, std::string_view when) {
        if (!g_log || !actor || IsTemporary(actor->GetFormID())) {
            return;
        }
        {
            std::lock_guard lock(g_mx);
            g_known.insert(actor->GetFormID());
        }
        bool notDrawn = false;
        const auto status = StatusOf(actor, notDrawn);
        g_log->info("{}: [{}] {}", NameOf(actor), when, Snapshot(actor, status));
    }

    int CountWornArmor(RE::TESObjectREFR* ref) { return ReadWorn(ref).count; }

    void TraceDress(RE::TESObjectREFR* ref, std::uint64_t callerId, const char* caller, bool kept, int wornBefore) {
        auto* actor = g_log && ref ? ref->As<RE::Actor>() : nullptr;
        if (!actor || actor->IsPlayerRef() || IsTemporary(actor->GetFormID())) {
            return;
        }
        const auto id = actor->GetFormID();
        const int after = CountWornArmor(ref);
        if (!IsTracked(actor)) {
            std::lock_guard lock(g_mx);
            if (g_strangers.size() < kMaxStrangers || g_strangers.contains(id)) {
                g_strangers[id] = { callerId, wornBefore, after, Clock::now() };
            }
            return;
        }
        const auto line = std::format("engine re-dress from '{}' ({}): {}, worn {} -> {} (teammate={} follower={} "
                                      "nffOutfitSlot={})",
            caller, callerId, kept ? "SKIPPED by KeepGear" : "allowed", wornBefore, after, actor->IsPlayerTeammate(),
            IsNffFollower(actor), FollowerSlot(actor));
        {
            std::lock_guard lock(g_mx);
            auto& last = g_lastDress[id];
            if (last == line) {
                return;  // packages can ask every few seconds
            }
            last = line;
        }
        g_log->info("{}: {}", NameOf(actor), line);
        if (kept && wornBefore == 0) {
            g_log->warn("{}: >>> KeepGear kept them with nothing on", NameOf(actor));
        }
    }
}

#endif
