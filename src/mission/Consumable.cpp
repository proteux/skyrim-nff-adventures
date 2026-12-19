#include "mission/Consumable.h"

#include "model/FormRef.h"

#include <algorithm>
#include <cmath>

namespace nffa::mission {
    namespace {
        using Archetype = RE::EffectSetting::Archetype;

        bool IsRestoreArchetype(Archetype arch) {
            return arch == Archetype::kValueModifier || arch == Archetype::kPeakValueModifier ||
                   arch == Archetype::kDualValueModifier;
        }

        std::vector<ConsumableEffectHint> EffectsFromMagic(RE::MagicItem* magic) {
            std::vector<ConsumableEffectHint> out;
            if (!magic) {
                return out;
            }
            for (auto* effect : magic->effects) {
                if (!effect || !effect->baseEffect) {
                    continue;
                }
                auto* base = effect->baseEffect;
                ConsumableEffectHint hint;
                hint.actorValue = static_cast<std::uint32_t>(base->data.primaryAV);
                hint.magnitude = std::fabs(effect->GetMagnitude());
                hint.duration = static_cast<float>(effect->GetDuration());
                hint.hostile = base->IsHostile() || base->IsDetrimental() || effect->IsHostile();
                // Restore-ish: non-hostile value mods on vital pools.
                const auto arch = base->GetArchetype();
                hint.restore = !hint.hostile && IsRestoreArchetype(arch) &&
                               (hint.actorValue == kAvHealth || hint.actorValue == kAvMagicka ||
                                   hint.actorValue == kAvStamina);
                // Fortify skills also use value modifiers; leave restore false for those.
                if (hint.actorValue >= kAvOneHanded && hint.actorValue <= kAvEnchanting) {
                    hint.restore = false;
                }
                out.push_back(hint);
            }
            return out;
        }
    }

    bool IsPackableConsumable(RE::TESForm* form) {
        if (!form || !form->GetPlayable()) {
            return false;
        }
        if (form->As<RE::AlchemyItem>()) {
            return true;
        }
        if (form->As<RE::ScrollItem>()) {
            return true;
        }
        return false;
    }

    const char* ConsumableKindName(RE::TESForm* form) {
        if (!form) {
            return "Item";
        }
        if (auto* alch = form->As<RE::AlchemyItem>()) {
            if (alch->IsFood()) {
                return "Food";
            }
            if (alch->IsPoison()) {
                return "Poison";
            }
            return "Potion";
        }
        if (form->As<RE::ScrollItem>()) {
            return "Scroll";
        }
        return "Item";
    }

    std::vector<ConsumableEffectHint> CollectEffectHints(RE::TESForm* form) {
        if (auto* alch = form ? form->As<RE::AlchemyItem>() : nullptr) {
            return EffectsFromMagic(alch);
        }
        if (auto* scroll = form ? form->As<RE::ScrollItem>() : nullptr) {
            return EffectsFromMagic(scroll);
        }
        return {};
    }

    void ScoreConsumableForm(RE::TESForm* form, Family family, const std::vector<SkillDemand>& demands,
        float& qualityOut, float& appropriatenessOut, float& powerOut) {
        qualityOut = 0.0f;
        appropriatenessOut = 0.0f;
        powerOut = 0.0f;
        if (!form) {
            return;
        }
        const auto effects = CollectEffectHints(form);
        const float gold = static_cast<float>(form->GetGoldValue());
        qualityOut = ConsumableQualityFromEffects(effects, gold);
        appropriatenessOut = BestAppropriateness(effects, family, demands);
        powerOut = ConsumablePower(qualityOut, appropriatenessOut);
    }

    bool FillStagedConsumable(RE::TESForm* form, std::uint32_t memberFormId, Family family,
        const std::vector<SkillDemand>& demands, StagedConsumable& out) {
        if (!IsPackableConsumable(form)) {
            return false;
        }
        // Crafted / temporary alchemy has no owning plugin — keep runtime formId so we can
        // take/return by LookupByID. Plugin+localId still preferred when RefOf works.
        const auto ref = model::RefOf(form);
        const char* name = form->GetName();
        out.memberFormId = memberFormId;
        out.plugin = ref.plugin;
        out.localId = ref.localId;
        out.formId = form->GetFormID();
        out.name = name && name[0] ? name : ConsumableKindName(form);
        ScoreConsumableForm(form, family, demands, out.quality, out.appropriateness, out.power);
        return out.formId != 0 || !ref.empty();
    }

    nlohmann::json PlayerConsumablesJson(Family family, const std::vector<SkillDemand>& demands) {
        nlohmann::json arr = nlohmann::json::array();
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) {
            return arr;
        }
        for (const auto& [form, pair] : player->GetInventory()) {
            if (!form || pair.first <= 0 || !IsPackableConsumable(form)) {
                continue;
            }
            float quality = 0.0f;
            float appropriateness = 0.0f;
            float power = 0.0f;
            ScoreConsumableForm(form, family, demands, quality, appropriateness, power);
            const auto ref = model::RefOf(form);
            const char* name = form->GetName();
            arr.push_back({ { "name", name && name[0] ? name : ConsumableKindName(form) },
                { "kind", ConsumableKindName(form) }, { "count", pair.first }, { "formId", form->GetFormID() },
                { "plugin", ref.plugin }, { "localId", ref.localId }, { "quality", quality },
                { "appropriateness", appropriateness }, { "power", power },
                { "match", AppropriatenessHint(appropriateness) } });
        }
        std::sort(arr.begin(), arr.end(), [](const nlohmann::json& a, const nlohmann::json& b) {
            const float pa = a.value("power", 0.0f);
            const float pb = b.value("power", 0.0f);
            if (pa != pb) {
                return pa > pb;
            }
            return a.value("name", "") < b.value("name", "");
        });
        return arr;
    }

    bool TakeConsumableFromPlayer(RE::TESForm* form) {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* bound = form ? form->As<RE::TESBoundObject>() : nullptr;
        if (!player || !bound || !IsPackableConsumable(form)) {
            return false;
        }
        std::int32_t have = 0;
        for (const auto& [f, pair] : player->GetInventory()) {
            if (f == form) {
                have = pair.first;
                break;
            }
        }
        if (have < 1) {
            return false;
        }
        player->RemoveItem(bound, 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
        return true;
    }

    bool ReturnConsumableToPlayer(RE::TESForm* form) {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* bound = form ? form->As<RE::TESBoundObject>() : nullptr;
        if (!player || !bound) {
            return false;
        }
        player->AddObjectToContainer(bound, nullptr, 1, nullptr);
        return true;
    }

    bool ReturnConsumableToPlayer(const StagedConsumable& item) {
        RE::TESForm* form = nullptr;
        if (!item.plugin.empty() && item.localId != 0) {
            model::FormRef ref;
            ref.plugin = item.plugin;
            ref.localId = item.localId;
            form = model::Resolve(ref);
        }
        if (!form && item.formId != 0) {
            form = RE::TESForm::LookupByID(item.formId);
        }
        return ReturnConsumableToPlayer(form);
    }
}
