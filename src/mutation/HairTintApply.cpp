#include "mutation/HairTintApply.h"

#include "Debug.h"
#include "model/FormRef.h"
#include "mutation/CatalogData.h"
#include "mutation/OverlayApply.h"
#include "mutation/SKEEOverlay.h"
#include "mutation/SoftDeps.h"

#include <RE/B/BSLightingShaderMaterialHairTint.h>
#include <RE/B/BSLightingShaderProperty.h>
#include <RE/B/BSShaderMaterial.h>
#include <RE/B/BSShaderProperty.h>
#include <RE/B/BSVisit.h>

#include <RE/M/Misc.h>
#include <RE/S/Setting.h>

#include <cctype>
#include <cstdint>
#include <format>
#include <string>
#include <unordered_set>
#include <vector>

namespace nffa::mutation {
    namespace {
        constexpr const char* kEsp = "NFFAdventures.esp";
        constexpr skee::skee_u8 kNoIndex = skee::OverrideParam::kIndexMax;

        // PluginGen local IDs — RGB must match mutations.json hairTint values.
        struct TintForm {
            std::uint32_t rgb;
            RE::FormID localId;
        };
        constexpr TintForm kTintForms[] = {
            { 0x5A0C14, 0x870 },  // BloodThirst
            { 0x7A7A5A, 0x871 },  // HagravenBargain
            { 0xB8B8C0, 0x872 },  // Insomnia / ZealDivine / VampireReal
            { 0x3A1458, 0x873 },  // ZealDaedra
            { 0x3C2414, 0x874 },  // WereReal dark brown
        };

        // Extra well-known names for HeadPart-built hair (non-FaceGen). FaceGen hair is
        // discovered via kHairTint materials (e.g. 0_hairPaola).
        constexpr const char* kFallbackHairNodes[] = { "Hair", "Hairline", "FacialHair" };

        RE::BGSColorForm* CurrentHairColor(RE::Actor* actor) {
            auto* base = actor ? actor->GetActorBase() : nullptr;
            if (!base || !base->headRelatedData) {
                return nullptr;
            }
            return base->headRelatedData->hairColor;
        }

        RE::BGSColorForm* ResolveColor(const model::FormRef& ref) {
            auto* form = model::Resolve(ref);
            return form ? form->As<RE::BGSColorForm>() : nullptr;
        }

        RE::BGSColorForm* ColorFormForRgb(std::uint32_t rgb) {
            auto* data = RE::TESDataHandler::GetSingleton();
            if (!data) {
                return nullptr;
            }
            const auto want = rgb & 0x00FFFFFFu;
            for (const auto& t : kTintForms) {
                if ((t.rgb & 0x00FFFFFFu) != want) {
                    continue;
                }
                auto* form = data->LookupForm(t.localId, kEsp);
                return form ? form->As<RE::BGSColorForm>() : nullptr;
            }
            for (const auto& def : MutationCatalog()) {
                if (def.hairTint == static_cast<std::int32_t>(want) && !def.hairColorForm.empty()) {
                    return ResolveColor(def.hairColorForm);
                }
            }
            return nullptr;
        }

        bool IsOurTintForm(RE::BGSColorForm* color) {
            auto* data = RE::TESDataHandler::GetSingleton();
            if (!data || !color) {
                return false;
            }
            for (const auto& t : kTintForms) {
                if (data->LookupForm(t.localId, kEsp) == color) {
                    return true;
                }
            }
            return std::ranges::any_of(MutationCatalog(), [&](const auto& def) {
                return !def.hairColorForm.empty() && ResolveColor(def.hairColorForm) == color;
            });
        }

        // Most recently acquired hair-tint mut wins when several are present.
        std::int32_t ActiveHairTintRgb(const FollowerState& state) {
            for (auto it = state.muts.rbegin(); it != state.muts.rend(); ++it) {
                const auto tint = HairTintFor(*it);
                if (tint >= 0) {
                    return tint;
                }
            }
            return -1;
        }

        bool IsFemaleActor(RE::Actor* actor) {
            auto* base = actor ? actor->GetActorBase() : nullptr;
            return base && base->GetSex() == RE::SEX::kFemale;
        }

        RE::NiColor NiColorFromRgb(std::uint32_t rgb) {
            return RE::NiColor{ static_cast<float>((rgb >> 16) & 0xFF) / 255.0f,
                static_cast<float>((rgb >> 8) & 0xFF) / 255.0f, static_cast<float>(rgb & 0xFF) / 255.0f };
        }

        std::int32_t RgbFromColorForm(RE::BGSColorForm* color) {
            if (!color) {
                return -1;
            }
            const auto c = color->color;
            return static_cast<std::int32_t>((c.red << 16) | (c.green << 8) | c.blue);
        }

