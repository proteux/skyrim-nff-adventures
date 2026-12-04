#include "mutation/EyesApply.h"

#include "Debug.h"
#include "model/FormRef.h"
#include "mutation/CatalogData.h"
#include "mutation/HairCatalog.h"
#include "mutation/Ids.h"
#include "mutation/OverlayApply.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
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

        std::string LowerEdid(const RE::BGSHeadPart* hp) {
            if (!hp) {
                return {};
            }
            const char* edid = hp->GetFormEditorID();
            if (!edid || !edid[0]) {
                return {};
            }
            std::string lower(edid);
            for (char& c : lower) {
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            return lower;
        }

        // Catalog keyword → editor-id substrings to accept (lowercase).
        std::vector<std::string_view> AliasesFor(std::string_view keyword) {
            if (keyword == "white") {
                return { "white", "ice", "albino", "grey", "gray" };
            }
            if (keyword == "green") {
                return { "green" };
            }
            if (keyword == "blue") {
                return { "blue" };
            }
            if (keyword == "vampire") {
                return { "vampire" };
            }
            return { keyword };
        }

        bool EditorMatchesKeyword(const RE::BGSHeadPart* hp, std::string_view keyword) {
            if (keyword.empty()) {
                return false;
            }
            const auto lower = LowerEdid(hp);
            if (lower.empty()) {
                return false;
            }
            for (const auto alias : AliasesFor(keyword)) {
                if (lower.find(alias) != std::string::npos) {
                    return true;
                }
            }
            return false;
        }

        bool IsEyeCandidate(const RE::BGSHeadPart* hp, bool female, RE::TESRace* race, std::string_view keyword) {
            if (!hp) {
                return false;
            }
            if (hp->type != RE::BGSHeadPart::HeadPartType::kEyes) {
                return false;
            }
            if (const_cast<RE::BGSHeadPart*>(hp)->IsExtraPart()) {
                return false;
            }
            if (!EditorMatchesKeyword(hp, keyword)) {
                return false;
            }
            // Color keywords should not pick vamp eyes unless asked.
            if (keyword != "vampire" && EditorMatchesKeyword(hp, "vampire")) {
                return false;
            }
            return SexMatches(hp, female) && RaceMatches(hp, race);
        }

        RE::BGSHeadPart* CurrentEyes(RE::Actor* actor) {
            if (!actor) {
                return nullptr;
            }
            auto* base = actor->GetActorBase();
            return base ? base->GetCurrentHeadPartByType(RE::BGSHeadPart::HeadPartType::kEyes) : nullptr;
        }

        RE::BGSHeadPart* ResolveEyes(const model::FormRef& ref) {
            auto* form = model::Resolve(ref);
            return form ? form->As<RE::BGSHeadPart>() : nullptr;
        }

        RE::BGSTextureSet* TextureForEyes(RE::BGSHeadPart* hp) {
            return hp ? hp->textureSet : nullptr;
        }

        bool CallEyesUtil(RE::Actor* actor, RE::BGSTextureSet* tex) {
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            if (!vm || !actor || !tex) {
                return false;
            }
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback;
            auto* args = RE::MakeFunctionArguments(static_cast<RE::TESObjectREFR*>(actor),
                static_cast<RE::TESForm*>(tex));
            const bool ok = vm->DispatchStaticCall("nffa_EyesUtil", "SetEyes", args, callback);
            if (!ok) {
                logger::warn("Eyes: DispatchStaticCall nffa_EyesUtil.SetEyes failed");
            }
            return ok;
        }

        // Soft path: Actor.SetEyeTexture (FaceGen-safe). No ChangeHeadPart remesh.
        bool WriteEyeTextureSoft(RE::Actor* actor, RE::BGSHeadPart* eyes, bool bypassGrace = false) {
            if (!actor || !eyes) {
                return false;
            }
            auto* tex = TextureForEyes(eyes);
            if (!tex) {
                return false;
            }
            if (!bypassGrace && !AppearanceWritesAllowed()) {
                return false;
            }
            return CallEyesUtil(actor, tex);
        }

        // Last resort — can disturb FaceGen custom hair. Prefer soft texture path.
        void WriteEyeSwapRemesh(RE::Actor* actor, RE::BGSHeadPart* from, RE::BGSHeadPart* to) {
            if (!actor || !to) {
                return;
            }
            if (from == to) {
                return;
            }
            if (from) {
                actor->ChangeHeadPart(from, to);
            } else if (auto* base = actor->GetActorBase()) {
                base->ChangeHeadPart(to);
            }
            actor->DoReset3D(false);
            actor->Update3DModel();
        }

        std::vector<std::uint32_t> CollectEyeCandidates(bool female, RE::TESRace* race, std::string_view keyword) {
            std::vector<std::uint32_t> out;
            auto* data = RE::TESDataHandler::GetSingleton();
            if (!data || keyword.empty()) {
                return out;
            }
            for (auto* hp : data->GetFormArray<RE::BGSHeadPart>()) {
                if (!IsEyeCandidate(hp, female, race, keyword)) {
                    continue;
                }
                out.push_back(hp->GetFormID());
            }
            std::sort(out.begin(), out.end());
            out.erase(std::unique(out.begin(), out.end()), out.end());
            return out;
        }

        // Most recently acquired eyes mut wins when several are present.
        std::string ActiveEyesKeyword(const FollowerState& state) {
            for (auto it = state.muts.rbegin(); it != state.muts.rend(); ++it) {
                auto kw = EyesKeywordFor(*it);
                if (!kw.empty()) {
                    return kw;
                }
            }
            return {};
        }

        bool EnsureAssignment(RE::Actor* actor, FollowerState& state, std::string_view keyword) {
            if (auto* chosen = ResolveEyes(state.eyesChosen);
                chosen && EditorMatchesKeyword(chosen, keyword)) {
                if (state.eyesOriginal.empty()) {
                    if (auto* cur = CurrentEyes(actor)) {
                        state.eyesOriginal = model::RefOf(cur);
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
            auto* current = CurrentEyes(actor);
            const auto currentId = current ? current->GetFormID() : 0u;
            const auto key = state.key.empty() ? model::RefOf(actor).key() : state.key;
            const auto candidates = CollectEyeCandidates(female, race, keyword);
            if (candidates.empty()) {
                NFFA_DEBUG("Eyes: no '{}' HeadPart for {}", keyword, key);
                return false;
            }

            std::uint32_t pickedId = StablePickHairFormId(key, currentId, candidates);
            if (!pickedId) {
                // Already wearing a matching eye — keep it.
                if (current && EditorMatchesKeyword(current, keyword) &&
                    std::find(candidates.begin(), candidates.end(), currentId) != candidates.end()) {
                    pickedId = currentId;
                } else {
                    pickedId = candidates[StableHairIndex(key, candidates.size())];
                }
            }
            auto* picked = RE::TESForm::LookupByID<RE::BGSHeadPart>(pickedId);
            if (!picked) {
                return false;
            }
            if (current) {
                state.eyesOriginal = model::RefOf(current);
            } else {
                state.eyesOriginal = {};
            }
            state.eyesChosen = model::RefOf(picked);
            logger::info("Eyes: {} [{}] {} -> {} ({:08X})", key, keyword,
                current ? current->GetFormEditorID() : "(none)", picked->GetFormEditorID(), pickedId);
            return true;
        }

        void ApplyEyeHeadPart(RE::Actor* actor, RE::BGSHeadPart* eyes, bool remeshFallback, bool bypassGrace) {
            if (!actor || !eyes) {
                return;
            }
            if (WriteEyeTextureSoft(actor, eyes, bypassGrace)) {
                return;
            }
            if (!remeshFallback) {
                NFFA_DEBUG("Eyes: soft texture deferred/unavailable for {:08X}", actor->GetFormID());
                return;
            }
            // No TNAM on HeadPart — remesh is the only option.
            if (!TextureForEyes(eyes)) {
                auto* cur = CurrentEyes(actor);
                WriteEyeSwapRemesh(actor, cur, eyes);
                logger::info("Eyes: remesh fallback (no TextureSet) on {:08X}", actor->GetFormID());
            }
        }

        void RestoreEyes(RE::Actor* actor, FollowerState& state) {
            if (state.eyesChosen.empty()) {
                return;
            }
            auto* orig = ResolveEyes(state.eyesOriginal);
            if (orig) {
                ApplyEyeHeadPart(actor, orig, /*remeshFallback=*/true, /*bypassGrace=*/false);
            } else if (auto* cur = CurrentEyes(actor); cur && TextureForEyes(cur)) {
                // No stored original — re-push current base eyes texture to clear soft override.
                WriteEyeTextureSoft(actor, cur);
            }
            state.eyesOriginal = {};
            state.eyesChosen = {};
        }
    }

    void ApplyEyes(RE::Actor* actor, FollowerState& state) {
        if (!actor) {
            return;
        }

        const auto want = ActiveEyesKeyword(state);
        if (want.empty()) {
            RestoreEyes(actor, state);
            return;
        }

        // Keyword changed (e.g. vamp → blue) — drop prior assignment so we re-pick.
        if (auto* chosen = ResolveEyes(state.eyesChosen);
            chosen && !EditorMatchesKeyword(chosen, want)) {
            RestoreEyes(actor, state);
        }

        if (!EnsureAssignment(actor, state, want)) {
            return;
        }
        auto* chosen = ResolveEyes(state.eyesChosen);
        if (!chosen) {
            state.eyesChosen = {};
            return;
        }
        // Always soft-apply when assigned (SetEyeTexture does not persist across 3D reload).
        ApplyEyeHeadPart(actor, chosen, /*remeshFallback=*/true, /*bypassGrace=*/false);
    }

    void ApplyEyesToClone(RE::Actor* clone, const FollowerState& state) {
        if (!clone || state.eyesChosen.empty()) {
            return;
        }
        auto* chosen = ResolveEyes(state.eyesChosen);
        if (!chosen) {
            return;
        }
        // Never remesh the booth clone for eyes — preserves FaceGen custom hair.
        ApplyEyeHeadPart(clone, chosen, /*remeshFallback=*/false, /*bypassGrace=*/true);
    }
}
