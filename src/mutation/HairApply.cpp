#include "mutation/HairApply.h"

#include "Debug.h"
#include "model/FormRef.h"
#include "mutation/CatalogData.h"
#include "mutation/HairCatalog.h"
#include "mutation/SoftDeps.h"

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
            // Non-playable hairs are one NPC's own (and Sera's bundled copy).
            if (!hp->flags.any(RE::BGSHeadPart::Flag::kPlayable)) {
                return false;
            }
            return SexMatches(hp, female) && RaceMatches(hp, race);
        }

        // The plugin that adds the hair, not the last to edit it: a patch can't move a hair into the pool.
        std::string_view DefiningPlugin(RE::BGSHeadPart* hp) {
            auto* file = hp ? hp->GetFile(0) : nullptr;
            return file ? file->GetFilename() : std::string_view{};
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

        // Hairs from the catalog's hairPlugins (KS Hairdo's by default) that fit this follower; base game
        // hairs only when none do, so random mod hairs never show up.
        std::vector<std::uint32_t> CollectHairCandidates(bool female, RE::TESRace* race, bool& usedFallback) {
            usedFallback = false;
            std::vector<std::uint32_t> listed;
            std::vector<std::uint32_t> fallback;
            auto* data = RE::TESDataHandler::GetSingleton();
            const auto* def = FindMutDef(MutId::HairShift);
            if (!data || !def) {
                return listed;
            }
            for (auto* hp : data->GetFormArray<RE::BGSHeadPart>()) {
                if (!IsHairCandidate(hp, female, race)) {
                    continue;
                }
                switch (HairPoolFor(DefiningPlugin(hp), def->hairPlugins, def->hairVanillaFallback)) {
                case HairPool::Listed:
                    listed.push_back(hp->GetFormID());
                    break;
                case HairPool::Fallback:
                    fallback.push_back(hp->GetFormID());
                    break;
                case HairPool::None:
                    break;
                }
            }
            auto& out = listed.empty() ? fallback : listed;
            usedFallback = listed.empty() && !fallback.empty();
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
            bool usedFallback = false;
            const auto candidates = CollectHairCandidates(female, race, usedFallback);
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
            logger::info("Hair: {} {} -> {} ({:08X}, {}{})", key, current ? current->GetFormEditorID() : "(none)",
                picked->GetFormEditorID(), pickedId, DefiningPlugin(picked), usedFallback ? ", fallback" : "");
            return true;
        }
    }

    void ApplyHair(RE::Actor* actor, FollowerState& state) {
        if (!actor) {
            return;
        }
        // Any swap (or putting the old hair back) rebuilds the head, dark without the fix. The state waits.
        if (!FaceRebuildSafe()) {
            if (state.Has(MutId::HairShift) || !state.hairChosen.empty()) {
                NFFA_DEBUG("Hair: {} skipped, no Face Discoloration Fix", state.key);
            }
            return;
        }

        if (!state.Has(MutId::HairShift)) {
            if (!state.hairChosen.empty()) {
                auto* cur = CurrentHair(actor);
                auto* orig = ResolveHair(state.hairOriginal);
                if (orig && cur != orig) {
                    WriteHairSwap(actor, cur, orig);
                    state.headRebuilt = true;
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
            state.headRebuilt = true;
        }
    }

}
