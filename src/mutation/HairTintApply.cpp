#include "mutation/HairTintApply.h"

#include "Debug.h"
#include "model/FormRef.h"
#include "mutation/CatalogData.h"

#include <cstdint>

namespace nffa::mutation {
    namespace {
        constexpr const char* kEsp = "NFFAdventures.esp";

        // PluginGen local IDs — RGB must match mutations.json hairTint values.
        struct TintForm {
            std::uint32_t rgb;
            RE::FormID localId;
        };
        constexpr TintForm kTintForms[] = {
            { 0x5A0C14, 0x870 },  // BloodThirst
            { 0x7A7A5A, 0x871 },  // HagravenBargain
            { 0xB8B8C0, 0x872 },  // Insomnia
            { 0x3A1458, 0x873 },  // ZealDaedra
        };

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

        void WriteHairColor(RE::Actor* actor, RE::BGSColorForm* color) {
            if (!actor) {
                return;
            }
            auto* base = actor->GetActorBase();
            if (!base) {
                return;
            }
            base->SetHairColor(color);
            // FaceGen NPCs need QueueNiNodeUpdate with preprocessed heads off; Papyrus handles that.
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
            // Restore even when original was null (race default / unset).
            if (CurrentHairColor(actor) != orig || state.hairTintRgb >= 0) {
                WriteHairColor(actor, orig);
                logger::info("HairTint: {} restored", state.key);
            }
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

        if (CurrentHairColor(actor) != tintForm || state.hairTintRgb != static_cast<std::int32_t>(rgb)) {
            WriteHairColor(actor, tintForm);
            logger::info("HairTint: {} -> {:06X}", state.key, rgb);
        }
        state.hairTintRgb = static_cast<std::int32_t>(rgb);
    }

    void ApplyHairTintToClone(RE::Actor* clone, const FollowerState& state) {
        if (!clone || state.hairTintRgb < 0) {
            return;
        }
        auto* tintForm = ColorFormForRgb(static_cast<std::uint32_t>(state.hairTintRgb));
        if (!tintForm) {
            return;
        }
        // Always write+refresh. Shared ActorBase may already hold the tint from the live
        // follower while the clone's FaceGen mesh still shows the preprocessed bake.
        WriteHairColor(clone, tintForm);
    }
}
