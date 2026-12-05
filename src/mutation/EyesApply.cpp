#include "mutation/EyesApply.h"

#include "Debug.h"
#include "model/FormRef.h"
#include "mutation/CatalogData.h"
#include "mutation/HairCatalog.h"
#include "mutation/Ids.h"
#include "mutation/OverlayApply.h"
#include "mutation/SKEEOverlay.h"

#include <RE/B/BSLightingShaderProperty.h>
#include <RE/B/BSVisit.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace nffa::mutation {
    namespace {
        constexpr skee::skee_u8 kNoIndex = skee::OverrideParam::kIndexMax;
        // Match Beast_Eye / MTF RaceMenu connector: emissive color + multiple only.
        // Do NOT set tint, glow-map texture, or GlowMap flags — those crash Community Shaders
        // (TruePBR SetupMaterial) on FaceGen eye materials.
        struct EyeGlow {
            std::uint32_t rgb;
            float multiple;
        };
        // Beast_Eye.json eyeglow param1=8944423 (0x887B27), param2=3.
        constexpr EyeGlow kWereGlow{ 0x887B27, 3.0f };
        constexpr EyeGlow kVampGlow{ 0xAA2828, 3.0f };
        constexpr const char* kFallbackEyeNodes[] = { "Eyes" };

        RE::BGSTextureSet* LookupTxst(RE::FormID localId, const char* plugin) {
            auto* data = RE::TESDataHandler::GetSingleton();
            auto* form = data ? data->LookupForm(localId, plugin) : nullptr;
            return form ? form->As<RE::BGSTextureSet>() : nullptr;
        }

        // Curated TextureSets from MTF_Plugin_RaceMenu._eyeLookTexture (Beast_Eye uses orc_yellow).
        RE::BGSTextureSet* CuratedEyeTex(std::string_view keyword) {
            if (keyword == "yellow") {
                return LookupTxst(0x40254, "Skyrim.esm");  // orc_yellow
            }
            if (keyword == "vampire") {
                if (auto* vamp = LookupTxst(0x6F89, "Dawnguard.esm")) {
                    return vamp;
                }
                return LookupTxst(0xE7AEF, "Skyrim.esm");
            }
            return nullptr;
        }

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
            if (keyword == "yellow") {
                return { "yellow", "gold", "amber" };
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

        std::optional<EyeGlow> GlowForKeyword(std::string_view keyword) {
            if (keyword == "vampire") {
                return kVampGlow;
            }
            if (keyword == "yellow") {
                return kWereGlow;
            }
            return std::nullopt;
        }

        bool IsFemaleActor(RE::Actor* actor) {
            auto* base = actor ? actor->GetActorBase() : nullptr;
            return base && base->GetSex() == RE::SEX::kFemale;
        }

        bool IsEyeGeometry(RE::BSGeometry* geom) {
            if (!geom) {
                return false;
            }
            auto* shaderProp = geom->GetGeometryRuntimeData().shaderProperty.get();
            auto* lighting = shaderProp ? netimmerse_cast<RE::BSLightingShaderProperty*>(shaderProp) : nullptr;
            if (lighting && lighting->flags.any(RE::BSShaderProperty::EShaderPropertyFlag::kEyeReflect)) {
                return true;
            }
            const char* name = geom->name.c_str();
            if (!name || !*name) {
                return false;
            }
            std::string lower(name);
            for (char& c : lower) {
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            return lower.find("eyes") != std::string::npos;
        }

        std::vector<std::string> CollectEyeNodeNames(RE::Actor* actor) {
            std::vector<std::string> out;
            std::unordered_set<std::string> seen;
            auto add = [&](const char* name) {
                if (!name || !*name) {
                    return;
                }
                if (seen.insert(name).second) {
                    out.emplace_back(name);
                }
            };
            // RaceMenu connector: HeadPart editor ID is the live eye node name.
            if (auto* eyes = CurrentEyes(actor)) {
                add(eyes->GetFormEditorID());
            }
            auto* root = actor ? actor->Get3D(false) : nullptr;
            if (root) {
                RE::BSVisit::TraverseScenegraphGeometries(root, [&](RE::BSGeometry* geom) {
                    if (IsEyeGeometry(geom)) {
                        add(geom->name.c_str());
                    }
                    return RE::BSVisit::BSVisitControl::kContinue;
                });
            }
            for (const char* name : kFallbackEyeNodes) {
                add(name);
            }
            return out;
        }

        // Emissive only — mirrors MTF_Plugin_RaceMenu._applyEyeGlowNode.
        bool ApplyOverrideEyeGlow(RE::Actor* actor, const EyeGlow& glow) {
            auto* ov = GetOverrideApi();
            if (!ov || !actor) {
                return false;
            }
            const bool female = IsFemaleActor(actor);
            const auto nodes = CollectEyeNodeNames(actor);
            if (nodes.empty()) {
                return false;
            }
            skee::IntVariant color(static_cast<skee::skee_i32>(glow.rgb & 0x00FFFFFFu));
            skee::FloatVariant multiple(glow.multiple);
            for (const auto& node : nodes) {
                ov->AddNodeOverride(actor, female, node.c_str(), skee::OverrideParam::kParam_ShaderEmissiveColor,
                    kNoIndex, color);
                ov->AddNodeOverride(actor, female, node.c_str(), skee::OverrideParam::kParam_ShaderEmissiveMultiple,
                    kNoIndex, multiple);
            }
            if (auto* root = actor->Get3D(false)) {
                ov->ApplyNodeOverrides(actor, reinterpret_cast<skee::NiAVObject*>(root), true);
            }
            logger::info("Eyes: glow {:08X} rgb={:06X} mult={:.1f} nodes={}", actor->GetFormID(), glow.rgb,
                glow.multiple, nodes.size());
            return true;
        }

        void ClearOverrideEyeGlow(RE::Actor* actor) {
            auto* ov = GetOverrideApi();
            if (!ov || !actor) {
                return;
            }
            const bool female = IsFemaleActor(actor);
            const auto nodes = CollectEyeNodeNames(actor);
            for (const auto& node : nodes) {
                ov->RemoveNodeOverride(actor, female, node.c_str(),
                    skee::OverrideParam::kParam_ShaderEmissiveColor, kNoIndex);
                ov->RemoveNodeOverride(actor, female, node.c_str(),
                    skee::OverrideParam::kParam_ShaderEmissiveMultiple, kNoIndex);
                // Strip any prior crashy overrides from older NFFA builds.
                ov->RemoveNodeOverride(actor, female, node.c_str(), skee::OverrideParam::kParam_ShaderTintColor,
                    kNoIndex);
                ov->RemoveNodeOverride(actor, female, node.c_str(), skee::OverrideParam::kParam_ShaderTexture, 0);
                ov->RemoveNodeOverride(actor, female, node.c_str(), skee::OverrideParam::kParam_ShaderTexture, 3);
            }
            if (auto* root = actor->Get3D(false)) {
                ov->ApplyNodeOverrides(actor, reinterpret_cast<skee::NiAVObject*>(root), true);
            }
        }

        void SyncEyeGlow(RE::Actor* actor, std::string_view keyword, bool bypassGrace) {
            if (!actor) {
                return;
            }
            if (!bypassGrace && !AppearanceWritesAllowed()) {
                return;
            }
            InitOverrideApi();
            // Only apply mut glow. Do not clear when keyword has none — MTF tattoo eye glow
            // lives on the same Eye nodes and must survive ZealDivine/etc. soft texture swaps.
            if (const auto glow = GlowForKeyword(keyword)) {
                ApplyOverrideEyeGlow(actor, *glow);
            }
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
            ClearOverrideEyeGlow(actor);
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

        // Beast_Eye path: curated TextureSet (orc_yellow / vamp) + soft emissive glow.
        if (auto* curated = CuratedEyeTex(want)) {
            if (state.eyesOriginal.empty()) {
                if (auto* cur = CurrentEyes(actor)) {
                    state.eyesOriginal = model::RefOf(cur);
                }
            }
            // Drop legacy HeadPart yellow/amber picks; store the TextureSet form instead.
            if (ResolveEyes(state.eyesChosen) || state.eyesChosen.empty()) {
                state.eyesChosen = model::RefOf(curated);
                logger::info("Eyes: {} [{}] curated TextureSet {:08X}", state.key, want, curated->GetFormID());
            }
            if (AppearanceWritesAllowed()) {
                CallEyesUtil(actor, curated);
                SyncEyeGlow(actor, want, /*bypassGrace=*/false);
            }
            return;
        }

        // Leaving a curated TextureSet assignment for a HeadPart keyword.
        if (!state.eyesChosen.empty() && !ResolveEyes(state.eyesChosen)) {
            RestoreEyes(actor, state);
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
        SyncEyeGlow(actor, want, /*bypassGrace=*/false);
    }

    void ApplyEyesToClone(RE::Actor* clone, const FollowerState& state) {
        if (!clone || state.eyesChosen.empty()) {
            return;
        }
        const auto want = ActiveEyesKeyword(state);
        if (auto* curated = CuratedEyeTex(want)) {
            CallEyesUtil(clone, curated);
            SyncEyeGlow(clone, want, /*bypassGrace=*/true);
            return;
        }
        auto* chosen = ResolveEyes(state.eyesChosen);
        if (!chosen) {
            return;
        }
        // Never remesh the booth clone for eyes — preserves FaceGen custom hair.
        ApplyEyeHeadPart(clone, chosen, /*remeshFallback=*/false, /*bypassGrace=*/true);
        SyncEyeGlow(clone, want, /*bypassGrace=*/true);
    }

    void CopySubjectEyeGlowToClone(RE::Actor* subject, RE::Actor* clone) {
        if (!subject || !clone || subject == clone) {
            return;
        }
        if (!clone->Is3DLoaded()) {
            return;
        }
        InitOverrideApi();
        auto* ov = GetOverrideApi();
        if (!ov) {
            return;
        }

        class CaptureInt final : public skee::IOverrideInterface::GetVariant {
        public:
            void Int(const skee::skee_i32 v) override {
                value = v;
                got = true;
            }
            void Float(const float) override {}
            void String(const char*) override {}
            void Bool(const bool) override {}
            void TextureSet(const skee::BGSTextureSet*) override {}
            skee::skee_i32 value = 0;
            bool got = false;
        };
        class CaptureFloat final : public skee::IOverrideInterface::GetVariant {
        public:
            void Int(const skee::skee_i32) override {}
            void Float(const float v) override {
                value = v;
                got = true;
            }
            void String(const char*) override {}
            void Bool(const bool) override {}
            void TextureSet(const skee::BGSTextureSet*) override {}
            float value = 0.0f;
            bool got = false;
        };

        const bool female = IsFemaleActor(subject);
        std::unordered_set<std::string> nodes;
        for (const auto& n : CollectEyeNodeNames(subject)) {
            nodes.insert(n);
        }
        for (const auto& n : CollectEyeNodeNames(clone)) {
            nodes.insert(n);
        }

        std::uint32_t written = 0;
        for (const auto& node : nodes) {
            CaptureInt color;
            // Live pulse first (MTF), then stored override.
            if (!ov->GetNodeProperty(subject, false, node.c_str(),
                    skee::OverrideParam::kParam_ShaderEmissiveColor, kNoIndex, color) ||
                !color.got || color.value == 0) {
                color.got = false;
                color.value = 0;
                ov->GetNodeOverride(subject, female, node.c_str(),
                    skee::OverrideParam::kParam_ShaderEmissiveColor, kNoIndex, color);
            }
            CaptureFloat mult;
            if (!ov->GetNodeProperty(subject, false, node.c_str(),
                    skee::OverrideParam::kParam_ShaderEmissiveMultiple, kNoIndex, mult) ||
                !mult.got || mult.value <= 0.0f) {
                mult.got = false;
                mult.value = 0.0f;
                ov->GetNodeOverride(subject, female, node.c_str(),
                    skee::OverrideParam::kParam_ShaderEmissiveMultiple, kNoIndex, mult);
            }
            if (!color.got && !mult.got) {
                continue;
            }
            if (color.got && color.value != 0) {
                skee::IntVariant tint(color.value);
                ov->AddNodeOverride(clone, female, node.c_str(),
                    skee::OverrideParam::kParam_ShaderEmissiveColor, kNoIndex, tint);
            }
            if (mult.got && mult.value > 0.0f) {
                skee::FloatVariant strength(mult.value);
                ov->AddNodeOverride(clone, female, node.c_str(),
                    skee::OverrideParam::kParam_ShaderEmissiveMultiple, kNoIndex, strength);
            }
            ++written;
        }

        // Material fallback when NiOverride store/pulse is empty but eyes still glow.
        if (written == 0) {
            auto* root = subject->Get3D(false);
            std::optional<EyeGlow> fromMat;
            if (root) {
                RE::BSVisit::TraverseScenegraphGeometries(root, [&](RE::BSGeometry* geom) {
                    if (!IsEyeGeometry(geom) || fromMat) {
                        return RE::BSVisit::BSVisitControl::kContinue;
                    }
                    auto* shaderProp = geom->GetGeometryRuntimeData().shaderProperty.get();
                    auto* lighting =
                        shaderProp ? netimmerse_cast<RE::BSLightingShaderProperty*>(shaderProp) : nullptr;
                    if (!lighting || !lighting->emissiveColor || lighting->emissiveMult <= 1.01f) {
                        return RE::BSVisit::BSVisitControl::kContinue;
                    }
                    const auto& c = *lighting->emissiveColor;
                    const auto rgb = (static_cast<std::uint32_t>(std::clamp(c.red, 0.0f, 1.0f) * 255.0f + 0.5f) << 16) |
                                     (static_cast<std::uint32_t>(std::clamp(c.green, 0.0f, 1.0f) * 255.0f + 0.5f) << 8) |
                                     static_cast<std::uint32_t>(std::clamp(c.blue, 0.0f, 1.0f) * 255.0f + 0.5f);
                    if (rgb == 0) {
                        return RE::BSVisit::BSVisitControl::kContinue;
                    }
                    fromMat = EyeGlow{ rgb, lighting->emissiveMult };
                    return RE::BSVisit::BSVisitControl::kStop;
                });
            }
            if (fromMat && ApplyOverrideEyeGlow(clone, *fromMat)) {
                written = 1;
                logger::info("Eyes: booth copied material glow {:06X}×{:.1f} {:08X} -> {:08X}", fromMat->rgb,
                    fromMat->multiple, subject->GetFormID(), clone->GetFormID());
            }
        } else if (auto* root = clone->Get3D(false)) {
            ov->ApplyNodeOverrides(clone, reinterpret_cast<skee::NiAVObject*>(root), true);
            logger::info("Eyes: booth copied glow overrides ({}) {:08X} -> {:08X}", written, subject->GetFormID(),
                clone->GetFormID());
        }
    }
}
