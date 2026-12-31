#include "game/OutfitKit.h"

#include "Debug.h"
#include "game/GearTrace.h"
#include "game/Nff.h"
#include "game/Park.h"
#include "game/ScriptCheck.h"
#include "game/Task.h"
#include "mission/GearLoot.h"
#include "mission/Pins.h"
#include "mission/Score.h"
#include "mission/Scoring.h"
#include "mission/WeaponPick.h"
#include "model/EffectText.h"
#include "model/FormRef.h"
#include "model/Slots.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <format>
#include <map>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace nffa::game {
    namespace {
        constexpr RE::FormID kMainQuest = 0x801;
        constexpr const char* kEsp = "NFFAdventures.esp";
        constexpr const char* kMainScript = "nffa_MainQuest";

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

        // Its own lock: kits are also read under the engine's.
        std::mutex g_pinMx;
        std::vector<GearPin> g_pins;

        mission::PinnedPiece PieceOf(const RE::TESForm* form) {
            const auto* armor = form->As<RE::TESObjectARMO>();
            return { mission::GearClassOf(form),
                armor ? static_cast<std::uint32_t>(armor->GetSlotMask().get()) : 0u };
        }

        // The pinned pieces they really have.
        struct Pins {
            std::vector<mission::PinnedPiece> pieces;
            std::vector<std::string> names;
            bool dualWields = false;

            // Name of the pin that leaves no use for this, or empty. Not for pinned copies.
            std::string LockedBy(const RE::TESForm* form) const {
                const auto i = pieces.empty() ? -1 : mission::LockingPin(pieces, PieceOf(form), dualWields);
                return i < 0 ? std::string{} : names[static_cast<std::size_t>(i)];
            }
        };
        Pins PinsIn(const mission::Kit& kit);

        // Gain or loss in Power if they use this instead of whatever it pushes out. value: its own Power.
        // locked: a pin keeps it out, so this is what they miss.
        float ChangeFrom(const mission::Kit& worn, const RE::TESForm* form, float value, float offHandShare,
            bool locked) {
            const auto* armor = form->As<RE::TESObjectARMO>();
            const RE::TESForm* pinnedWeapon = nullptr;
            bool shieldPinned = false;
            for (const auto& copy : worn.weapons) {
                pinnedWeapon = copy.pinned ? copy.form : pinnedWeapon;
            }
            for (const auto& copy : worn.armor) {
                shieldPinned |= copy.pinned && copy.form->IsShield();
            }
            const auto cls = mission::GearClassOf(form);
            // Next to these pins it can only be a backup, which adds no Power.
            if (!locked &&
                (armor ? armor->IsShield() && pinnedWeapon && mission::TakesBothHands(mission::GearClassOf(pinnedWeapon))
                       : (shieldPinned && mission::TakesBothHands(cls)) ||
                             (pinnedWeapon && !(cls == mission::GearClass::OneHanded && worn.dualWields &&
                                                  mission::GearClassOf(pinnedWeapon) == cls)))) {
                return 0.0f;
            }
            float replaced = 0.0f;
            if (armor) {
                const auto mask = static_cast<std::uint32_t>(armor->GetSlotMask().get());
                for (const auto& copy : worn.armor) {
                    if ((static_cast<std::uint32_t>(copy.form->GetSlotMask().get()) & mask) != 0) {
                        replaced += copy.Power();
                    }
                }
                for (const auto& copy : worn.weapons) {
                    // A shield takes the off hand, or pushes out a weapon that needs both.
                    if (armor->IsShield() && (copy.use == mission::GearUse::OffHand ||
                                                 mission::TakesBothHands(mission::GearClassOf(copy.form)))) {
                        replaced += copy.Power();
                    }
                }
                return value - replaced;
            }

            float main = 0.0f;
            float offHand = 0.0f;
            float shield = 0.0f;
            bool mainOneHanded = false;
            for (const auto& copy : worn.weapons) {
                replaced += copy.Power();
                if (copy.use == mission::GearUse::OffHand) {
                    offHand = copy.value;
                } else {
                    main = copy.value;
                    mainOneHanded = mission::GearClassOf(copy.form) == mission::GearClass::OneHanded;
                }
            }
            for (const auto& copy : worn.armor) {
                shield += copy.form->IsShield() ? copy.Power() : 0.0f;
            }
            if (cls == mission::GearClass::OneHanded && mainOneHanded) {
                return mission::OneHandedChange(value, main, offHand, shield, worn.dualWields && !shieldPinned,
                    offHandShare, pinnedWeapon != nullptr);
            }
            return value - replaced - (mission::TakesBothHands(cls) ? shield : 0.0f);
        }

        // Whoever the rows are valued for.
        struct RowContext {
            mission::Wearer who;
            mission::Kit kit;  // what missions score
            Pins pins;
            bool hasActor = false;
            mission::GearScoring cfg = mission::CurrentScoring()->gear;

            explicit RowContext(RE::Actor* actor) {
                if (actor) {
                    hasActor = true;
                    who = mission::WearerOf(actor);
                    kit = MissionKit(actor);
                    pins = PinsIn(kit);
                }
            }
        };

        bool IsWornCopy(const RE::ExtraDataList* list) {
            return list && (list->HasType<RE::ExtraWorn>() || list->HasType<RE::ExtraWornLeft>());
        }

        // Custom enchantments and tempering live on the copy, not the item.
        bool IsImproved(const RE::ExtraDataList* list) {
            return list && (list->HasType<RE::ExtraEnchantment>() || list->HasType<RE::ExtraHealth>());
        }

        // Tells copies of one item apart, for the board: the same enchantment, tempering and custom name give
        // the same key. Empty for a plain copy.
        std::string CopyKey(const RE::ExtraDataList* list) {
            if (!list) {
                return {};
            }
            const auto* extra = list->GetByType<RE::ExtraEnchantment>();
            const auto* health = list->GetByType<RE::ExtraHealth>();
            const auto* text = list->GetByType<RE::ExtraTextDisplayData>();
            const auto enchantment = extra && extra->enchantment ? extra->enchantment->GetFormID() : 0u;
            const auto temper = health ? std::lround(health->health * 100.0f) : 100;  // pins save this format
            std::string_view name;
            // Without the "(Fine)" part, which the game only adds once it has shown the item.
            if (text && text->ownerInstance == RE::ExtraTextDisplayData::DisplayDataType::kCustomName) {
                name = std::string_view(text->displayName).substr(0, text->customNameLength);
            }
            if (enchantment == 0 && temper == 100 && name.empty()) {
                return {};
            }
            return mission::MakeCopyKey(enchantment, std::format("{}.{:X}", temper, mission::NameHash(name)));
        }

        // Identical copies of one item.
        struct Stack {
            std::string key;
            std::int32_t count = 0;
            const RE::ExtraDataList* list = nullptr;  // one of them; null if none has data of its own
            bool favorite = false;
        };

        std::vector<Stack> StacksOf(std::int32_t count, const RE::InventoryEntryData* entry, bool skipWorn) {
            std::vector<Stack> stacks;
            const auto add = [&](const RE::ExtraDataList* list, std::int32_t n) {
                auto key = CopyKey(list);
                auto it = std::ranges::find(stacks, key, &Stack::key);
                if (it == stacks.end()) {
                    it = stacks.insert(it, { std::move(key), 0, list, false });
                }
                it->count += n;
                it->favorite |= list && list->HasType<RE::ExtraHotkey>();
            };
            if (entry && entry->extraLists) {
                for (const auto* list : *entry->extraLists) {
                    if (list) {
                        const auto n = std::max(1, list->GetCount());
                        count -= n;
                        if (!skipWorn || !IsWornCopy(list)) {
                            add(list, n);
                        }
                    }
                }
            }
            if (count > 0) {
                add(nullptr, count);
            }
            return stacks;
        }

        std::string CopyName(const RE::TESForm* form, const RE::ExtraDataList* list) {
            const auto* text = list ? list->GetByType<RE::ExtraTextDisplayData>() : nullptr;
            if (text && !text->displayName.empty()) {
                return text->displayName.c_str();
            }
            const char* base = form->GetName();
            std::string name = base && base[0] ? base : "Unknown";
            const auto* health = list ? list->GetByType<RE::ExtraHealth>() : nullptr;
            const std::string_view temper = health ? model::TemperName(health->health) : "";
            return temper.empty() ? name : std::format("{} ({})", name, temper);
        }

        Pins PinsIn(const mission::Kit& kit) {
            Pins pins;
            pins.dualWields = kit.dualWields;
            const auto add = [&](const auto& copies) {
                for (const auto& copy : copies) {
                    if (copy.pinned) {
                        pins.pieces.push_back(PieceOf(copy.form));
                        pins.names.push_back(CopyName(copy.form, copy.list));
                    }
                }
            };
            add(kit.armor);
            add(kit.weapons);
            return pins;
        }

        // What its enchantment does, one line per effect, as the game words it.
        nlohmann::json EffectLines(const RE::TESForm* form, const RE::ExtraDataList* list) {
            auto lines = nlohmann::json::array();
            const auto* enchantment = mission::EnchantmentOf(form, list);
            if (!enchantment) {
                return lines;
            }
            for (const auto* effect : enchantment->effects) {
                const auto* base = effect ? effect->baseEffect : nullptr;
                if (!base || base->data.flags.any(RE::EffectSetting::EffectSettingData::Flag::kHideInUI)) {
                    continue;
                }
                const auto& item = effect->effectItem;
                auto line = model::EffectText(base->magicItemDescription.c_str(), item.magnitude,
                    static_cast<float>(item.duration), static_cast<float>(item.area));
                if (line.empty()) {
                    const char* name = base->GetFullName();
                    line = name ? name : "";
                    if (!line.empty() && item.magnitude != 0.0f) {
                        line += " " + model::EffectNumber(item.magnitude);
                    }
                }
                if (!line.empty()) {
                    lines.push_back(std::move(line));
                }
            }
            if (lines.empty()) {
                lines.push_back("Enchanted");
            }
            return lines;
        }

        nlohmann::json GearRow(RE::TESForm* form, const Stack& stack, const RowContext& ctx) {
            const float value = mission::GearCopyValue(form, stack.list, ctx.who);
            const auto ref = model::RefOf(form);
            const auto* armor = form->As<RE::TESObjectARMO>();
            nlohmann::json row = {
                { "slots", armor ? model::SlotNames(static_cast<std::uint32_t>(armor->GetSlotMask().get()))
                                 : std::string{} },
                { "slotOrder", armor ? model::SlotOrder(static_cast<std::uint32_t>(armor->GetSlotMask().get())) : 0 },
                { "name", CopyName(form, stack.list) },
                { "copy", stack.key },
                { "effects", EffectLines(form, stack.list) },
                { "kind", GearKind(form) },
                { "type", GearTypeName(form) },
                { "count", stack.count },
                { "value", value },
                { "formId", form->GetFormID() },
                { "plugin", ref.plugin },
                { "localId", ref.localId },
            };
            if (ctx.hasActor) {
                row["suits"] = std::lround(mission::Suitability(mission::GearClassOf(form), ctx.who, ctx.cfg) * 100.0f);
                auto lockedBy = ctx.pins.LockedBy(form);
                row["change"] = ChangeFrom(ctx.kit, form, value, ctx.cfg.offHand, !lockedBy.empty());
                if (!lockedBy.empty()) {
                    row["lockedBy"] = std::move(lockedBy);
                }
            }
            return row;
        }

        bool HigherPower(const nlohmann::json& a, const nlohmann::json& b) {
            const float va = a.value("value", 0.0f);
            const float vb = b.value("value", 0.0f);
            if (va != vb) {
                return va > vb;
            }
            return a.value("name", "") < b.value("name", "");
        }

        void SortGearRows(nlohmann::json& arr) {
            std::sort(arr.begin(), arr.end(), HigherPower);
        }

        // By slot, and within one: main weapon or worn piece, off hand, backup, then unused. Call after MarkEquipped.
        void SortKitRows(nlohmann::json& arr) {
            const auto use = [](const nlohmann::json& row) {
                if (!row.value("equipped", false)) {
                    return 3;
                }
                if (row.value("inReserve", false)) {
                    return 2;
                }
                return row.value("offHand", false) && !row.value("pair", false) ? 1 : 0;
            };
            std::sort(arr.begin(), arr.end(), [&](const nlohmann::json& a, const nlohmann::json& b) {
                const int sa = a.value("slotOrder", 0);
                const int sb = b.value("slotOrder", 0);
                if (sa != sb) {
                    return sa < sb;
                }
                const int ua = use(a);
                const int ub = use(b);
                return ua != ub ? ua < ub : HigherPower(a, b);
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

        // Move identical copies between containers with their extra data, so custom enchantments, tempering
        // and names survive. Never moves what the player has on, and a follower's worn copies go last.
        // Returns how many moved.
        std::int32_t MoveCopies(RE::TESObjectREFR* from, RE::TESObjectREFR* to, RE::TESBoundObject* bound,
                                std::int32_t count, const std::string& key) {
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
                RE::ExtraDataList* loose = nullptr;
                RE::ExtraDataList* worn = nullptr;
                auto plain = it->second.first;
                if (const auto& entry = it->second.second; entry && entry->extraLists) {
                    for (auto* list : *entry->extraLists) {
                        if (list) {
                            plain -= std::max(1, list->GetCount());
                            if (CopyKey(list) == key) {
                                (IsWornCopy(list) ? worn : loose) = list;
                            }
                        }
                    }
                }
                if (!loose && !(key.empty() && plain > 0)) {
                    if (!worn || from->IsPlayerRef()) {
                        break;
                    }
                    loose = worn;
                }
                from->RemoveItem(bound, 1, reason, loose, to);
            }
            return moved;
        }

        enum class Hand { Any, Right, Left };

        // Equip the copy with this key; for the left hand, one not already in the right. Not locked on, so NFF
        // and other mods can still change it.
        void EquipGear(RE::Actor* actor, RE::TESBoundObject* obj, const std::string& key, Hand hand = Hand::Any) {
            auto* mgr = RE::ActorEquipManager::GetSingleton();
            if (!mgr || !actor || !obj) {
                return;
            }
            const auto inv = actor->GetInventory([&](RE::TESBoundObject& o) { return &o == obj; });
            const auto it = inv.find(obj);
            if (it == inv.end() || it->second.first <= 0) {
                return;
            }
            const RE::BGSEquipSlot* slot = nullptr;
            if (hand != Hand::Any) {
                constexpr RE::FormID kRightHand = 0x13F42;
                constexpr RE::FormID kLeftHand = 0x13F43;
                slot = RE::TESForm::LookupByID<RE::BGSEquipSlot>(hand == Hand::Left ? kLeftHand : kRightHand);
                if (!slot) {
                    return;
                }
            }
            RE::ExtraDataList* copy = nullptr;
            if (const auto& entry = it->second.second; entry && entry->extraLists) {
                for (auto* list : *entry->extraLists) {
                    if (list && CopyKey(list) == key && !(hand == Hand::Left && list->HasType<RE::ExtraWorn>())) {
                        copy = list;
                        break;
                    }
                }
            }
            mgr->EquipObject(actor, obj, copy, 1, slot, false, false, false, true);
        }

        // Diziet's undressing mod holds this on NPCs while they are in a bathing area.
        bool IsBathing(RE::Actor* actor) {
            constexpr RE::FormID kUndressEffect = 0x800;
            auto* data = RE::TESDataHandler::GetSingleton();
            auto* effect =
                data ? data->LookupForm<RE::EffectSetting>(kUndressEffect, "dz_undress_common.esp") : nullptr;
            auto* target = effect ? actor->AsMagicTarget() : nullptr;
            return target && target->HasMagicEffect(effect);
        }

        bool CanEquipNow(RE::Actor* actor) {
            constexpr RE::FormID kWerewolfBeastRace = 0xCDD84;
            const auto* race = actor ? actor->GetRace() : nullptr;
            return actor && actor->Is3DLoaded() && !actor->IsDead() && !actor->IsInCombat() &&
                   !(race && race->GetFormID() == kWerewolfBeastRace) && !IsBathing(actor);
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
        // Their kit changed while they couldn't be dressed; do it once they are loaded and free.
        std::unordered_set<RE::FormID> g_equipWaiting;
        // KeepGear skipped a re-dress that may have been meant to put clothes back on. Not saved: their
        // next body rebuild queues them again.
        std::unordered_set<RE::FormID> g_bare;
        std::unordered_map<RE::FormID, std::chrono::steady_clock::time_point> g_bareDressed;
        // In case another mod keeps taking the gear off.
        constexpr auto kBareCooldown = std::chrono::seconds(20);

        bool IsWearing(RE::Actor* actor, RE::TESBoundObject* obj) {
            const auto inv = actor->GetInventory([&](RE::TESBoundObject& o) { return &o == obj; });
            const auto it = inv.find(obj);
            return it != inv.end() && it->second.second && it->second.second->IsWorn();
        }

        // Dismissed and not away on a mission. NFF and the engine look after party members.
        bool IsAtHome(RE::Actor* actor) {
            return actor && IsNffFollower(actor) && !actor->IsDead() && !IsInPlayerParty(actor) &&
                   !IsParked(actor->GetFormID()) && !IsInHoldingCell(actor);
        }

        bool WearsBodyPiece(RE::Actor* actor) {
            return actor->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kBody) != nullptr;
        }

        // What Take unused leaves them with: the best kit out of the pieces the board can move.
        mission::Kit KeptKit(RE::Actor* actor) {
            auto kit = CollectPinnedKit(actor);
            std::erase_if(kit.armor, [](const auto& copy) { return !IsSendableGear(copy.form); });
            std::erase_if(kit.weapons, [](const auto& copy) { return !IsSendableGear(copy.form); });
            return mission::PickBestKit(kit);
        }

        // Adds worn armor the board can't move, where the kit leaves its slots free. Custom followers come
        // with such pieces, and nothing we do takes them off.
        mission::Kit WithFixedGear(mission::Kit kit, RE::Actor* actor) {
            std::uint32_t used = 0;
            for (const auto& copy : kit.armor) {
                used |= static_cast<std::uint32_t>(copy.form->GetSlotMask().get());
            }
            // No chest filter: fixed pieces usually live only in the follower's own inventory.
            for (const auto& copy : mission::CollectWornKit(actor, nullptr).armor) {
                const auto slots = static_cast<std::uint32_t>(copy.form->GetSlotMask().get());
                if (!IsSendableGear(copy.form) && (slots & used) == 0) {
                    used |= slots;
                    kit.armor.push_back(copy);
                }
            }
            return kit;
        }

        // The part of a best kit that is on at the same time: everything but the backups.
        mission::Kit WearTogether(mission::Kit best) {
            const auto isBackup = [](const auto& copy) { return copy.use == mission::GearUse::Backup; };
            std::erase_if(best.armor, isBackup);
            std::erase_if(best.weapons, isBackup);
            return best;
        }

        // Put on the best kit they carry. Only touches what isn't on yet, and never picks two pieces
        // that push each other off, so running it again changes nothing.
        void EquipBestKit(RE::Actor* actor, const char* reason) {
            auto best = WearTogether(KeptKit(actor));  // highest value first
            // With an NFF outfit, armor belongs to NFF. The faction works before the chest cache is rebuilt.
            if (FollowerSlot(actor) >= 0) {
                best.armor.clear();
            }
            const auto worn = mission::CollectWornKit(actor, nullptr);
            // By value as well as form: they may be wearing a plain copy of an improved piece. A pinned piece must
            // be that very copy.
            const auto matches = [](const auto& w, const auto& want) {
                return w.form == want.form &&
                       (want.pinned ? CopyKey(w.list) == CopyKey(want.list) : w.value >= want.value);
            };
            const auto isOn = [&](const auto& copies, const auto& want) {
                return std::ranges::any_of(copies, [&](const auto& w) { return matches(w, want); });
            };

            std::string names;
            const auto wear = [&](RE::TESBoundObject* obj, const std::string& key, Hand hand = Hand::Any) {
                EquipGear(actor, obj, key, hand);
                const char* name = obj->GetName();
                names += (names.empty() ? "" : ", ") + std::string(name && name[0] ? name : "Unknown");
            };
            // Read before anything is equipped: that can change the lists.
            std::vector<std::string> armorKeys;
            std::vector<std::string> weaponKeys;
            std::ranges::transform(best.armor, std::back_inserter(armorKeys), [](const auto& c) { return CopyKey(c.list); });
            std::ranges::transform(best.weapons, std::back_inserter(weaponKeys), [](const auto& c) { return CopyKey(c.list); });
            std::vector<bool> armorOn;
            std::ranges::transform(
                best.armor, std::back_inserter(armorOn), [&](const auto& c) { return isOn(worn.armor, c); });
            // Each needs its own worn copy: the pair can be two of the same item.
            auto inHand = worn.weapons;
            const bool weaponsOn = std::ranges::all_of(best.weapons, [&](const auto& want) {
                const auto it = std::ranges::find_if(inHand, [&](const auto& w) { return matches(w, want); });
                if (it == inHand.end()) {
                    return false;
                }
                inHand.erase(it);
                return true;
            });
            for (std::size_t i = 0; i < best.armor.size(); ++i) {
                if (!armorOn[i]) {
                    wear(best.armor[i].form, armorKeys[i]);
                }
            }
            if (best.weapons.size() > 1) {
                if (!weaponsOn) {
                    wear(best.weapons[0].form, weaponKeys[0], Hand::Right);
                    wear(best.weapons[1].form, weaponKeys[1], Hand::Left);
                }
            } else if (!best.weapons.empty() && !weaponsOn) {
                wear(best.weapons.front().form, weaponKeys.front());
            }
            if (!names.empty()) {
                logger::info("OutfitKit: {:08X} {} put on: {}", actor->GetFormID(), reason, names);
            }
        }

        void EquipOrQueue(RE::Actor* actor, const char* reason) {
            // May be undressed on purpose, such as in an OStim scene: CheckBare finds out first. Waiting as
            // well, in case another mod dresses them afterwards in what they wore before.
            if (IsAtHome(actor) && FollowerSlot(actor) < 0 && !WearsBodyPiece(actor)) {
                {
                    std::lock_guard lock(g_dressMx);
                    g_equipWaiting.insert(actor->GetFormID());
                }
                QueueIfBare(actor->GetFormID());
                return;
            }
            if (CanEquipNow(actor)) {
                EquipBestKit(actor, reason);
                return;
            }
            std::lock_guard lock(g_dressMx);
            g_equipWaiting.insert(actor->GetFormID());
        }

        // Passes on whether they are in an OStim scene. False if it can't be asked: then they aren't.
        bool AskInScene(RE::Actor* actor, std::function<void(bool)> done) {
            auto* data = RE::TESDataHandler::GetSingleton();
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            // OActor.IsInOStim is native to OStim.dll. Calling it with only the plugin loaded (no DLL, or one
            // built for another game version) crashes the game on 1.7 instead of failing the call.
            static const bool ostimDll = GetModuleHandleW(L"OStim.dll") != nullptr;
            if (!vm || !data || !ostimDll || !data->LookupModByName("OStim.esp") ||
                !HasGlobalFunction("OActor", "IsInOStim")) {
                return false;
            }
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback(
                new StringCallback([done = std::move(done)](std::string result) { done(result == "ok"); }));
            auto* args = RE::MakeFunctionArguments(static_cast<RE::Actor*>(actor));
            return vm->DispatchStaticCall("OActor", "IsInOStim", args, callback);
        }

        bool CanDressBare(RE::Actor* actor) { return IsAtHome(actor) && CanEquipNow(actor); }

        bool RecentlyDressed(RE::FormID id) {  // g_dressMx held
            const auto it = g_bareDressed.find(id);
            return it != g_bareDressed.end() && std::chrono::steady_clock::now() - it->second < kBareCooldown;
        }

        void DressBare(RE::FormID id) {
            auto* actor = ActorByFormId(id);
            if (!actor || !CanDressBare(actor) || WearsBodyPiece(actor)) {
                return;  // still queued: the next tick decides
            }
            {
                std::lock_guard lock(g_dressMx);
                if (g_bare.erase(id) == 0) {
                    return;  // another check got here first
                }
                g_bareDressed[id] = std::chrono::steady_clock::now();
            }
            EquipBestKit(actor, "found undressed,");
            TraceGear(actor, "found undressed");
        }

        // Someone undressed on purpose stays queued until they are done.
        void CheckBare(RE::FormID id) {
            auto* actor = ActorByFormId(id);
            const bool drop = !actor || actor->IsDead() || !IsNffFollower(actor) || IsInPlayerParty(actor) ||
                              FollowerSlot(actor) >= 0 || WearsBodyPiece(actor);
            {
                std::lock_guard lock(g_dressMx);
                if (drop) {
                    g_bare.erase(id);
                    return;
                }
                if (!g_bare.contains(id) || RecentlyDressed(id)) {
                    return;
                }
            }
            if (!CanDressBare(actor)) {
                return;
            }
            const bool asked = AskInScene(actor, [id](bool inScene) {
                if (!inScene) {
                    RunOnGame([id] { DressBare(id); });
                }
            });
            if (!asked) {
                DressBare(id);
            }
        }

        int WornOutfitCategory(RE::Actor* actor) {
            auto* data = RE::TESDataHandler::GetSingleton();
            auto* fac = data ? data->LookupForm<RE::TESFaction>(kNffOutTypeFac, kNffEsp) : nullptr;
            return fac ? actor->GetFactionRank(fac, false) : -1;
        }

        // Equip any best-kit armor the outfit swap handed over but left off.
        // Returns the names of pieces still not worn.
        std::vector<std::string> FinishDressing(RE::Actor* actor) {
            const auto best = WearTogether(KeptKit(actor));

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
                const auto off = FinishDressing(actor);
                // A shield that went on with the outfit, or is gone from it, changes what the left hand holds.
                if (CanEquipNow(actor)) {
                    EquipBestKit(actor, "outfit applied,");
                }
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
            TraceGear(actor, "NFF outfit rebuilt");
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

        // Never swaps an outfit mid OStim scene: they wait in g_waiting until it ends.
        void DressUnlessInScene(RE::FormID id, int attempts, std::function<void(std::string)> done) {
            auto* actor = ActorByFormId(id);
            auto shared = std::make_shared<std::function<void(std::string)>>(std::move(done));
            const bool asked = actor && AskInScene(actor, [id, attempts, shared](bool inScene) {
                RunOnGame([id, attempts, shared, inScene] {
                    if (!inScene) {
                        StartDress(id, attempts, std::move(*shared));
                        return;
                    }
                    {
                        std::lock_guard lock(g_dressMx);
                        g_waiting[id] = attempts;
                    }
                    if (*shared) {
                        (*shared)("Outfit saved - they will change when their scene ends");
                    }
                });
            });
            if (!asked) {
                StartDress(id, attempts, std::move(*shared));
            }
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
        struct Kept {
            float value = 0.0f;
            bool main = false;
            bool offHand = false;
            bool pinned = false;
        };
        std::map<std::pair<RE::FormID, std::string>, Kept> kept;
        const auto add = [&](const auto& copies) {
            for (const auto& copy : copies) {
                auto& k = kept[{ copy.form->GetFormID(), CopyKey(copy.list) }];
                k.value += copy.Power();  // an identical pair is one row
                k.main |= copy.use == mission::GearUse::Main;
                k.offHand |= copy.use == mission::GearUse::OffHand;
                k.pinned |= copy.pinned;
            }
        };
        const auto kit = WithFixedGear(KeptKit(actor), actor);
        add(kit.armor);
        add(kit.weapons);
        for (auto& row : rows) {
            const auto it = kept.find({ row.value("formId", 0u), row.value("copy", "") });
            const bool on = it != kept.end();
            row["equipped"] = on;
            row["inReserve"] = on && !it->second.main && !it->second.offHand;
            row["offHand"] = on && it->second.offHand;
            row["pinned"] = on && it->second.pinned;
            row["pair"] = on && it->second.offHand && it->second.main;
            if (on) {
                row["value"] = it->second.value;
                row.erase("change");
                row.erase("lockedBy");
            }
        }
    }

    mission::Kit CollectPinnedKit(RE::Actor* actor) {
        std::vector<GearPin> pins;
        if (actor) {
            std::lock_guard lock(g_pinMx);
            std::ranges::copy_if(g_pins, std::back_inserter(pins),
                [id = actor->GetFormID()](const auto& pin) { return pin.follower == id; });
        }
        mission::PinTest isPinned;
        if (!pins.empty()) {
            isPinned = [pins = std::move(pins)](const RE::TESForm* form, const RE::ExtraDataList* list) {
                return std::ranges::any_of(
                    pins, [&](const auto& pin) { return pin.item == form->GetFormID() && pin.copy == CopyKey(list); });
            };
        }
        return mission::CollectKit(actor, NormalOutfitChest(actor), isPinned);
    }

    std::vector<GearPin> GearPins() {
        std::lock_guard lock(g_pinMx);
        return g_pins;
    }

    void RestoreGearPins(std::vector<GearPin> pins) {
        std::lock_guard lock(g_pinMx);
        g_pins = std::move(pins);
    }

    std::vector<RE::TESForm*> WithoutLockedGear(RE::Actor* actor, const std::vector<RE::TESForm*>& forms) {
        const auto kit = actor ? KeptKit(actor) : mission::Kit{};
        const auto pins = PinsIn(kit);
        std::vector<RE::TESForm*> out;
        for (auto* form : forms) {
            if (!form) {
                continue;
            }
            // An outfit holds item types, so a pinned copy keeps its type in.
            const bool pinned =
                std::ranges::any_of(kit.armor, [&](const auto& copy) { return copy.pinned && copy.form == form; });
            if (pinned || !form->As<RE::TESObjectARMO>() || pins.LockedBy(form).empty()) {
                out.push_back(form);
            }
        }
        return out;
    }

    std::string SetGearPin(const GearPin& pin, bool on, bool& outNeedsOutfitRefresh) {
        outNeedsOutfitRefresh = false;
        auto* actor = ActorByFormId(pin.follower);
        if (!actor || !IsNffFollower(actor)) {
            return "Not an NFF follower";
        }
        auto* form = RE::TESForm::LookupByID(pin.item);
        auto* bound = form ? form->As<RE::TESBoundObject>() : nullptr;
        if (!bound || !IsSendableGear(bound)) {
            return "That item cannot be locked";
        }
        auto* container = KitContainerFor(actor, bound);
        if (on) {
            const auto inv = container->GetInventory([&](RE::TESBoundObject& obj) { return &obj == bound; });
            const auto it = inv.find(bound);
            if (it == inv.end() || it->second.first <= 0 ||
                !std::ranges::contains(StacksOf(it->second.first, it->second.second.get(), false), pin.copy, &Stack::key)) {
                return "Not in their adventure kit";
            }
        }
        {
            std::lock_guard lock(g_pinMx);
            std::erase_if(g_pins, [&](const GearPin& old) {
                if (old.follower != pin.follower) {
                    return false;
                }
                if (old.item == pin.item && old.copy == pin.copy) {
                    return true;
                }
                const auto* other = on ? RE::TESForm::LookupByID(old.item) : nullptr;
                return other && mission::PinsClash(PieceOf(other), PieceOf(bound));
            });
            if (on) {
                g_pins.push_back(pin);
            }
        }
        logger::info("OutfitKit: {} {:08X} '{}' on {:08X}", on ? "pinned" : "unpinned", pin.item, bound->GetName(),
            pin.follower);
        if (container != static_cast<RE::TESObjectREFR*>(actor)) {
            outNeedsOutfitRefresh = true;
        } else {
            EquipOrQueue(actor, on ? "pinned gear," : "unpinned gear,");
        }
        return "ok";
    }

    mission::Kit MissionKit(RE::Actor* actor) {
        return WithFixedGear(WearTogether(KeptKit(actor)), actor);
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
                for (const auto& stack : StacksOf(pair.first, pair.second.get(), false)) {
                    auto row = GearRow(form, stack, ctx);
                    row["wornPlain"] = armorContainer != actor && IsImproved(stack.list);
                    arr.push_back(std::move(row));
                }
            }
        }
        // Weapons always from inventory (even when a Normal chest exists).
        for (const auto& [form, pair] : actor->GetInventory()) {
            if (!form || pair.first <= 0 || !form->As<RE::TESObjectWEAP>()) {
                continue;
            }
            for (const auto& stack : StacksOf(pair.first, pair.second.get(), false)) {
                arr.push_back(GearRow(form, stack, ctx));
            }
        }
        MarkEquipped(arr, actor);
        for (auto& row : arr) {
            row["canPin"] = IsSendableGear(RE::TESForm::LookupByID(row.value("formId", 0u)));
        }
        // Items the board can't move are listed only while they add Power.
        arr.erase(std::remove_if(arr.begin(), arr.end(),
                      [](const nlohmann::json& row) {
                          return !row.value("equipped", false) &&
                                 !IsSendableGear(RE::TESForm::LookupByID(row.value("formId", 0u)));
                      }),
            arr.end());
        SortKitRows(arr);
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
            { "heavy", pct(mission::GearClass::HeavyArmor) }, { "light", pct(mission::GearClass::LightArmor) },
            { "dualWields", mission::CanDualWield(actor) } };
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
            for (const auto& stack : StacksOf(entry->countDelta, entry, true)) {
                auto row = GearRow(bound, stack, ctx);
                // Counts in full on missions, but NFF dresses them in a plain copy of chest armor.
                row["wornPlain"] = viaChest && bound->As<RE::TESObjectARMO>() && IsImproved(stack.list);
                row["favorite"] = stack.favorite;
                arr.push_back(std::move(row));
            }
        }
        SortGearRows(arr);
        return arr;
    }

    std::string SendToAdventureKit(std::uint32_t followerFormId, std::uint32_t itemFormId, const std::string& copy,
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
        if (!bound || !IsSendableGear(bound)) {
            return "That item cannot go in the adventure kit";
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
        if (const auto lockedBy = PinsIn(KeptKit(actor)).LockedBy(bound); !lockedBy.empty()) {
            return std::format("{} is locked in that slot", lockedBy);
        }
        const auto moved = MoveCopies(player, container, bound, count, copy);
        if (moved < 1) {
            return "You no longer have that one free to send";
        }
        if (!viaChest) {
            EquipOrQueue(actor, "sent gear,");
        }
        const char* name = actor->GetDisplayFullName();
        const char* dest = bound->As<RE::TESObjectWEAP>() ? "inventory"
                                                          : (viaChest ? "Normal chest" : "inventory");
        logger::info("OutfitKit: sent {:08X} x{} to {:08X} {}", itemFormId, moved, followerFormId, dest);
        return std::format("Sent to {}'s adventure kit", name && name[0] ? name : "follower");
    }

    std::string RecallFromAdventureKit(std::uint32_t followerFormId, std::uint32_t itemFormId,
                                       const std::string& copy, std::int32_t count, bool& outNeedsOutfitRefresh) {
        outNeedsOutfitRefresh = false;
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
        {
            std::lock_guard lock(g_pinMx);
            if (std::ranges::any_of(g_pins, [&](const GearPin& pin) {
                    return pin.follower == followerFormId && pin.item == itemFormId && pin.copy == copy;
                })) {
                return "Unlock it first";
            }
        }
        const bool wasWorn = IsWearing(actor, bound);
        const auto take = MoveCopies(container, player, bound, count, copy);
        if (take < 1) {
            return "Not in their adventure kit";
        }
        if (wasWorn) {
            // Their next best piece goes on instead.
            if (viaChest) {
                outNeedsOutfitRefresh = true;
            } else {
                EquipOrQueue(actor, "recalled gear,");
            }
        }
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

        const auto best = KeptKit(actor);
        const auto& keepArmor = best.armor;
        const auto& keepWeapons = best.weapons;
        std::map<std::pair<RE::TESBoundObject*, std::string>, std::int32_t> keep;
        const auto need = [&](const auto& copies) {
            for (const auto& copy : copies) {
                ++keep[{ copy.form, CopyKey(copy.list) }];
            }
        };
        need(keepArmor);
        need(keepWeapons);

        const auto returnUnused = [&](RE::TESObjectREFR* container, bool weapons) {
            struct Give {
                RE::TESBoundObject* item;
                std::string key;
                std::int32_t count;
            };
            std::vector<Give> give;  // listed first: moving things changes the inventory
            for (const auto& [form, pair] : container->GetInventory()) {
                if (!form || pair.first <= 0 || !IsSendableGear(form) || form->IsWeapon() != weapons) {
                    continue;
                }
                for (auto& stack : StacksOf(pair.first, pair.second.get(), false)) {
                    const auto it = keep.find({ form, stack.key });
                    if (const auto spare = stack.count - (it != keep.end() ? it->second : 0); spare > 0) {
                        give.push_back({ form, std::move(stack.key), spare });
                    }
                }
            }
            std::int32_t returned = 0;
            for (const auto& g : give) {
                returned += MoveCopies(container, player, g.item, g.count, g.key);
            }
            return returned;
        };
        const auto armorReturned = returnUnused(armorContainer, false);
        outReturned = armorReturned + returnUnused(actor, true);

        EquipOrQueue(actor, "returned unused,");

        outNeedsOutfitRefresh = viaChest && (armorReturned > 0 || !keepArmor.empty());
        logger::info("OutfitKit: keep-best {:08X} returned {} viaChest={}", followerFormId, outReturned,
            viaChest);
        if (outReturned <= 0 && keepArmor.empty() && keepWeapons.empty()) {
            return "No gear to trim";
        }
        if (outReturned <= 0) {
            return "Nothing unused to return";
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
        if (IsBathing(actor)) {
            {
                std::lock_guard lock(g_dressMx);
                g_waiting[followerFormId] = 0;
            }
            if (done) {
                done("Outfit saved - they will change when they are done bathing");
            }
            return;
        }
        DressUnlessInScene(followerFormId, 0, std::move(done));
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
            if (!actor || !actor->Is3DLoaded() || actor->IsDead() || actor->IsInCombat() || IsBathing(actor) ||
                !NormalOutfitChest(actor)) {
                continue;
            }
            {
                std::lock_guard lock(g_dressMx);
                g_waiting.erase(id);
            }
            DressUnlessInScene(id, attempts, {});
        }

        std::vector<RE::FormID> equips;
        {
            std::lock_guard lock(g_dressMx);
            std::ranges::copy_if(
                g_equipWaiting, std::back_inserter(equips), [](auto id) { return !g_bare.contains(id); });
        }
        for (const auto id : equips) {
            auto* actor = ActorByFormId(id);
            if (!CanEquipNow(actor)) {
                continue;
            }
            {
                std::lock_guard lock(g_dressMx);
                g_equipWaiting.erase(id);
            }
            EquipBestKit(actor, "now free,");
        }

        std::vector<RE::FormID> bare;
        {
            std::lock_guard lock(g_dressMx);
            bare.assign(g_bare.begin(), g_bare.end());
        }
        for (const auto id : bare) {
            CheckBare(id);
        }
    }

    void QueueIfBare(RE::FormID id) {
        if (id >= 0xFF000000) {
            return;  // placed copies, such as portrait clones
        }
        {
            std::lock_guard lock(g_dressMx);
            g_bare.insert(id);
        }
        RunOnGame([id] { CheckBare(id); });
    }

    void DressAfterTrade(RE::Actor* actor) {
        if (IsAtHome(actor)) {
            TraceGear(actor, "inventory closed");
            EquipOrQueue(actor, "traded,");
        }
    }

    std::vector<model::FormRef> WaitingEquipRefs() {
        std::lock_guard lock(g_dressMx);
        std::vector<model::FormRef> out;
        for (const auto id : g_equipWaiting) {
            out.push_back(model::RefOfRuntimeId(id));
        }
        return out;
    }

    void RestoreWaitingEquips(const std::vector<model::FormRef>& refs) {
        std::lock_guard lock(g_dressMx);
        g_equipWaiting.clear();
        for (const auto& ref : refs) {
            if (const auto id = model::ResolveRuntimeId(ref)) {
                g_equipWaiting.insert(id);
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
