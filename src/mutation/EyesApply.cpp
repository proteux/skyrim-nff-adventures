#include "mutation/EyesApply.h"

#include "Debug.h"
#include "model/FormRef.h"
#include "mutation/CatalogData.h"
#include "mutation/HairCatalog.h"
#include "mutation/Ids.h"
#include "mutation/OverlayApply.h"
#include "mutation/SKEEOverlay.h"
#include "portrait/Settings.h"

#include <RE/B/BSLightingShaderProperty.h>
#include <RE/B/BSVisit.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace nffa::mutation {
    namespace {
        constexpr skee::skee_u8 kNoIndex = skee::OverrideParam::kIndexMax;
        constexpr skee::skee_u8 kDiffuseIndex = 0;
        constexpr skee::skee_u8 kGlowMapIndex = 3;
        // Soft eye glow (VampireReal / WereReal). OwnEmit alone is ignored by the eye shader —
        // need a glow-map (slot 3) + kGlowMap, and a vivid diffuse when available.
        struct EyeGlow {
            std::uint32_t rgb;
            float multiple;
            const char* diffuseRel;  // under Data/Textures, NiOverride backslash form
        };
        constexpr EyeGlow kVampGlow{ 0xFF2020, 12.0f, "actors\\character\\eyes\\eyevampire_01.dds" };
        constexpr EyeGlow kWereGlow{ 0xFFE010, 12.0f, "actors\\character\\eyes\\eyewerewolf.dds" };
        constexpr const char* kEyeGlowMap = "actors\\character\\overlays\\NFFA\\eye_glow.dds";
        constexpr const char* kFallbackEyeNodes[] = { "Eyes" };

        bool TextureLooseExists(const char* niPath) {
            if (!niPath || !*niPath) {
                return false;
            }
            std::string norm(niPath);
            std::replace(norm.begin(), norm.end(), '\\', '/');
            const auto full = portrait::GameDir() / "Data" / "Textures" / norm;
            std::error_code ec;
            return std::filesystem::is_regular_file(full, ec);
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
                // Prefer werewolf/beast/gold; amber is a muted last resort.
                return { "werewolf", "beast", "gold", "yellow", "amber" };
            }
            return { keyword };
        }

        // Higher = better wild-animal yellow. Amber alone is weak.
        int YellowPickRank(const RE::BGSHeadPart* hp) {
            const auto lower = LowerEdid(hp);
            if (lower.empty()) {
                return 0;
            }
            if (lower.find("werewolf") != std::string::npos || lower.find("beast") != std::string::npos) {
                return 3;
            }
            if (lower.find("gold") != std::string::npos || lower.find("yellow") != std::string::npos) {
                return 2;
            }
            if (lower.find("amber") != std::string::npos) {
                return 1;
            }
            return 0;
        }

        bool IsWeakYellowPick(const RE::BGSHeadPart* hp) { return YellowPickRank(hp) < 2; }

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

        RE::NiColor NiColorFromRgb(std::uint32_t rgb) {
            return RE::NiColor{ static_cast<float>((rgb >> 16) & 0xFF) / 255.0f,
                static_cast<float>((rgb >> 8) & 0xFF) / 255.0f, static_cast<float>(rgb & 0xFF) / 255.0f };
        }

        void WriteMaterialEyeGlow(RE::Actor* actor, const EyeGlow* glow) {
            auto* root = actor ? actor->Get3D(false) : nullptr;
            if (!root) {
                return;
            }
            RE::BSVisit::TraverseScenegraphGeometries(root, [&](RE::BSGeometry* geom) {
                if (!IsEyeGeometry(geom)) {
                    return RE::BSVisit::BSVisitControl::kContinue;
                }
                auto* shaderProp = geom->GetGeometryRuntimeData().shaderProperty.get();
                auto* lighting = shaderProp ? netimmerse_cast<RE::BSLightingShaderProperty*>(shaderProp) : nullptr;
                if (!lighting) {
                    return RE::BSVisit::BSVisitControl::kContinue;
                }
                if (glow) {
                    if (lighting->emissiveColor) {
                        *lighting->emissiveColor = NiColorFromRgb(glow->rgb);
                    }
                    lighting->emissiveMult = glow->multiple;
                    lighting->SetFlags(RE::BSShaderProperty::EShaderPropertyFlag8::kOwnEmit, true);
                    lighting->SetFlags(RE::BSShaderProperty::EShaderPropertyFlag8::kGlowMap, true);
                } else {
                    if (lighting->emissiveColor) {
                        *lighting->emissiveColor = RE::NiColor{ 0.0f, 0.0f, 0.0f };
                    }
                    lighting->emissiveMult = 1.0f;
                    lighting->SetFlags(RE::BSShaderProperty::EShaderPropertyFlag8::kOwnEmit, false);
                    lighting->SetFlags(RE::BSShaderProperty::EShaderPropertyFlag8::kGlowMap, false);
                }
                return RE::BSVisit::BSVisitControl::kContinue;
            });
        }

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
            const bool haveGlowMap = TextureLooseExists(kEyeGlowMap);
            const bool haveDiffuse = glow.diffuseRel && TextureLooseExists(glow.diffuseRel);
            skee::IntVariant color(static_cast<skee::skee_i32>(glow.rgb & 0x00FFFFFFu));
            skee::FloatVariant multiple(glow.multiple);
            skee::StringVariant glowMap(kEyeGlowMap);
            skee::StringVariant diffuse(haveDiffuse ? glow.diffuseRel : "");
            for (const auto& node : nodes) {
                ov->AddNodeOverride(actor, female, node.c_str(), skee::OverrideParam::kParam_ShaderEmissiveColor,
                    kNoIndex, color);
                ov->AddNodeOverride(actor, female, node.c_str(), skee::OverrideParam::kParam_ShaderEmissiveMultiple,
                    kNoIndex, multiple);
                if (haveDiffuse) {
                    ov->AddNodeOverride(actor, female, node.c_str(), skee::OverrideParam::kParam_ShaderTexture,
                        kDiffuseIndex, diffuse);
                }
                if (haveGlowMap) {
                    ov->AddNodeOverride(actor, female, node.c_str(), skee::OverrideParam::kParam_ShaderTexture,
                        kGlowMapIndex, glowMap);
                }
            }
            if (auto* root = actor->Get3D(false)) {
                ov->ApplyNodeOverrides(actor, reinterpret_cast<skee::NiAVObject*>(root), true);
            }
            WriteMaterialEyeGlow(actor, &glow);
            logger::info("Eyes: glow {:08X} rgb={:06X} mult={:.1f} nodes={} diffuse={} glowMap={}",
                actor->GetFormID(), glow.rgb, glow.multiple, nodes.size(), haveDiffuse, haveGlowMap);
            return true;
        }

        void ClearOverrideEyeGlow(RE::Actor* actor) {
            auto* ov = GetOverrideApi();
            if (!ov || !actor) {
                WriteMaterialEyeGlow(actor, nullptr);
                return;
            }
            const bool female = IsFemaleActor(actor);
            const auto nodes = CollectEyeNodeNames(actor);
            for (const auto& node : nodes) {
                ov->RemoveNodeOverride(actor, female, node.c_str(),
                    skee::OverrideParam::kParam_ShaderEmissiveColor, kNoIndex);
                ov->RemoveNodeOverride(actor, female, node.c_str(),
                    skee::OverrideParam::kParam_ShaderEmissiveMultiple, kNoIndex);
                ov->RemoveNodeOverride(actor, female, node.c_str(), skee::OverrideParam::kParam_ShaderTintColor,
                    kNoIndex);
                ov->RemoveNodeOverride(actor, female, node.c_str(), skee::OverrideParam::kParam_ShaderTexture,
                    kDiffuseIndex);
                ov->RemoveNodeOverride(actor, female, node.c_str(), skee::OverrideParam::kParam_ShaderTexture,
                    kGlowMapIndex);
            }
            if (auto* root = actor->Get3D(false)) {
                ov->ApplyNodeOverrides(actor, reinterpret_cast<skee::NiAVObject*>(root), true);
            }
            WriteMaterialEyeGlow(actor, nullptr);
        }

        void SyncEyeGlow(RE::Actor* actor, std::string_view keyword, bool bypassGrace) {
            if (!actor) {
                return;
            }
            if (!bypassGrace && !AppearanceWritesAllowed()) {
                return;
            }
            InitOverrideApi();
            if (const auto glow = GlowForKeyword(keyword)) {
                if (!ApplyOverrideEyeGlow(actor, *glow)) {
                    WriteMaterialEyeGlow(actor, &*glow);
                    logger::info("Eyes: glow material-only {:08X} rgb={:06X} (no Override nodes)",
                        actor->GetFormID(), glow->rgb);
                }
            } else {
                ClearOverrideEyeGlow(actor);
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
            std::vector<std::pair<int, std::uint32_t>> ranked;
            for (auto* hp : data->GetFormArray<RE::BGSHeadPart>()) {
                if (!IsEyeCandidate(hp, female, race, keyword)) {
                    continue;
                }
                const int rank = keyword == "yellow" ? YellowPickRank(hp) : 1;
                ranked.emplace_back(rank, hp->GetFormID());
            }
            if (ranked.empty()) {
                return out;
            }
            // Yellow: keep only the best rank tier (gold/yellow over amber).
            if (keyword == "yellow") {
                const int best = std::max_element(ranked.begin(), ranked.end(),
                    [](const auto& a, const auto& b) { return a.first < b.first; })->first;
                ranked.erase(std::remove_if(ranked.begin(), ranked.end(),
                                 [best](const auto& p) { return p.first < best; }),
                    ranked.end());
            }
            for (const auto& [_, id] : ranked) {
                out.push_back(id);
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
                // Upgrade stuck amber picks when a real gold/yellow HeadPart exists.
                if (keyword == "yellow" && IsWeakYellowPick(chosen)) {
                    state.eyesChosen = {};
                } else {
                    if (state.eyesOriginal.empty()) {
                        if (auto* cur = CurrentEyes(actor)) {
                            state.eyesOriginal = model::RefOf(cur);
                        }
                    }
                    return true;
                }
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
        auto* chosen = ResolveEyes(state.eyesChosen);
        if (!chosen) {
            return;
        }
        // Never remesh the booth clone for eyes — preserves FaceGen custom hair.
        ApplyEyeHeadPart(clone, chosen, /*remeshFallback=*/false, /*bypassGrace=*/true);
        SyncEyeGlow(clone, ActiveEyesKeyword(state), /*bypassGrace=*/true);
    }
}