        bool IsHairGeometry(RE::BSGeometry* geom) {
            if (!geom) {
                return false;
            }
            auto* shaderProp = geom->GetGeometryRuntimeData().shaderProperty.get();
            auto* lighting = shaderProp ? netimmerse_cast<RE::BSLightingShaderProperty*>(shaderProp) : nullptr;
            if (!lighting) {
                return false;
            }
            if (lighting->flags.any(RE::BSShaderProperty::EShaderPropertyFlag::kHairTint)) {
                return true;
            }
            auto* mat = lighting->material;
            return mat && mat->GetFeature() == RE::BSShaderMaterial::Feature::kHairTint;
        }

        std::string JoinNames(const std::vector<std::string>& names, std::size_t cap = 8) {
            std::string out;
            for (std::size_t i = 0; i < names.size() && i < cap; ++i) {
                if (i) {
                    out += ',';
                }
                out += names[i];
            }
            if (names.size() > cap) {
                out += ",…";
            }
            return out;
        }

        // Returns discovered HairTint geom names (before fallbacks). fallbacksAdded = extra generic names.
        std::vector<std::string> CollectHairNodeNames(RE::Actor* actor, std::uint32_t* discoveredOut = nullptr) {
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
                    if (IsHairGeometry(geom)) {
                        add(geom->name.c_str());
                    }
                    return RE::BSVisit::BSVisitControl::kContinue;
                });
            }
            const auto discovered = static_cast<std::uint32_t>(out.size());
            if (discoveredOut) {
                *discoveredOut = discovered;
            }
            for (const char* name : kFallbackHairNodes) {
                add(name);
            }
            return out;
        }

        std::uint32_t WriteMaterialHairTint(RE::Actor* actor, const RE::NiColor& tint) {
            auto* root = actor ? actor->Get3D(false) : nullptr;
            if (!root) {
                return 0;
            }
            std::uint32_t hit = 0;
            RE::BSVisit::TraverseScenegraphGeometries(root, [&](RE::BSGeometry* geom) {
                if (!IsHairGeometry(geom)) {
                    return RE::BSVisit::BSVisitControl::kContinue;
                }
                auto* shaderProp = geom->GetGeometryRuntimeData().shaderProperty.get();
                auto* lighting = shaderProp ? netimmerse_cast<RE::BSLightingShaderProperty*>(shaderProp) : nullptr;
                auto* mat = lighting ? lighting->material : nullptr;
                if (mat && mat->GetFeature() == RE::BSShaderMaterial::Feature::kHairTint) {
                    static_cast<RE::BSLightingShaderMaterialHairTint*>(mat)->tintColor = tint;
                    ++hit;
                }
                return RE::BSVisit::BSVisitControl::kContinue;
            });
            return hit;
        }

        bool CallHairUtilRefresh(RE::Actor* actor) {
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            if (!vm || !actor) {
                return false;
            }
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback;
            auto* args = RE::MakeFunctionArguments(static_cast<RE::TESObjectREFR*>(actor));
            const bool ok = vm->DispatchStaticCall("nffa_HairUtil", "RefreshAppearance", args, callback);
            if (!ok) {
                logger::warn("HairTint: DispatchStaticCall nffa_HairUtil.RefreshAppearance failed");
            }
            return ok;
        }

        // ColorForm only — never flips FaceGen preprocessed heads (that remeshes custom hair).
        void SetBaseHairColor(RE::Actor* actor, RE::BGSColorForm* color) {
            if (!actor) {
                return;
            }
            if (auto* base = actor->GetActorBase()) {
                base->SetHairColor(color);
            }
        }

        bool ApplyOverrideHairTintNodes(RE::Actor* actor, std::int32_t rgb, const std::vector<std::string>& nodes,
            std::uint32_t* matHitsOut = nullptr) {
            auto* ov = GetOverrideApi();
            if (!ov || !actor || rgb < 0 || nodes.empty()) {
                return false;
            }
            const bool female = IsFemaleActor(actor);
            skee::IntVariant tint(static_cast<skee::skee_i32>(rgb & 0x00FFFFFFu));
            for (const auto& node : nodes) {
                ov->AddNodeOverride(actor, female, node.c_str(), skee::OverrideParam::kParam_ShaderTintColor, kNoIndex,
                    tint);
            }
            if (auto* root = actor->Get3D(false)) {
                ov->ApplyNodeOverrides(actor, reinterpret_cast<skee::NiAVObject*>(root), true);
            }
            const auto matHits = WriteMaterialHairTint(actor, NiColorFromRgb(static_cast<std::uint32_t>(rgb)));
            if (matHitsOut) {
                *matHitsOut = matHits;
            }
            logger::info("HairTint: override {:08X} rgb={:06X} nodes={} [{}] matHits={}", actor->GetFormID(),
                rgb & 0x00FFFFFFu, nodes.size(), JoinNames(nodes), matHits);
            return true;
        }

        bool ApplyOverrideHairTint(RE::Actor* actor, std::int32_t rgb, std::uint32_t* matHitsOut = nullptr) {
            if (!actor || rgb < 0) {
                return false;
            }
            std::uint32_t discovered = 0;
            const auto nodes = CollectHairNodeNames(actor, &discovered);
            logger::info("HairTint: collect {:08X} discovered={} totalNodes={}", actor->GetFormID(), discovered,
                nodes.size());
            return ApplyOverrideHairTintNodes(actor, rgb, nodes, matHitsOut);
        }

        void ClearOverrideHairTint(RE::Actor* actor) {
            auto* ov = GetOverrideApi();
            if (!ov || !actor) {
                return;
            }
            const bool female = IsFemaleActor(actor);
            const auto nodes = CollectHairNodeNames(actor);
            for (const auto& node : nodes) {
                ov->RemoveNodeOverride(actor, female, node.c_str(), skee::OverrideParam::kParam_ShaderTintColor,
                    kNoIndex);
            }
            if (auto* root = actor->Get3D(false)) {
                ov->ApplyNodeOverrides(actor, reinterpret_cast<skee::NiAVObject*>(root), true);
            }
        }

        // Soft path: NiOverride + live HairTint material. Preserves FaceGen custom styles.
        bool WriteHairTintSoft(RE::Actor* actor, std::int32_t rgb, bool bypassGrace = false) {
            if (!actor || rgb < 0) {
                logger::info("HairTint: soft skip (null/rgb) actor={} rgb={}", static_cast<const void*>(actor), rgb);
                return false;
            }
            if (!bypassGrace && !AppearanceWritesAllowed()) {
                logger::info("HairTint: soft skip {:08X} (appearance grace)", actor->GetFormID());
                return false;
            }
            if (!actor->Get3D(false)) {
                logger::info("HairTint: soft skip {:08X} (no 3D)", actor->GetFormID());
                return false;
            }
            InitOverrideApi();
            std::uint32_t matHits = 0;
            if (ApplyOverrideHairTint(actor, rgb, &matHits)) {
                actor->UpdateHairColor();
                if (auto* face = actor->GetFaceNodeSkinned()) {
                    face->UpdateHairColor(NiColorFromRgb(static_cast<std::uint32_t>(rgb)));
                }
                return true;
            }
            // No Override ABI — still tint live HairTint materials without remeshing.
            matHits = WriteMaterialHairTint(actor, NiColorFromRgb(static_cast<std::uint32_t>(rgb)));
            actor->UpdateHairColor();
            if (auto* face = actor->GetFaceNodeSkinned()) {
                face->UpdateHairColor(NiColorFromRgb(static_cast<std::uint32_t>(rgb)));
            }
            logger::info("HairTint: soft material-only {:08X} rgb={:06X} overrideApi={} matHits={}",
                actor->GetFormID(), rgb & 0x00FFFFFFu, GetOverrideApi() != nullptr, matHits);
            return true;
        }

        void ClearHairTintSoft(RE::Actor* actor, RE::BGSColorForm* origColor) {
            if (!actor || !AppearanceWritesAllowed()) {
                return;
            }
            InitOverrideApi();
            ClearOverrideHairTint(actor);
            if (origColor) {
                WriteMaterialHairTint(actor, NiColorFromRgb(static_cast<std::uint32_t>(RgbFromColorForm(origColor))));
            }
        }

        // Last-resort remesh (no soft path / no 3D). Can replace FaceGen custom hair with HeadPart hair.
        void WriteHairColorRemesh(RE::Actor* actor, RE::BGSColorForm* color) {
            SetBaseHairColor(actor, color);
            if (!CallHairUtilRefresh(actor)) {
                actor->DoReset3D(false);
                actor->Update3DModel();
            }
        }

        std::uint32_t CountHairLikeGeoms(RE::Actor* actor) {
            auto* root = actor ? actor->Get3D(false) : nullptr;
            if (!root) {
                return 0;
            }
            std::uint32_t n = 0;
            RE::BSVisit::TraverseScenegraphGeometries(root, [&](RE::BSGeometry* geom) {
                const char* name = geom && geom->name.c_str() ? geom->name.c_str() : nullptr;
                if (!name || !*name) {
                    return RE::BSVisit::BSVisitControl::kContinue;
                }
                std::string lower(name);
                for (char& c : lower) {
                    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                }
                if (lower.find("hair") != std::string::npos || lower.find("brows") != std::string::npos) {
                    ++n;
                }
                return RE::BSVisit::BSVisitControl::kContinue;
            });
            return n;
        }

        // Synchronous FaceGen-off remesh. Papyrus QueueNiNodeUpdate is async and too late for booth tint.
        bool RemeshHeadSync(RE::Actor* actor) {
            if (!actor) {
                return false;
            }
            auto* setting = RE::GetINISetting("bUseFaceGenPreprocessedHeads:General");
            bool prev = true;
            bool flipped = false;
            if (setting && setting->GetType() == RE::Setting::Type::kBool) {
                prev = setting->GetBool();
                setting->data.b = false;
                flipped = true;
            } else {
                logger::warn("HairTint: bUseFaceGenPreprocessedHeads setting missing — sync remesh may no-op");
            }
            actor->DoReset3D(false);
            actor->Update3DModel();
            if (!actor->Is3DLoaded()) {
                actor->Load3D(false);
            }
            if (flipped) {
                setting->data.b = prev;
            }
            const auto hairLike = CountHairLikeGeoms(actor);
            logger::info("HairTint: sync remesh {:08X} flipped={} hairLikeGeoms={}", actor->GetFormID(), flipped,
                hairLike);
            return hairLike > 0;
        }
    }

    bool ActorHasFaceGraph(RE::Actor* actor) {
        if (!actor) {
            return false;
        }
        // Tint needs the actual face/hair NiNodes — FaceGenAnimationData alone is not enough.
        return actor->GetFaceNodeSkinned() != nullptr || actor->GetFaceNode() != nullptr ||
               actor->GetHeadPartObject(RE::BGSHeadPart::HeadPartType::kHair) != nullptr;
    }

    void RequestFaceGenRebuild(RE::Actor* actor) {
        if (!actor) {
            return;
        }
        // Async — head appears a beat later; booth polls ActorHasFaceGraph then tints.
        if (!CallHairUtilRefresh(actor)) {
            logger::warn("HairTint: RequestFaceGenRebuild Papyrus refresh failed on {:08X}", actor->GetFormID());
        } else {
            logger::info("HairTint: RequestFaceGenRebuild queued on {:08X}", actor->GetFormID());
        }
    }

    void RefreshFaceGenAppearance(RE::Actor* actor) {
        if (!actor) {
            return;
        }
        if (RemeshHeadSync(actor)) {
            return;
        }
        RequestFaceGenRebuild(actor);
    }

    void ApplyHairTint(RE::Actor* actor, FollowerState& state, bool bypassGrace) {
        if (!actor) {
            return;
        }

        const auto wantRgb = ActiveHairTintRgb(state);
        if (wantRgb < 0) {
            if (state.hairTintRgb < 0 && state.hairColorOriginal.empty()) {
                return;
            }
            auto* orig = ResolveColor(state.hairColorOriginal);
            ClearHairTintSoft(actor, orig);
            SetBaseHairColor(actor, orig);
            logger::info("HairTint: {} restored (soft)", state.key);
            state.hairColorOriginal = {};
            state.hairTintRgb = -1;
            return;
        }

        const auto rgb = static_cast<std::uint32_t>(wantRgb) & 0x00FFFFFFu;
        auto* tintForm = ColorFormForRgb(rgb);
        if (!tintForm) {
            NFFA_DEBUG("HairTint: no ColorForm for {:06X} on {}", rgb, state.key);
            return;
        }

        if (state.hairTintRgb < 0) {
            if (auto* cur = CurrentHairColor(actor); cur && !IsOurTintForm(cur)) {
                state.hairColorOriginal = model::RefOf(cur);
            } else {
                state.hairColorOriginal = {};
            }
        }

        SetBaseHairColor(actor, tintForm);
        const bool soft = WriteHairTintSoft(actor, static_cast<std::int32_t>(rgb), bypassGrace);
        if (!soft) {
            // Defer remesh: prefer waiting for 3D + Override. Only remesh when writes are allowed
            // and soft path cannot run (keeps FaceGen hair for RaceMenu users). Never remesh for
            // booth soft tint — FaceGen head may still be attaching.
            if (!bypassGrace && AppearanceWritesAllowed() && !GetOverrideApi() &&
                actor->Get3D(false) == nullptr && FaceRebuildSafe()) {
                WriteHairColorRemesh(actor, tintForm);
                logger::info("HairTint: {} -> {:06X} (remesh fallback)", state.key, rgb);
            } else {
                NFFA_DEBUG("HairTint: {} -> {:06X} deferred soft (3D/grace)", state.key, rgb);
            }
        } else if (state.hairTintRgb != static_cast<std::int32_t>(rgb)) {
            logger::info("HairTint: {} -> {:06X} (NiOverride/material)", state.key, rgb);
        }
        state.hairTintRgb = static_cast<std::int32_t>(rgb);
    }
}
