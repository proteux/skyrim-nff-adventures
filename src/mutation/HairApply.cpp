#include "mutation/HairApply.h"

#include "Debug.h"
#include "model/FormRef.h"
#include "mutation/HairCatalog.h"

#include <algorithm>
#include <vector>

namespace nffa::mutation {
    namespace {
        bool SexMatches(const RE::BGSHeadPart* hp, bool female) {
            if (!hp) {
                return false;
            }
            using Flag = RE::BGSHeadPart::Flag;
            const bool maleOnly = hp->flags.any(Flag::kMale) && !hp->flags.any(Flag::kFemale);
            const bool femaleOnly = hp->flags.any(Flag::kFemale) && !hp->flags.any(Flag::kMale);
            if (female) {
                return !maleOnly;
            }
            return !femaleOnly;
        }

        bool RaceMatches(const RE::BGSHeadPart* hp, RE::TESRace* race) {
            if (!hp || !race) {
                return false;
            }
            if (!hp->validRaces || hp->validRaces->forms.empty()) {
                return true;
            }
            return hp->validRaces->HasForm(race);
        }

        bool IsHairCandidate(const RE::BGSHeadPart* hp, bool female, RE::TESRace* race) {
            if (!hp) {
                return false;
            }
            if (hp->type != RE::BGSHeadPart::HeadPartType::kHair) {
                return false;
            }
            if (const_cast<RE::BGSHeadPart*>(hp)->IsExtraPart()) {
                return false;
            }
            return SexMatches(hp, female) && RaceMatches(hp, race);
        }

        RE::BGSHeadPart* CurrentHair(RE::Actor* actor) {
            if (!actor) {
                return nullptr;
            }
            auto* base = actor->GetActorBase();
            return base ? base->GetCurrentHeadPartByType(RE::BGSHeadPart::HeadPartType::kHair) : nullptr;
        }

        RE::BGSHeadPart* ResolveHair(const model::FormRef& ref) {
            auto* form = model::Resolve(ref);
            return form ? form->As<RE::BGSHeadPart>() : nullptr;
        }

        void WriteHairSwap(RE::Actor* actor, RE::BGSHeadPart* from, RE::BGSHeadPart* to) {
            if (!actor || !to) {
                return;
            }
            if (from == to) {
                return;
            }
            if (from) {
                actor->ChangeHeadPart(from, to);
            } else {
                // No current hair part — fall back to ActorBase ChangeHeadPart.
                if (auto* base = actor->GetActorBase()) {
                    base->ChangeHeadPart(to);
                }
            }
            actor->DoReset3D(false);
            actor->Update3DModel();
        }

        std::vector<std::uint32_t> CollectHairCandidates(bool female, RE::TESRace* race) {
            std::vector<std::uint32_t> out;
            auto* data = RE::TESDataHandler::GetSingleton();
            if (!data) {
                return out;
            }
            for (auto* hp : data->GetFormArray<RE::BGSHeadPart>()) {
                if (!IsHairCandidate(hp, female, race)) {
                    continue;
                }
                out.push_back(hp->GetFormID());
            }
            std::sort(out.begin(), out.end());
            out.erase(std::unique(out.begin(), out.end()), out.end());
            return out;
        }

        bool EnsureAssignment(RE::Actor* actor, FollowerState& state) {
            if (!state.hairChosen.empty() && ResolveHair(state.hairChosen)) {
                if (state.hairOriginal.empty()) {
                    // Legacy / partial — capture current as original if missing.
                    if (auto* cur = CurrentHair(actor)) {
                        state.hairOriginal = model::RefOf(cur);
                    }
                }
                return true;
            }

            auto* base = actor ? actor->GetActorBase() : nullptr;
            if (!actor || !base) {
                return false;
            }
            const bool female = base->GetSex() == RE::SEX::kFemale;
            auto* race = base->GetRace();
            auto* current = CurrentHair(actor);
            const auto currentId = current ? current->GetFormID() : 0u;
            const auto key = state.key.empty() ? model::RefOf(actor).key() : state.key;
            const auto candidates = CollectHairCandidates(female, race);
            const auto pickedId = StablePickHairFormId(key, currentId, candidates);
            if (!pickedId) {
                NFFA_DEBUG("Hair: no alternate HeadPart for {}", key);
                return false;
            }
            auto* picked = RE::TESForm::LookupByID<RE::BGSHeadPart>(pickedId);
            if (!picked) {
                return false;
            }
            if (current) {
                state.hairOriginal = model::RefOf(current);
            } else {
                state.hairOriginal = {};
            }
            state.hairChosen = model::RefOf(picked);
            logger::info("Hair: {} {} -> {} ({:08X})", key, current ? current->GetFormEditorID() : "(none)",
                picked->GetFormEditorID(), pickedId);
            return true;
        }
    }

    void ApplyHair(RE::Actor* actor, FollowerState& state) {
        if (!actor) {
            return;
        }

        if (!state.Has(MutId::HairShift)) {
            if (!state.hairChosen.empty()) {
                auto* cur = CurrentHair(actor);
                auto* orig = ResolveHair(state.hairOriginal);
                if (orig && cur != orig) {
                    WriteHairSwap(actor, cur, orig);
                }
                state.hairOriginal = {};
                state.hairChosen = {};
            }
            return;
        }

        if (!EnsureAssignment(actor, state)) {
            return;
        }
        auto* chosen = ResolveHair(state.hairChosen);
        if (!chosen) {
            state.hairChosen = {};
            return;
        }
        auto* cur = CurrentHair(actor);
        if (cur != chosen) {
            WriteHairSwap(actor, cur, chosen);
        }
    }

    void ApplyHairToClone(RE::Actor* clone, const FollowerState& state) {
        if (!clone || state.hairChosen.empty()) {
            return;
        }
        auto* chosen = ResolveHair(state.hairChosen);
        if (!chosen) {
            return;
        }
        auto* cur = CurrentHair(clone);
        if (cur != chosen) {
            WriteHairSwap(clone, cur, chosen);
        }
    }
}
