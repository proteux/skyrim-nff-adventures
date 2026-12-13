#include "game/OutfitKit.h"

#include "Debug.h"
#include "game/Nff.h"
#include "game/Task.h"
#include "mission/Score.h"
#include "model/FormRef.h"
#include "model/Slots.h"

#include <algorithm>
#include <chrono>
#include <format>
#include <mutex>
#include <unordered_map>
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

        nlohmann::json GearRow(RE::TESForm* form, std::int32_t count, const RE::InventoryEntryData* entry) {
            const auto values = mission::GearCopyValues(form, count, entry);
            const auto ref = model::RefOf(form);
            const char* name = form->GetName();
            const auto* armor = form->As<RE::TESObjectARMO>();
            return {
                { "slots", armor ? model::SlotNames(static_cast<std::uint32_t>(armor->GetSlotMask().get()))
                                 : std::string{} },
                { "name", name && name[0] ? name : "Unknown" },
                { "kind", GearKind(form) },
                { "count", count },
                { "value", values.empty() ? 0.0f : values.front() },
                { "formId", form->GetFormID() },
                { "plugin", ref.plugin },
                { "localId", ref.localId },
            };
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

        void EquipArmor(RE::Actor* actor, RE::TESObjectARMO* armor) {
            auto* mgr = RE::ActorEquipManager::GetSingleton();
            if (!mgr || !actor || !armor) {
                return;
            }
            mgr->EquipObject(actor, armor, nullptr, 1, nullptr, false, true, false, true);
        }

        void EquipWeapon(RE::Actor* actor, RE::TESObjectWEAP* weap) {
            auto* mgr = RE::ActorEquipManager::GetSingleton();
            if (!mgr || !actor || !weap) {
                return;
            }
            mgr->EquipObject(actor, weap, nullptr, 1, nullptr, false, true, false, true);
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

        // Waiting for a first attempt. After a failed one, show what they really wear.
        bool IsDressQueued(RE::FormID id) {
            std::lock_guard lock(g_dressMx);
            if (const auto it = g_waiting.find(id); it != g_waiting.end()) {
                return it->second == 0;
            }
            const auto it = g_dressing.find(id);
            return it != g_dressing.end() && it->second.attempts == 0;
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
        // Inventory worn flags also cover unloaded followers, unlike GetEquippedObject.
        std::unordered_map<RE::FormID, int> worn;
        if (actor) {
            for (const auto& [form, pair] : actor->GetInventory()) {
                if (form && pair.first > 0 && pair.second && pair.second->IsWorn()) {
                    const bool bothHands = form->As<RE::TESObjectWEAP>() && pair.first > 1 &&
                                           pair.second->IsWorn(false) && pair.second->IsWorn(true);
                    worn[form->GetFormID()] = bothHands ? 2 : 1;
                }
            }
        }

        // Nobody can change clothes while away, but missions already score their best kit:
        // show that as equipped. Nearby followers show what is really on them.
        const bool planned = actor && (!actor->Is3DLoaded() || IsDressQueued(actor->GetFormID()));
        std::unordered_map<RE::FormID, int> plan;
        if (planned) {
            const auto best = mission::PickBestKit(mission::CollectKit(actor, NormalOutfitChest(actor)));
            for (const auto& copy : best.armor) {
                ++plan[copy.form->GetFormID()];
            }
            for (const auto& copy : best.weapons) {
                ++plan[copy.form->GetFormID()];
            }
        }

        const auto& shown = planned ? plan : worn;
        for (auto& row : rows) {
            const auto it = shown.find(row.value("formId", 0u));
            row["equipped"] = it != shown.end();
            row["equippedCount"] = it != shown.end() ? it->second : 0;
        }
    }

    nlohmann::json AdventureKitJson(RE::Actor* actor) {
        nlohmann::json arr = nlohmann::json::array();
        if (!actor) {
            return arr;
        }
        auto* armorContainer = ArmorKitContainer(actor);
        if (armorContainer) {
            for (const auto& [form, pair] : armorContainer->GetInventory()) {
                if (!form || pair.first <= 0 || !form->As<RE::TESObjectARMO>() || !IsSendableGear(form)) {
                    continue;
                }
                // Chest pieces are worn as base forms, so custom enchantments don't count.
                arr.push_back(GearRow(form, pair.first, armorContainer == actor ? pair.second.get() : nullptr));
            }
        }
        // Weapons always from inventory (even when a Normal chest exists).
        for (const auto& [form, pair] : actor->GetInventory()) {
            if (!form || pair.first <= 0 || !form->As<RE::TESObjectWEAP>() || !IsSendableGear(form)) {
                continue;
            }
            arr.push_back(GearRow(form, pair.first, pair.second.get()));
        }
        MarkEquipped(arr, actor);
        SortGearRows(arr);
        return arr;
    }

    nlohmann::json PlayerGearJson() {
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
            arr.push_back(GearRow(bound, entry->countDelta, entry));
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
        if (!viaChest) {
            for (const auto& [armor, need] : armorKeepNeed) {
                EquipArmor(actor, armor);
            }
        }
        for (const auto& [weap, need] : weaponKeepNeed) {
            EquipWeapon(actor, weap);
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
