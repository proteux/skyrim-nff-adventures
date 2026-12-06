#include "game/OutfitKit.h"

#include "Debug.h"
#include "game/Nff.h"
#include "mission/GearFormulas.h"
#include "model/FormRef.h"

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
                const auto mask = static_cast<std::uint32_t>(armor->GetSlotMask().get());
                for (std::uint32_t bit = 0; bit < 32; ++bit) {
                    if ((mask & (1u << bit)) == 0) {
                        continue;
                    }
                    if (player->GetWornArmor(static_cast<RE::BIPED_OBJECT>(bit)) == armor) {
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
    }

    bool HasNormalOutfitChest(RE::Actor* actor) {
        return NormalOutfitChest(actor) != nullptr;
    }

    bool HasAdventureKit(RE::Actor* actor) {
        // Inventory always works when there is no Normal chest.
        return actor && IsNffFollower(actor);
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
