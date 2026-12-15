#include "game/OutfitKit.h"

#include "Debug.h"
#include "game/Nff.h"
#include "game/Task.h"
#include "mission/GearLoot.h"
#include "mission/Score.h"
#include "mission/Scoring.h"
#include "model/FormRef.h"
#include "model/Slots.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <format>
#include <mutex>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace nffa::game {
    namespace {
        constexpr RE::FormID kMainQuest = 0x801;
        constexpr const char* kEsp = "NFFAdventures.esp";
        constexpr const char* kMainScript = "nffa_MainQuest";

        bool IsFavoritedOnPlayer(RE::TESBoundObject* obj) {
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (!player || !obj) {
                return false;
            }
            auto* changes = player->GetInventoryChanges();
            if (!changes || !changes->entryList) {
                return false;
            }
            for (auto* entry : *changes->entryList) {
                if (entry && entry->object == obj && entry->IsFavorited()) {
                    return true;
                }
            }
            return false;
        }

        bool IsWornByPlayer(RE::TESBoundObject* obj) {
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (!player || !obj) {
                return false;
            }
            if (auto* armor = obj->As<RE::TESObjectARMO>()) {
                using Slot = RE::BGSBipedObjectForm::BipedObjectSlot;
                const auto mask = static_cast<std::uint32_t>(armor->GetSlotMask().get());
                for (std::uint32_t bit = 0; bit < 32; ++bit) {
                    if ((mask & (1u << bit)) == 0) {
                        continue;
                    }
                    // GetWornArmor wants a biped bitmask (1<<bit), not a BIPED_OBJECT index.
                    if (player->GetWornArmor(static_cast<Slot>(1u << bit)) == armor) {
                        return true;
                    }
                }
                return false;
            }
            if (obj->As<RE::TESObjectWEAP>()) {
                return player->GetEquippedObject(true) == obj || player->GetEquippedObject(false) == obj;
            }
            return false;
        }

        bool IsSendableGear(RE::TESForm* form) {
            if (!form) {
                return false;
            }
            if (auto* armor = form->As<RE::TESObjectARMO>()) {
                if (!armor->GetPlayable()) {
                    return false;
                }
                if (static_cast<std::uint32_t>(armor->GetSlotMask().get()) == 0) {
                    return false;
                }
                return true;
            }
            if (auto* weap = form->As<RE::TESObjectWEAP>()) {
                return weap->GetPlayable();
            }
            return false;
        }

        const char* GearKind(RE::TESForm* form) {
            if (form && form->As<RE::TESObjectARMO>()) {
                return "Armor";
            }
            if (form && form->As<RE::TESObjectWEAP>()) {
                return "Weapon";
            }
            return "Gear";
        }

        const char* GearTypeName(const RE::TESForm* form) {
            if (const auto* armor = form->As<RE::TESObjectARMO>()) {
                constexpr auto kJewelry = mission::SlotBit(35) | mission::SlotBit(36);
                const auto mask = static_cast<std::uint32_t>(armor->GetSlotMask().get());
                if (mask != 0 && (mask & ~kJewelry) == 0) {
                    return "Jewelry";
                }
            }
            switch (mission::GearClassOf(form)) {
            case mission::GearClass::HeavyArmor:
                return "Heavy armor";
            case mission::GearClass::LightArmor:
                return "Light armor";
            case mission::GearClass::Shield:
                return "Shield";
            case mission::GearClass::OneHanded:
                return "One-handed";
            case mission::GearClass::TwoHanded:
                return "Two-handed";
            case mission::GearClass::Bow:
                return "Bow";
            case mission::GearClass::Staff:
                return "Staff";
            default:
                return "Clothing";
            }
        }

        bool TakesBothHands(const RE::TESForm* form) {
            const auto cls = mission::GearClassOf(form);
            return cls == mission::GearClass::TwoHanded || cls == mission::GearClass::Bow;
        }

        // Power of everything they would take off to use this.
        float ReplacedValue(const mission::Kit& worn, const RE::TESForm* form) {
            float replaced = 0.0f;
            const auto* armor = form->As<RE::TESObjectARMO>();
            const bool shield = armor && armor->IsShield();
            if (armor) {
                const auto mask = static_cast<std::uint32_t>(armor->GetSlotMask().get());
                for (const auto& copy : worn.armor) {
                    if ((static_cast<std::uint32_t>(copy.form->GetSlotMask().get()) & mask) != 0) {
                        replaced += copy.value;
                    }
                }
                if (!shield) {
                    return replaced;
                }
            }
            if (!armor && TakesBothHands(form)) {
                for (const auto& copy : worn.weapons) {
                    replaced += copy.value;
                }
                for (const auto& copy : worn.armor) {
                    replaced += copy.form->IsShield() ? copy.value : 0.0f;
                }
                return replaced;
            }
            float hand = 0.0f;
            for (const auto& copy : worn.weapons) {
                // A shield only pushes out a weapon that needs both hands.
                if (!shield || TakesBothHands(copy.form)) {
                    hand = std::max(hand, copy.value);
                }
            }
            return replaced + hand;
        }

        // Whoever the rows are valued for.
        struct RowContext {
            mission::Wearer who;
            mission::Kit worn;
            bool hasActor = false;
            mission::GearScoring cfg = mission::CurrentScoring()->gear;

            explicit RowContext(RE::Actor* actor) {
                if (actor) {
                    hasActor = true;
                    who = mission::WearerOf(actor);
                    worn = mission::CollectWornKit(actor, NormalOutfitChest(actor));
                }
            }
        };

        nlohmann::json GearRow(RE::TESForm* form, std::int32_t count, const RE::InventoryEntryData* entry,
            const RowContext& ctx) {
            const auto values = mission::GearCopyValues(form, count, entry, ctx.who);
            const float value = values.empty() ? 0.0f : values.front();
            const auto ref = model::RefOf(form);
            const char* name = form->GetName();
            const auto* armor = form->As<RE::TESObjectARMO>();
            nlohmann::json row = {
                { "slots", armor ? model::SlotNames(static_cast<std::uint32_t>(armor->GetSlotMask().get()))
                                 : std::string{} },
                { "name", name && name[0] ? name : "Unknown" },
                { "kind", GearKind(form) },
                { "type", GearTypeName(form) },
                { "count", count },
                { "value", value },
                { "formId", form->GetFormID() },
                { "plugin", ref.plugin },
                { "localId", ref.localId },
            };
            if (ctx.hasActor) {
                row["suits"] = std::lround(mission::Suitability(mission::GearClassOf(form), ctx.who, ctx.cfg) * 100.0f);
                row["change"] = value - ReplacedValue(ctx.worn, form);
            }
            return row;
        }

        // Custom enchantments and tempering live on the copy, not the item.
        bool HasImprovedCopy(const RE::InventoryEntryData* entry) {
            if (entry && entry->extraLists) {
                for (const auto* list : *entry->extraLists) {
                    if (list && (list->HasType<RE::ExtraEnchantment>() || list->HasType<RE::ExtraHealth>())) {
                        return true;
                    }
                }
            }
            return false;
        }

        void SortGearRows(nlohmann::json& arr) {
            std::sort(arr.begin(), arr.end(), [](const nlohmann::json& a, const nlohmann::json& b) {
                const float va = a.value("value", 0.0f);
                const float vb = b.value("value", 0.0f);
                if (va != vb) {
                    return va > vb;
                }
                return a.value("name", "") < b.value("name", "");
            });
        }

        std::int32_t CountOn(RE::TESObjectREFR* container, RE::TESBoundObject* obj) {
            if (!container || !obj) {
                return 0;
            }
            const auto inv = container->GetInventory();
            if (const auto it = inv.find(obj); it != inv.end()) {
                return it->second.first;
            }
            return 0;
        }

        class StringCallback final : public RE::BSScript::IStackCallbackFunctor {
        public:
            explicit StringCallback(std::function<void(std::string)> cb) : cb_(std::move(cb)) {}

            void operator()(RE::BSScript::Variable result) override {
                std::string msg = "Refresh failed";
                if (result.GetType().IsString()) {
                    msg = std::string(result.GetString());
                } else if (result.GetType().IsBool()) {
                    msg = result.GetBool() ? "ok" : "Refresh failed";
                }
                if (cb_) {
                    cb_(std::move(msg));
                }
            }

            void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}

        private:
            std::function<void(std::string)> cb_;
        };

        void CallRefreshPapyrus(RE::Actor* actor, std::function<void(std::string)> done) {
            auto* data = RE::TESDataHandler::GetSingleton();
            auto* quest = data ? data->LookupForm<RE::TESQuest>(kMainQuest, kEsp) : nullptr;
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            if (!quest || !vm || !actor) {
                if (done) {
                    done("Outfit refresh unavailable");
                }
                return;
            }
            auto* policy = vm->GetObjectHandlePolicy();
            if (!policy) {
                if (done) {
                    done("Outfit refresh unavailable");
                }
                return;
            }
            const auto handle = policy->GetHandleForObject(quest->GetFormType(), quest);
            if (!handle || handle == static_cast<RE::VMHandle>(0)) {
                if (done) {
                    done("Outfit refresh unavailable");
                }
                return;
            }
            RE::BSTSmartPointer<RE::BSScript::Object> object;
            if (!vm->FindBoundObject(handle, kMainScript, object) || !object) {
                if (done) {
                    done("Outfit refresh unavailable");
                }
                return;
            }
            auto* args = RE::MakeFunctionArguments(static_cast<RE::Actor*>(actor));
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback(
                new StringCallback(done));
            if (!vm->DispatchMethodCall(object, "RefreshNormalOutfitFromChest", args, callback)) {
                logger::warn("OutfitKit: DispatchMethodCall RefreshNormalOutfitFromChest failed");
                if (done) {
                    done("Could not refresh adventure outfit");
                }
            }
        }

        // Armor kit storage: NFF Normal chest when present, otherwise the follower.
        RE::TESObjectREFR* ArmorKitContainer(RE::Actor* actor) {
            if (!actor) {
                return nullptr;
            }
            if (auto* chest = NormalOutfitChest(actor)) {
                return chest;
            }
            return actor;
        }

        // Weapons always live on the follower; armor uses the chest when present.
        RE::TESObjectREFR* KitContainerFor(RE::Actor* actor, RE::TESForm* form) {
            if (!actor || !form) {
                return nullptr;
            }
            if (form->As<RE::TESObjectWEAP>()) {
                return actor;
            }
            return ArmorKitContainer(actor);
        }

        // Move copies between containers with their extra data, so custom enchantments, tempering
        // and names survive. bestFirst picks improved copies first; otherwise plain ones go first.
        // Returns how many moved.
        std::int32_t MoveCopies(RE::TESObjectREFR* from, RE::TESObjectREFR* to, RE::TESBoundObject* bound,
                                std::int32_t count, bool bestFirst) {
            if (!from || !to || !bound) {
                return 0;
            }
            const auto reason = to->IsPlayerRef() ? RE::ITEM_REMOVE_REASON::kRemove
                                                  : RE::ITEM_REMOVE_REASON::kStoreInContainer;
            std::int32_t moved = 0;
            for (; moved < count; ++moved) {
                const auto inv = from->GetInventory([&](RE::TESBoundObject& obj) { return &obj == bound; });
                const auto it = inv.find(bound);
                if (it == inv.end() || it->second.first <= 0) {
                    break;
                }
                RE::ExtraDataList* pick = nullptr;
                int pickRank = 0;
                bool havePick = false;
                std::int32_t listed = 0;
                const auto consider = [&](RE::ExtraDataList* list, int rank) {
                    if (!havePick || (bestFirst ? rank > pickRank : rank < pickRank)) {
                        pick = list;
                        pickRank = rank;
                        havePick = true;
                    }
                };
                if (const auto& entry = it->second.second; entry && entry->extraLists) {
                    for (auto* list : *entry->extraLists) {
                        if (!list) {
                            continue;
                        }
                        listed += std::max(1, list->GetCount());
                        consider(list, (list->HasType<RE::ExtraEnchantment>() ? 2 : 0) +
                                           (list->HasType<RE::ExtraHealth>() ? 1 : 0));
                    }
                }
                if (it->second.first > listed) {
                    consider(nullptr, 0);
                }
                from->RemoveItem(bound, 1, reason, pick, to);
            }
            return moved;
        }

        // Equip the most improved copy. Not locked on, so NFF and other mods can still change it.
        void EquipGear(RE::Actor* actor, RE::TESBoundObject* obj) {
            auto* mgr = RE::ActorEquipManager::GetSingleton();
            if (!mgr || !actor || !obj) {
                return;
            }
            const auto inv = actor->GetInventory([&](RE::TESBoundObject& o) { return &o == obj; });
            const auto it = inv.find(obj);
            if (it == inv.end() || it->second.first <= 0) {
                return;
            }
            RE::ExtraDataList* pick = nullptr;
            int pickRank = 0;
            if (const auto& entry = it->second.second; entry && entry->extraLists) {
                for (auto* list : *entry->extraLists) {
                    const int rank = list ? (list->HasType<RE::ExtraEnchantment>() ? 2 : 0) +
                                                (list->HasType<RE::ExtraHealth>() ? 1 : 0)
                                          : 0;
                    if (rank > pickRank) {
                        pick = list;
                        pickRank = rank;
                    }
                }
            }
            mgr->EquipObject(actor, obj, pick, 1, nullptr, false, false, false, true);
        }

        // Is this piece worth more than whatever they would take off for it?
        bool IsUpgrade(RE::Actor* actor, RE::TESBoundObject* obj) {
            const auto inv = actor->GetInventory([&](RE::TESBoundObject& o) { return &o == obj; });
            const auto it = inv.find(obj);
            if (it == inv.end()) {
                return false;
            }
            const auto values = mission::GearCopyValues(obj, it->second.first, it->second.second.get(),
                mission::WearerOf(actor));
            if (values.empty()) {
                return false;
            }
            const auto worn = mission::CollectWornKit(actor, NormalOutfitChest(actor));
            return values.front() > ReplacedValue(worn, obj);
        }

        bool CanEquipNow(RE::Actor* actor) {
            return actor && actor->Is3DLoaded() && !actor->IsDead() && !actor->IsInCombat();
        }

        // --- Dressing from the Normal chest ---
        // One rebuild at a time per follower: overlapping runs interleave Revert/AddForm on the
        // same leveled list. Followers without 3D can't be dressed, so they wait for TickOutfits.
        struct DressJob {
            std::uint64_t token = 0;
            int attempts = 0;
            bool again = false;  // chest changed while running
            std::chrono::steady_clock::time_point started;
            std::function<void(std::string)> done;
        };
        constexpr int kMaxDressAttempts = 3;
        constexpr auto kDressTimeout = std::chrono::seconds(30);

        std::mutex g_dressMx;
        std::uint64_t g_dressToken = 0;
        std::unordered_map<RE::FormID, DressJob> g_dressing;
        std::unordered_map<RE::FormID, int> g_waiting;  // formId -> attempts so far
        // Inventory pieces to put on once the follower is loaded: follower -> items.
        std::unordered_map<RE::FormID, std::unordered_set<RE::FormID>> g_equipWaiting;

        // What they wore when they left on a mission. The AI reset on return re-applies their base
        // outfit, which drops everything equipped from inventory, so it all goes back on afterwards.
        struct WornSnapshot {
            std::vector<RE::FormID> items;
            bool due = false;  // back from the mission; dress once loaded
            std::optional<std::chrono::steady_clock::time_point> loadedSince;
        };
        // Give the engine's own outfit pass time to run first, or it strips them again.
        constexpr auto kRedressSettle = std::chrono::seconds(2);
        std::unordered_map<RE::FormID, WornSnapshot> g_wornGear;  // g_dressMx

        // Only equipped gear counts for missions, so sent pieces go on if they are an upgrade.
        void EquipOrQueue(RE::Actor* actor, RE::TESBoundObject* obj) {
            if (!CanEquipNow(actor)) {
                std::lock_guard lock(g_dressMx);
                g_equipWaiting[actor->GetFormID()].insert(obj->GetFormID());
            } else if (IsUpgrade(actor, obj)) {
                EquipGear(actor, obj);
            }
        }

        bool IsWearing(RE::Actor* actor, RE::TESBoundObject* obj) {
            const auto inv = actor->GetInventory([&](RE::TESBoundObject& o) { return &o == obj; });
            const auto it = inv.find(obj);
            return it != inv.end() && it->second.second && it->second.second->IsWorn();
        }

        int WornOutfitCategory(RE::Actor* actor) {
            auto* data = RE::TESDataHandler::GetSingleton();
            auto* fac = data ? data->LookupForm<RE::TESFaction>(kNffOutTypeFac, kNffEsp) : nullptr;
            return fac ? actor->GetFactionRank(fac, false) : -1;
        }

        // Equip any best-kit armor the outfit swap handed over but left off.
        // Returns the names of pieces still not worn.
        std::vector<std::string> FinishDressing(RE::Actor* actor, RE::TESObjectREFR* chest) {
            auto kit = mission::CollectKit(actor, chest);
            std::erase_if(kit.armor, [](const auto& copy) { return !IsSendableGear(copy.form); });
            kit.weapons.clear();
            const auto best = mission::PickBestKit(kit);

            std::vector<std::string> off;
            std::unordered_map<RE::TESObjectARMO*, int> seen;
            auto* mgr = RE::ActorEquipManager::GetSingleton();
            for (const auto& copy : best.armor) {
                auto* armor = copy.form;
                if (seen[armor]++ > 0 || IsWearing(actor, armor)) {
                    continue;
                }
                const bool has = CountOn(actor, armor) > 0;
                if (has && mgr) {
                    // Not locked on, so NFF and other mods can still change them later.
                    mgr->EquipObject(actor, armor, nullptr, 1, nullptr, false, false, false, true);
                }
                const bool worn = has && IsWearing(actor, armor);
                logger::info("OutfitKit: {:08X} left off {:08X} '{}' inInventory={} wornNow={}",
                    actor->GetFormID(), armor->GetFormID(), armor->GetName(), has, worn);
                if (!worn) {
                    const char* name = armor->GetName();
                    off.emplace_back(name && name[0] ? name : "Unknown");
                }
            }
            return off;
        }

        void StartDress(RE::FormID id, int attempts, std::function<void(std::string)> done);

        void FinishDress(RE::FormID id, std::uint64_t token, std::string result) {
            DressJob job;
            {
                std::lock_guard lock(g_dressMx);
                const auto it = g_dressing.find(id);
                if (it == g_dressing.end() || it->second.token != token) {
                    return;  // superseded, or from before a save was loaded
                }
                job = std::move(it->second);
                g_dressing.erase(it);
            }
            if (job.again) {
                StartDress(id, 0, std::move(job.done));
                return;
            }

            auto* actor = ActorByFormId(id);
            auto* chest = NormalOutfitChest(actor);
            const bool ok = result.starts_with("ok");
            const bool loaded = actor && actor->Is3DLoaded();
            bool wait = false;
            int attempts = job.attempts;
            if (ok && actor && !loaded) {
                wait = true;
                result = "Outfit saved - they will change when you are next near them";
            } else if (ok && actor && chest) {
                const auto off = FinishDressing(actor, chest);
                if (!off.empty()) {
                    std::string names;
                    for (const auto& name : off) {
                        names += (names.empty() ? "" : ", ") + name;
                    }
                    result = "Not wearing: " + names;
                    wait = ++attempts < kMaxDressAttempts;
                }
            } else if (result == "They are busy" || result == "Finish talking first") {
                wait = true;
                result += " - they will change afterwards";
            }
            if (wait) {
                std::lock_guard lock(g_dressMx);
                g_waiting[id] = attempts;
            }
            logger::info("OutfitKit: dress {:08X} result='{}' loaded={} nffCategory={} attempt={} retry={}", id,
                result, loaded, actor ? WornOutfitCategory(actor) : -1, job.attempts + 1, wait);
            if (job.done) {
                job.done(std::move(result));
            }
        }

        void StartDress(RE::FormID id, int attempts, std::function<void(std::string)> done) {
            auto* actor = ActorByFormId(id);
            if (!actor) {
                if (done) {
                    done("Follower unavailable");
                }
                return;
            }
            std::uint64_t token = 0;
            {
                std::lock_guard lock(g_dressMx);
                const auto now = std::chrono::steady_clock::now();
                if (const auto it = g_dressing.find(id);
                    it != g_dressing.end() && now - it->second.started < kDressTimeout) {
                    it->second.again = true;
                    if (done) {
                        it->second.done = std::move(done);  // one report for the combined change
                    }
                    return;
                }
                token = ++g_dressToken;
                g_dressing[id] = { token, attempts, false, now, std::move(done) };
            }
            CallRefreshPapyrus(actor, [id, token](std::string result) {
                RunOnGame([id, token, result = std::move(result)] { FinishDress(id, token, result); });
            });
        }
    }

    bool HasNormalOutfitChest(RE::Actor* actor) {
        return NormalOutfitChest(actor) != nullptr;
    }

    bool HasAdventureKit(RE::Actor* actor) {
        // Inventory always works when there is no Normal chest.
        return actor && IsNffFollower(actor);
    }

    void MarkEquipped(nlohmann::json& rows, RE::Actor* actor) {
        // Same source as mission scoring, so the tags and the total always agree.
        struct Worn {
            int count = 0;
            float value = 0.0f;
        };
        std::unordered_map<RE::FormID, Worn> worn;
        const auto add = [&](const auto& copies) {
            for (const auto& copy : copies) {
                auto& w = worn[copy.form->GetFormID()];
                ++w.count;
                w.value = std::max(w.value, copy.value);
            }
        };
        const auto kit = mission::CollectWornKit(actor, NormalOutfitChest(actor));
        add(kit.armor);
        add(kit.weapons);
        for (auto& row : rows) {
            const auto it = worn.find(row.value("formId", 0u));
            const bool on = it != worn.end();
            row["equipped"] = on;
            row["equippedCount"] = on ? it->second.count : 0;
            if (on) {
                row["value"] = it->second.value;  // the copy they wear, not their best spare
                row.erase("change");
            }
        }
    }

    bool IsOutfitPending(RE::Actor* actor) {
        if (!actor) {
            return false;
        }
        const auto id = actor->GetFormID();
        std::lock_guard lock(g_dressMx);
        return g_waiting.contains(id) || g_dressing.contains(id) || g_equipWaiting.contains(id);
    }

    nlohmann::json AdventureKitJson(RE::Actor* actor) {
        nlohmann::json arr = nlohmann::json::array();
        if (!actor) {
            return arr;
        }
        const RowContext ctx(actor);
        auto* armorContainer = ArmorKitContainer(actor);
        if (armorContainer) {
            for (const auto& [form, pair] : armorContainer->GetInventory()) {
                if (!form || pair.first <= 0 || !form->As<RE::TESObjectARMO>()) {
                    continue;
                }
                // Chest pieces are worn as base forms, so custom enchantments don't count.
                arr.push_back(GearRow(form, pair.first, armorContainer == actor ? pair.second.get() : nullptr, ctx));
            }
        }
        // Weapons always from inventory (even when a Normal chest exists).
        for (const auto& [form, pair] : actor->GetInventory()) {
            if (!form || pair.first <= 0 || !form->As<RE::TESObjectWEAP>()) {
                continue;
            }
            arr.push_back(GearRow(form, pair.first, pair.second.get(), ctx));
        }
        MarkEquipped(arr, actor);
        // Items the board can't move are listed only while they add Power.
        arr.erase(std::remove_if(arr.begin(), arr.end(),
                      [](const nlohmann::json& row) {
                          return !row.value("equipped", false) &&
                                 !IsSendableGear(RE::TESForm::LookupByID(row.value("formId", 0u)));
                      }),
            arr.end());
        SortGearRows(arr);
        return arr;
    }

    nlohmann::json SuitsJson(RE::Actor* actor) {
        const auto who = mission::WearerOf(actor);
        const auto cfg = mission::CurrentScoring()->gear;
        const auto pct = [&](mission::GearClass cls) {
            return std::lround(mission::Suitability(cls, who, cfg) * 100.0f);
        };
        const auto style = mission::ArmorStyle(who);
        return { { "best", style == mission::GearClass::Cloth        ? "robes and staves"
                           : style == mission::GearClass::LightArmor ? "light armor"
                                                                     : "heavy armor" },
            { "heavy", pct(mission::GearClass::HeavyArmor) }, { "light", pct(mission::GearClass::LightArmor) } };
    }

    nlohmann::json PlayerGearJson(RE::Actor* follower) {
        const RowContext ctx(follower);
        const bool viaChest = follower && NormalOutfitChest(follower);
        nlohmann::json arr = nlohmann::json::array();
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) {
            return arr;
        }
        auto* changes = player->GetInventoryChanges();
        if (!changes || !changes->entryList) {
            return arr;
        }
        for (auto* entry : *changes->entryList) {
            if (!entry || !entry->object || entry->countDelta <= 0) {
                continue;
            }
            auto* bound = entry->object->As<RE::TESBoundObject>();
            if (!bound || !IsSendableGear(bound)) {
                continue;
            }
            if (IsWornByPlayer(bound) || entry->IsFavorited()) {
                continue;
            }
            // Keep one spare if the form is also worn as a different instance is rare;
            // IsEquipped on base form already blocked worn stacks.
            // Chest armor is worn as its base item, so show what they will really get.
            const bool plain = viaChest && bound->As<RE::TESObjectARMO>();
            auto row = GearRow(bound, entry->countDelta, plain ? nullptr : entry, ctx);
            row["plainOnly"] = plain && HasImprovedCopy(entry);
            arr.push_back(std::move(row));
        }
        SortGearRows(arr);
        return arr;
    }

    std::string SendToAdventureKit(std::uint32_t followerFormId, std::uint32_t itemFormId, std::int32_t count) {
        if (count < 1) {
            count = 1;
        }
        auto* actor = ActorByFormId(followerFormId);
        if (!actor || !IsNffFollower(actor)) {
            return "Not an NFF follower";
        }
        auto* form = RE::TESForm::LookupByID(itemFormId);
        auto* bound = form ? form->As<RE::TESBoundObject>() : nullptr;
        if (!bound || !IsSendableGear(bound)) {
            return "That item cannot go in the adventure kit";
        }
        auto* container = KitContainerFor(actor, bound);
        if (!container) {
            return "No kit storage";
        }
        const bool viaChest = container != static_cast<RE::TESObjectREFR*>(actor);
        if (IsWornByPlayer(bound)) {
            return "Unequip it first";
        }
        if (IsFavoritedOnPlayer(bound)) {
            return "Unfavorite it first";
        }
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) {
            return "No player";
        }
        const auto have = CountOn(player, bound);
        if (have < count) {
            return "You do not have that many";
        }
        MoveCopies(player, container, bound, count, true);
        if (!viaChest) {
            EquipOrQueue(actor, bound);
        }
        const char* name = actor->GetDisplayFullName();
        const char* dest = bound->As<RE::TESObjectWEAP>() ? "inventory"
                                                          : (viaChest ? "Normal chest" : "inventory");
        logger::info("OutfitKit: sent {:08X} x{} to {:08X} {}", itemFormId, count, followerFormId, dest);
        return std::format("Sent to {}'s adventure kit", name && name[0] ? name : "follower");
    }

    std::string RecallFromAdventureKit(std::uint32_t followerFormId, std::uint32_t itemFormId,
                                       std::int32_t count) {
        if (count < 1) {
            count = 1;
        }
        auto* actor = ActorByFormId(followerFormId);
        if (!actor || !IsNffFollower(actor)) {
            return "Not an NFF follower";
        }
        auto* form = RE::TESForm::LookupByID(itemFormId);
        auto* bound = form ? form->As<RE::TESBoundObject>() : nullptr;
        if (!bound) {
            return "Unknown item";
        }
        auto* container = KitContainerFor(actor, bound);
        if (!container) {
            return "No kit storage";
        }
        const bool viaChest = container != static_cast<RE::TESObjectREFR*>(actor);
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) {
            return "No player";
        }
        const auto have = CountOn(container, bound);
        if (have < 1) {
            return "Not in their adventure kit";
        }
        const auto take = std::min(count, have);
        MoveCopies(container, player, bound, take, true);
        const char* src = bound->As<RE::TESObjectWEAP>() ? "inventory"
                                                        : (viaChest ? "Normal chest" : "inventory");
        logger::info("OutfitKit: recalled {:08X} x{} from {:08X} {}", itemFormId, take, followerFormId, src);
        return "Recalled to your inventory";
    }

    std::string KeepBestAndReturnUnused(std::uint32_t followerFormId, std::int32_t& outReturned,
                                        bool& outNeedsOutfitRefresh) {
        outReturned = 0;
        outNeedsOutfitRefresh = false;
        auto* actor = ActorByFormId(followerFormId);
        if (!actor || !IsNffFollower(actor)) {
            return "Not an NFF follower";
        }
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) {
            return "No player";
        }

        auto* armorContainer = ArmorKitContainer(actor);
        if (!armorContainer) {
            return "No kit storage";
        }
        const bool viaChest = armorContainer != static_cast<RE::TESObjectREFR*>(actor);

        std::unordered_map<RE::TESObjectARMO*, std::int32_t> armorCounts;
        for (const auto& [form, pair] : armorContainer->GetInventory()) {
            if (!form || pair.first <= 0) {
                continue;
            }
            auto* armor = form->As<RE::TESObjectARMO>();
            if (!armor || !IsSendableGear(armor)) {
                continue;
            }
            armorCounts[armor] = pair.first;
        }

        std::unordered_map<RE::TESObjectWEAP*, std::int32_t> weaponCounts;
        for (const auto& [form, pair] : actor->GetInventory()) {
            if (!form || pair.first <= 0) {
                continue;
            }
            auto* weap = form->As<RE::TESObjectWEAP>();
            if (!weap || !IsSendableGear(weap)) {
                continue;
            }
            weaponCounts[weap] = pair.first;
        }

        // Same picker as the gear score; only pieces the board can move are candidates.
        auto kit = mission::CollectKit(actor, viaChest ? armorContainer : nullptr);
        std::erase_if(kit.armor, [&](const auto& copy) { return !armorCounts.contains(copy.form); });
        std::erase_if(kit.weapons, [&](const auto& copy) { return !weaponCounts.contains(copy.form); });
        const auto best = mission::PickBestKit(kit);
        const auto& keepArmor = best.armor;
        const auto& keepWeapons = best.weapons;
        std::unordered_map<RE::TESObjectARMO*, std::int32_t> armorKeepNeed;
        for (const auto& copy : keepArmor) {
            ++armorKeepNeed[copy.form];
        }
        std::unordered_map<RE::TESObjectWEAP*, std::int32_t> weaponKeepNeed;
        for (const auto& copy : keepWeapons) {
            ++weaponKeepNeed[copy.form];
        }

        // Return surplus / non-kept armor.
        std::int32_t armorReturned = 0;
        for (const auto& [armor, have] : armorCounts) {
            const auto need = armorKeepNeed.contains(armor) ? armorKeepNeed[armor] : 0;
            const auto give = have - need;
            if (give > 0) {
                MoveCopies(armorContainer, player, armor, give, false);
                armorReturned += give;
                outReturned += give;
            }
        }

        // Return surplus / non-kept weapons from inventory.
        for (const auto& [weap, have] : weaponCounts) {
            const auto need = weaponKeepNeed.contains(weap) ? weaponKeepNeed[weap] : 0;
            const auto give = have - need;
            if (give > 0) {
                MoveCopies(actor, player, weap, give, false);
                outReturned += give;
            }
        }

        // Equip keepers that live on the actor (inventory armor + weapons).
        const bool now = CanEquipNow(actor);
        const auto wear = [&](RE::TESBoundObject* obj) {
            if (!now) {
                EquipOrQueue(actor, obj);
            } else if (!IsWearing(actor, obj)) {
                EquipGear(actor, obj);
            }
        };
        if (!viaChest) {
            for (const auto& [armor, need] : armorKeepNeed) {
                wear(armor);
            }
        }
        for (const auto& [weap, need] : weaponKeepNeed) {
            wear(weap);
        }

        outNeedsOutfitRefresh = viaChest && (armorReturned > 0 || !keepArmor.empty());
        logger::info("OutfitKit: keep-best {:08X} returned {} viaChest={}", followerFormId, outReturned,
            viaChest);
        if (outReturned <= 0 && keepArmor.empty() && keepWeapons.empty()) {
            return "No gear to trim";
        }
        if (outReturned <= 0) {
            return viaChest ? "Best kit kept — apply outfit to dress"
                            : "Best kit equipped — nothing unused";
        }
        return std::format("Returned {} unused to you", outReturned);
    }

    void RefreshAdventureOutfit(std::uint32_t followerFormId, std::function<void(std::string result)> done) {
        auto* actor = ActorByFormId(followerFormId);
        if (!actor || !IsNffFollower(actor)) {
            if (done) {
                done("Not an NFF follower");
            }
            return;
        }
        if (!NormalOutfitChest(actor)) {
            if (done) {
                done("Create an NFF Normal outfit for them first");
            }
            return;
        }
        {
            std::lock_guard lock(g_dressMx);
            g_waiting.erase(followerFormId);
        }
        StartDress(followerFormId, 0, std::move(done));
    }

    void TickOutfits() {
        std::vector<std::pair<RE::FormID, int>> due;
        {
            std::lock_guard lock(g_dressMx);
            for (const auto& [id, attempts] : g_waiting) {
                if (!g_dressing.contains(id)) {
                    due.emplace_back(id, attempts);
                }
            }
        }
        for (const auto& [id, attempts] : due) {
            auto* actor = ActorByFormId(id);
            // The chest cache is rebuilt by Papyrus shortly after a load; wait for it.
            if (!actor || !actor->Is3DLoaded() || actor->IsDead() || actor->IsInCombat() ||
                !NormalOutfitChest(actor)) {
                continue;
            }
            {
                std::lock_guard lock(g_dressMx);
                g_waiting.erase(id);
            }
            StartDress(id, attempts, {});
        }

        std::vector<RE::FormID> equips;
        {
            std::lock_guard lock(g_dressMx);
            for (const auto& [id, items] : g_equipWaiting) {
                equips.push_back(id);
            }
        }
        for (const auto id : equips) {
            auto* actor = ActorByFormId(id);
            if (!CanEquipNow(actor)) {
                continue;
            }
            std::unordered_set<RE::FormID> items;
            {
                std::lock_guard lock(g_dressMx);
                if (auto node = g_equipWaiting.extract(id)) {
                    items = std::move(node.mapped());
                }
            }
            for (const auto itemId : items) {
                auto* form = RE::TESForm::LookupByID(itemId);
                auto* obj = form ? form->As<RE::TESBoundObject>() : nullptr;
                // Armor is the chest's job once they have a Normal outfit.
                if (obj && !(obj->As<RE::TESObjectARMO>() && NormalOutfitChest(actor))) {
                    EquipOrQueue(actor, obj);
                }
            }
        }

        TickRedress();
    }

    void RememberWornGear(RE::Actor* actor) {
        if (!actor) {
            return;
        }
        std::vector<RE::FormID> items;
        for (const auto& [obj, pair] : actor->GetInventory()) {
            if (obj && pair.first > 0 && pair.second && pair.second->IsWorn() && IsSendableGear(obj)) {
                items.push_back(obj->GetFormID());
            }
        }
        std::lock_guard lock(g_dressMx);
        auto& snap = g_wornGear[actor->GetFormID()];
        snap.due = false;
        snap.loadedSince.reset();
        // Keep one not yet put back on: they are still stripped, so what they wear now is wrong.
        if (snap.items.empty()) {
            snap.items = std::move(items);
        }
        logger::info("OutfitKit: remembered {} worn piece(s) on {:08X}", snap.items.size(), actor->GetFormID());
    }

    void RestoreWornGear(RE::Actor* actor) {
        if (!actor) {
            return;
        }
        std::lock_guard lock(g_dressMx);
        if (const auto it = g_wornGear.find(actor->GetFormID()); it != g_wornGear.end()) {
            it->second.due = true;
            it->second.loadedSince.reset();
        }
    }

    void TickRedress() {
        const auto now = std::chrono::steady_clock::now();
        std::vector<std::pair<RE::FormID, std::vector<RE::FormID>>> ready;
        {
            std::lock_guard lock(g_dressMx);
            for (auto it = g_wornGear.begin(); it != g_wornGear.end();) {
                auto& snap = it->second;
                if (!snap.due) {
                    ++it;
                    continue;
                }
                if (!CanEquipNow(ActorByFormId(it->first))) {
                    snap.loadedSince.reset();
                    ++it;
                    continue;
                }
                if (!snap.loadedSince) {
                    snap.loadedSince = now;
                }
                if (now - *snap.loadedSince < kRedressSettle) {
                    ++it;
                    continue;
                }
                ready.emplace_back(it->first, std::move(snap.items));
                it = g_wornGear.erase(it);
            }
        }
        for (const auto& [id, items] : ready) {
            auto* actor = ActorByFormId(id);
            int equipped = 0;
            for (const auto itemId : items) {
                auto* form = RE::TESForm::LookupByID(itemId);
                auto* obj = form ? form->As<RE::TESBoundObject>() : nullptr;
                // Gone if it was taken off them while they were away.
                if (!obj || CountOn(actor, obj) <= 0 || IsWearing(actor, obj)) {
                    continue;
                }
                EquipGear(actor, obj);
                ++equipped;
            }
            logger::info("OutfitKit: re-dressed {:08X} after mission: {} of {} piece(s) put back on", id, equipped,
                items.size());
        }
    }

    std::vector<WornGearRef> WornGearRefs() {
        std::lock_guard lock(g_dressMx);
        std::vector<WornGearRef> out;
        for (const auto& [id, snap] : g_wornGear) {
            WornGearRef ref{ model::RefOfRuntimeId(id), {}, snap.due };
            if (ref.actor.empty()) {
                continue;
            }
            for (const auto item : snap.items) {
                if (auto itemRef = model::RefOfRuntimeId(item); !itemRef.empty()) {
                    ref.items.push_back(std::move(itemRef));
                }
            }
            out.push_back(std::move(ref));
        }
        return out;
    }

    void RestoreWornGearRefs(const std::vector<WornGearRef>& refs) {
        std::lock_guard lock(g_dressMx);
        g_wornGear.clear();
        for (const auto& ref : refs) {
            const auto id = model::ResolveRuntimeId(ref.actor);
            if (!id) {
                continue;
            }
            auto& snap = g_wornGear[id];
            snap.due = ref.due;
            for (const auto& item : ref.items) {
                if (const auto itemId = model::ResolveRuntimeId(item)) {
                    snap.items.push_back(itemId);
                }
            }
        }
    }

    std::vector<std::pair<model::FormRef, model::FormRef>> WaitingEquipRefs() {
        std::lock_guard lock(g_dressMx);
        std::vector<std::pair<model::FormRef, model::FormRef>> out;
        for (const auto& [id, items] : g_equipWaiting) {
            for (const auto item : items) {
                out.emplace_back(model::RefOfRuntimeId(id), model::RefOfRuntimeId(item));
            }
        }
        return out;
    }

    void RestoreWaitingEquips(const std::vector<std::pair<model::FormRef, model::FormRef>>& refs) {
        std::lock_guard lock(g_dressMx);
        g_equipWaiting.clear();
        for (const auto& [actor, item] : refs) {
            const auto id = model::ResolveRuntimeId(actor);
            const auto itemId = model::ResolveRuntimeId(item);
            if (id && itemId) {
                g_equipWaiting[id].insert(itemId);
            }
        }
    }

    std::vector<model::FormRef> WaitingOutfitRefs() {
        std::lock_guard lock(g_dressMx);
        std::vector<model::FormRef> out;
        for (const auto& [id, attempts] : g_waiting) {
            out.push_back(model::RefOfRuntimeId(id));
        }
        // A rebuild cut off by the save has to run again after loading it.
        for (const auto& [id, job] : g_dressing) {
            if (!g_waiting.contains(id)) {
                out.push_back(model::RefOfRuntimeId(id));
            }
        }
        return out;
    }

    void RestoreWaitingOutfits(const std::vector<model::FormRef>& refs) {
        std::lock_guard lock(g_dressMx);
        g_dressing.clear();
        g_waiting.clear();
        for (const auto& ref : refs) {
            if (const auto id = model::ResolveRuntimeId(ref)) {
                g_waiting[id] = 0;
            }
        }
    }
}
