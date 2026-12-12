#include "game/OutfitKit.h"

#include "Debug.h"
#include "game/Nff.h"
#include "mission/GearFormulas.h"
#include "model/FormRef.h"
#include "model/Slots.h"

#include <algorithm>
#include <format>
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

        float GearValue(RE::TESForm* form) {
            if (auto* armor = form->As<RE::TESObjectARMO>()) {
                return mission::ArmorPieceScore(static_cast<float>(armor->GetArmorRating()),
                    static_cast<float>(armor->GetGoldValue()));
            }
            if (auto* weap = form->As<RE::TESObjectWEAP>()) {
                return mission::WeaponPieceScore(weap->GetAttackDamage(),
                    static_cast<float>(weap->GetGoldValue()), weap->IsStaff());
            }
            return 0.0f;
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

        nlohmann::json GearRow(RE::TESForm* form, std::int32_t count) {
            const auto ref = model::RefOf(form);
            const char* name = form->GetName();
            return {
                { "name", name && name[0] ? name : "Unknown" },
                { "kind", GearKind(form) },
                { "count", count },
                { "value", GearValue(form) },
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

        float ArmorScore(RE::TESObjectARMO* armor) {
            if (!armor) {
                return 0.0f;
            }
            return mission::ArmorPieceScore(static_cast<float>(armor->GetArmorRating()),
                static_cast<float>(armor->GetGoldValue()));
        }

        float WeaponScore(RE::TESObjectWEAP* weap) {
            if (!weap) {
                return 0.0f;
            }
            return mission::WeaponPieceScore(weap->GetAttackDamage(),
                static_cast<float>(weap->GetGoldValue()), weap->IsStaff());
        }

        // Best non-overlapping armor on Outfit Cannon managed slots (2 rings ok).
        std::vector<RE::TESObjectARMO*> PickBestArmor(const std::vector<RE::TESObjectARMO*>& armors) {
            struct Piece {
                RE::TESObjectARMO* armor = nullptr;
                float value = 0.0f;
                std::uint32_t managed = 0;
            };
            const auto managedMask = model::ManagedMask();
            std::vector<Piece> pieces;
            pieces.reserve(armors.size());
            for (auto* armor : armors) {
                if (!armor || !armor->GetPlayable()) {
                    continue;
                }
                const auto full = static_cast<std::uint32_t>(armor->GetSlotMask().get());
                const auto managed = full & managedMask;
                if (managed == 0) {
                    continue;
                }
                pieces.push_back({ armor, ArmorScore(armor), managed });
            }
            std::sort(pieces.begin(), pieces.end(),
                [](const Piece& a, const Piece& b) { return a.value > b.value; });

            std::vector<RE::TESObjectARMO*> keep;
            std::uint32_t taken = 0;
            int rings = 0;
            for (const auto& p : pieces) {
                const std::uint32_t overlap = taken & p.managed;
                const bool usesRing = (p.managed & model::kRingBit) != 0;
                const bool blocked =
                    (overlap != 0 && overlap != model::kRingBit) || (usesRing && rings >= 2);
                if (blocked) {
                    continue;
                }
                keep.push_back(p.armor);
                if (usesRing) {
                    ++rings;
                }
                taken |= p.managed;
            }
            return keep;
        }

        std::vector<RE::TESObjectWEAP*> PickBestWeapons(const std::vector<RE::TESObjectWEAP*>& weapons,
                                                       std::size_t limit = 2) {
            struct Piece {
                RE::TESObjectWEAP* weap = nullptr;
                float value = 0.0f;
            };
            std::vector<Piece> pieces;
            pieces.reserve(weapons.size());
            for (auto* weap : weapons) {
                if (!weap || !weap->GetPlayable()) {
                    continue;
                }
                pieces.push_back({ weap, WeaponScore(weap) });
            }
            std::sort(pieces.begin(), pieces.end(),
                [](const Piece& a, const Piece& b) { return a.value > b.value; });
            std::vector<RE::TESObjectWEAP*> keep;
            for (std::size_t i = 0; i < pieces.size() && keep.size() < limit; ++i) {
                keep.push_back(pieces[i].weap);
            }
            return keep;
        }

        void MoveToPlayer(RE::TESObjectREFR* from, RE::TESBoundObject* bound, std::int32_t count) {
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (!from || !bound || !player || count < 1) {
                return;
            }
            from->RemoveItem(bound, count, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
            player->AddObjectToContainer(bound, nullptr, count, nullptr);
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
        std::unordered_set<RE::FormID> worn;
        if (actor) {
            for (const auto& [form, pair] : actor->GetInventory()) {
                if (form && pair.first > 0 && pair.second && pair.second->IsWorn()) {
                    worn.insert(form->GetFormID());
                }
            }
        }
        for (auto& row : rows) {
            row["equipped"] = worn.contains(row.value("formId", 0u));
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
                arr.push_back(GearRow(form, pair.first));
            }
        }
        // Weapons always from inventory (even when a Normal chest exists).
        for (const auto& [form, pair] : actor->GetInventory()) {
            if (!form || pair.first <= 0 || !form->As<RE::TESObjectWEAP>() || !IsSendableGear(form)) {
                continue;
            }
            arr.push_back(GearRow(form, pair.first));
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
            arr.push_back(GearRow(bound, entry->countDelta));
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
        player->RemoveItem(bound, count, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
        container->AddObjectToContainer(bound, nullptr, count, nullptr);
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
        container->RemoveItem(bound, take, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
        player->AddObjectToContainer(bound, nullptr, take, nullptr);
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

        std::vector<RE::TESObjectARMO*> armors;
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
            const auto managed =
                static_cast<std::uint32_t>(armor->GetSlotMask().get()) & model::ManagedMask();
            // Rings may keep two of the same form; other slots only need one candidate.
            const int instances =
                (managed & model::kRingBit) != 0 ? std::min(pair.first, 2) : 1;
            for (int i = 0; i < instances; ++i) {
                armors.push_back(armor);
            }
        }

        std::vector<RE::TESObjectWEAP*> weapons;
        std::unordered_map<RE::TESObjectWEAP*, std::int32_t> weaponCounts;
        for (const auto& [form, pair] : actor->GetInventory()) {
            if (!form || pair.first <= 0) {
                continue;
            }
            auto* weap = form->As<RE::TESObjectWEAP>();
            if (!weap || !IsSendableGear(weap)) {
                continue;
            }
            weapons.push_back(weap);
            weaponCounts[weap] = pair.first;
        }

        const auto keepArmor = PickBestArmor(armors);
        const auto keepWeapons = PickBestWeapons(weapons);
        std::unordered_map<RE::TESObjectARMO*, std::int32_t> armorKeepNeed;
        for (auto* armor : keepArmor) {
            ++armorKeepNeed[armor];
        }
        std::unordered_map<RE::TESObjectWEAP*, std::int32_t> weaponKeepNeed;
        for (auto* weap : keepWeapons) {
            ++weaponKeepNeed[weap];
        }

        // Return surplus / non-kept armor.
        std::int32_t armorReturned = 0;
        for (const auto& [armor, have] : armorCounts) {
            const auto need = armorKeepNeed.contains(armor) ? armorKeepNeed[armor] : 0;
            const auto give = have - need;
            if (give > 0) {
                MoveToPlayer(armorContainer, armor, give);
                armorReturned += give;
                outReturned += give;
            }
        }

        // Return surplus / non-kept weapons from inventory.
        for (const auto& [weap, have] : weaponCounts) {
            const auto need = weaponKeepNeed.contains(weap) ? weaponKeepNeed[weap] : 0;
            const auto give = have - need;
            if (give > 0) {
                MoveToPlayer(actor, weap, give);
                outReturned += give;
            }
        }

        // Equip keepers that live on the actor (inventory armor + weapons).
        if (!viaChest) {
            for (auto* armor : keepArmor) {
                EquipArmor(actor, armor);
            }
        }
        for (auto* weap : keepWeapons) {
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
        // Papyrus owns blank→LL→custom and NDND soft-call.
        CallRefreshPapyrus(actor, std::move(done));
    }
}
