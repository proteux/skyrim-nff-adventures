#include "mutation/HairTintApply.h"

#include "Debug.h"
#include "model/FormRef.h"
#include "mutation/CatalogData.h"
#include "mutation/OverlayApply.h"
#include "mutation/SKEEOverlay.h"

#include <RE/B/BSLightingShaderMaterialHairTint.h>
#include <RE/B/BSLightingShaderProperty.h>
#include <RE/B/BSShaderMaterial.h>
#include <RE/B/BSShaderProperty.h>
#include <RE/B/BSVisit.h>

#include <cstdint>
#include <string>
#include <unordered_map>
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
            return false;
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

        std::vector<std::string> CollectHairNodeNames(RE::Actor* actor) {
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
            for (const char* name : kFallbackHairNodes) {
                add(name);
            }
            return out;
        }

        void WriteMaterialHairTint(RE::Actor* actor, const RE::NiColor& tint) {
            auto* root = actor ? actor->Get3D(false) : nullptr;
            if (!root) {
                return;
            }
            RE::BSVisit::TraverseScenegraphGeometries(root, [&](RE::BSGeometry* geom) {
                if (!IsHairGeometry(geom)) {
                    return RE::BSVisit::BSVisitControl::kContinue;
                }
                auto* shaderProp = geom->GetGeometryRuntimeData().shaderProperty.get();
                auto* lighting = shaderProp ? netimmerse_cast<RE::BSLightingShaderProperty*>(shaderProp) : nullptr;
                auto* mat = lighting ? lighting->material : nullptr;
                if (mat && mat->GetFeature() == RE::BSShaderMaterial::Feature::kHairTint) {
                    static_cast<RE::BSLightingShaderMaterialHairTint*>(mat)->tintColor = tint;
                }
                return RE::BSVisit::BSVisitControl::kContinue;
            });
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

        bool ApplyOverrideHairTint(RE::Actor* actor, std::int32_t rgb) {
            auto* ov = GetOverrideApi();
            if (!ov || !actor || rgb < 0) {
                return false;
            }
            const bool female = IsFemaleActor(actor);
            const auto nodes = CollectHairNodeNames(actor);
            if (nodes.empty()) {
                return false;
            }
            skee::IntVariant tint(static_cast<skee::skee_i32>(rgb & 0x00FFFFFFu));
            for (const auto& node : nodes) {
                ov->AddNodeOverride(actor, female, node.c_str(), skee::OverrideParam::kParam_ShaderTintColor, kNoIndex,
                    tint);
            }
            if (auto* root = actor->Get3D(false)) {
                ov->ApplyNodeOverrides(actor, reinterpret_cast<skee::NiAVObject*>(root), true);
            }
            WriteMaterialHairTint(actor, NiColorFromRgb(static_cast<std::uint32_t>(rgb)));
            return true;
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
                return false;
            }
            if (!bypassGrace && !AppearanceWritesAllowed()) {
                return false;
            }
            if (!actor->Get3D(false)) {
                return false;
            }
            InitOverrideApi();
            if (ApplyOverrideHairTint(actor, rgb)) {
                return true;
            }
            // No Override ABI — still tint live HairTint materials without remeshing.
            WriteMaterialHairTint(actor, NiColorFromRgb(static_cast<std::uint32_t>(rgb)));
            return true;
        }

        // Copy whatever tintColor the subject is actually showing onto matching clone hair nodes.
        // Booth clones often load FaceGen a beat late; RGB override alone can miss if geoms aren't ready.
        std::uint32_t MirrorHairMaterials(RE::Actor* subject, RE::Actor* clone) {
            auto* sRoot = subject ? subject->Get3D(false) : nullptr;
            auto* cRoot = clone ? clone->Get3D(false) : nullptr;
            if (!sRoot || !cRoot) {
                return 0;
            }
            std::unordered_map<std::string, RE::NiColor> byName;
            RE::BSVisit::TraverseScenegraphGeometries(sRoot, [&](RE::BSGeometry* geom) {
                if (!IsHairGeometry(geom)) {
                    return RE::BSVisit::BSVisitControl::kContinue;
                }
                auto* shaderProp = geom->GetGeometryRuntimeData().shaderProperty.get();
                auto* lighting = shaderProp ? netimmerse_cast<RE::BSLightingShaderProperty*>(shaderProp) : nullptr;
                auto* mat = lighting ? lighting->material : nullptr;
                if (mat && mat->GetFeature() == RE::BSShaderMaterial::Feature::kHairTint) {
                    const char* name = geom->name.c_str();
                    if (name && *name) {
                        byName[name] = static_cast<RE::BSLightingShaderMaterialHairTint*>(mat)->tintColor;
                    }
                }
                return RE::BSVisit::BSVisitControl::kContinue;
            });
            if (byName.empty()) {
                return 0;
            }
            std::uint32_t hit = 0;
            RE::BSVisit::TraverseScenegraphGeometries(cRoot, [&](RE::BSGeometry* geom) {
                if (!IsHairGeometry(geom)) {
                    return RE::BSVisit::BSVisitControl::kContinue;
                }
                const char* name = geom->name.c_str();
                if (!name || !*name) {
                    return RE::BSVisit::BSVisitControl::kContinue;
                }
                auto it = byName.find(name);
                if (it == byName.end()) {
                    return RE::BSVisit::BSVisitControl::kContinue;
                }
                auto* shaderProp = geom->GetGeometryRuntimeData().shaderProperty.get();
                auto* lighting = shaderProp ? netimmerse_cast<RE::BSLightingShaderProperty*>(shaderProp) : nullptr;
                auto* mat = lighting ? lighting->material : nullptr;
                if (mat && mat->GetFeature() == RE::BSShaderMaterial::Feature::kHairTint) {
                    static_cast<RE::BSLightingShaderMaterialHairTint*>(mat)->tintColor = it->second;
                    ++hit;
                }
                return RE::BSVisit::BSVisitControl::kContinue;
            });
            return hit;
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
    }

    void RefreshFaceGenAppearance(RE::Actor* actor) {
        if (!actor) {
            return;
        }
        if (!CallHairUtilRefresh(actor)) {
            actor->DoReset3D(false);
            actor->Update3DModel();
        }
    }

    void ApplyHairTint(RE::Actor* actor, FollowerState& state) {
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
        const bool soft = WriteHairTintSoft(actor, static_cast<std::int32_t>(rgb));
        if (!soft) {
            // Defer remesh: prefer waiting for 3D + Override. Only remesh when writes are allowed
            // and soft path cannot run (keeps FaceGen hair for RaceMenu users).
            if (AppearanceWritesAllowed() && !GetOverrideApi() && actor->Get3D(false) == nullptr) {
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

    void ApplyHairTintToClone(RE::Actor* subject, RE::Actor* clone, const FollowerState& state) {
        if (!clone || state.hairTintRgb < 0) {
            return;
        }
        // Booth bypasses post-load grace; never FaceGen-remesh (that replaces custom hair).
        WriteHairTintSoft(clone, state.hairTintRgb, /*bypassGrace=*/true);
        WriteMaterialHairTint(clone, NiColorFromRgb(static_cast<std::uint32_t>(state.hairTintRgb)));
        const auto mirrored = MirrorHairMaterials(subject, clone);
        if (mirrored > 0) {
            NFFA_DEBUG("HairTint: mirrored {} hair materials {:08X} -> clone {:08X}", mirrored,
                subject ? subject->GetFormID() : 0u, clone->GetFormID());
        }
    }
}
