#include "mutation/Facts.h"

#include "mutation/State.h"

namespace nffa::mutation {
    namespace {
        template <class T>
        T* Form(const model::FormRef& ref) {
            auto* data = RE::TESDataHandler::GetSingleton();
            auto* form = data ? data->LookupForm(ref.localId, ref.plugin) : nullptr;
            return form ? form->As<T>() : nullptr;
        }
    }

    FollowerFacts FactsOf(RE::Actor* actor, const FollowerState& state) {
        FollowerFacts facts;
        if (!actor) {
            return facts;
        }
        auto* race = actor->GetRace();
        if (state.wereTransformed && !state.raceOriginal.empty()) {
            if (auto* own = Form<RE::TESRace>(state.raceOriginal)) {
                race = own;
            }
        }
        if (const char* id = race ? race->GetFormEditorID() : nullptr) {
            facts.race = id;
        }
        auto* base = actor->GetActorBase();
        facts.female = base && base->GetSex() == RE::SEX::kFemale;
        facts.hasKeyword = [actor](const std::string& id) {
            auto* keyword = RE::TESForm::LookupByEditorID<RE::BGSKeyword>(id);
            return keyword && actor->HasKeyword(keyword);
        };
        facts.inFaction = [actor](const model::FormRef& ref) {
            auto* faction = Form<RE::TESFaction>(ref);
            return faction && actor->IsInFaction(faction);
        };
        facts.hasSpell = [actor](const model::FormRef& ref) {
            auto* spell = Form<RE::SpellItem>(ref);
            return spell && actor->HasSpell(spell);
        };
        facts.isFollower = [actor, base](const model::FormRef& ref) {
            auto* form = Form<RE::TESForm>(ref);
            return form && (form == actor || form == base);
        };
        return facts;
    }

    bool HasActiveEffect(RE::Actor* actor, const model::FormRef& ref) {
        auto* wanted = Form<RE::EffectSetting>(ref);
        auto* target = actor ? actor->AsMagicTarget() : nullptr;
        if (!wanted || !target) {
            return false;
        }
        bool found = false;
        target->VisitActiveEffects([&](RE::ActiveEffect* effect) {
            using Flag = RE::ActiveEffect::Flag;
            if (effect && effect->GetBaseObject() == wanted && effect->flags.none(Flag::kInactive, Flag::kDispelled)) {
                found = true;
                return RE::BSContainer::ForEachResult::kStop;
            }
            return RE::BSContainer::ForEachResult::kContinue;
        });
        return found;
    }
}
