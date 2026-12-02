#include "mutation/OverlayApply.h"

#include "Debug.h"
#include "model/FormRef.h"
#include "mutation/OverlayCatalog.h"
#include "mutation/SKEEOverlay.h"
#include "portrait/Settings.h"

#include <Windows.h>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <unordered_set>

namespace nffa::mutation {
    namespace {
        skee::IOverrideInterface* g_override = nullptr;
        skee::IOverrideInterfaceV1* g_override_v1 = nullptr;

        std::mutex g_deferMx;
        std::unordered_set<std::uint32_t> g_deferred;

        bool TextureExists(std::string_view niPath) {
            if (niPath.empty()) {
                return false;
            }
            std::string norm(niPath);
            std::replace(norm.begin(), norm.end(), '\\', '/');
            const auto full = portrait::GameDir() / "Data" / "Textures" / norm;
            std::error_code ec;
            return std::filesystem::is_regular_file(full, ec);
        }

        bool ExistsForward(std::string_view forwardRel) {
            const auto full = portrait::GameDir() / "Data" / "Textures" / std::string(forwardRel);
            std::error_code ec;
            return std::filesystem::is_regular_file(full, ec);
        }

        bool IsFemaleActor(RE::Actor* actor) {
            if (!actor) {
                return true;
            }
            auto* base = actor->GetActorBase();
            return base && base->GetSex() == RE::SEX::kFemale;
        }

        bool CallNiOverride(const char* fn, RE::Actor* actor, bool female, const char* node, const char* path,
            std::int32_t tint) {
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            if (!vm || !actor) {
                return false;
            }
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback;
            if (std::strcmp(fn, "WriteOverlay") == 0) {
                auto* args = RE::MakeFunctionArguments(static_cast<RE::TESObjectREFR*>(actor), bool{ female },
                    RE::BSFixedString(node ? node : ""), RE::BSFixedString(path ? path : ""), std::int32_t{ tint });
                return vm->DispatchStaticCall("NFFAdventures", "WriteOverlay", args, callback);
            }
            if (std::strcmp(fn, "ClearOverlay") == 0) {
                auto* args = RE::MakeFunctionArguments(static_cast<RE::TESObjectREFR*>(actor), bool{ female },
                    RE::BSFixedString(node ? node : ""));
                return vm->DispatchStaticCall("NFFAdventures", "ClearOverlay", args, callback);
            }
            if (std::strcmp(fn, "EnsureOverlays") == 0) {
                auto* args = RE::MakeFunctionArguments(static_cast<RE::TESObjectREFR*>(actor));
                return vm->DispatchStaticCall("NFFAdventures", "EnsureOverlays", args, callback);
            }
            return false;
        }

        // SEH helpers must not contain C++ objects that require unwinding (MSVC C2712).
#if defined(_MSC_VER)
        bool AddNodeOverride_SEH(skee::IOverrideInterface* ov, RE::TESObjectREFR* refr, bool female, const char* node,
            skee::skee_u16 key, skee::skee_u8 index, skee::IOverrideInterface::SetVariant* value) {
            __try {
                ov->AddNodeOverride(refr, female, node, key, index, *value);
                return true;
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                return false;
            }
        }

        bool ApplyNodeOverrides_SEH(skee::IOverrideInterface* ov, RE::TESObjectREFR* refr) {
            __try {
                ov->ApplyNodeOverrides(refr, nullptr, true);
                return true;
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                return false;
            }
        }
#else
        bool AddNodeOverride_SEH(skee::IOverrideInterface*, RE::TESObjectREFR*, bool, const char*, skee::skee_u16,
            skee::skee_u8, skee::IOverrideInterface::SetVariant*) {
            return false;
        }
        bool ApplyNodeOverrides_SEH(skee::IOverrideInterface*, RE::TESObjectREFR*) { return false; }
#endif

        bool SlotTakenByUs(OverlayArea area, std::uint8_t slot, const FollowerState& state) {
            return std::any_of(state.overlays.begin(), state.overlays.end(),
                [&](const OverlayAssignment& a) { return a.area == area && a.slot == slot; });
        }

        std::int16_t FindFreeSlot(OverlayArea area, const FollowerState& state) {
            const std::uint8_t maxSlots = area == OverlayArea::Face ? kFaceOverlaySlots : kBodyOverlaySlots;
            for (std::int16_t s = static_cast<std::int16_t>(maxSlots) - 1; s >= 0; --s) {
                if (!SlotTakenByUs(area, static_cast<std::uint8_t>(s), state)) {
                    return s;
                }
            }
            return -1;
        }

        bool WriteViaOverrideV2(RE::Actor* actor, bool female, const OverlayAssignment& a) {
            if (!g_override || !actor || a.path.empty()) {
                return false;
            }
            const auto node = OverlayNodeName(a.area, a.slot);
            skee::StringVariant tex{ a.path.c_str() };
            if (!AddNodeOverride_SEH(g_override, actor, female, node.c_str(), skee::OverrideParam::kParam_ShaderTexture,
                    0, &tex)) {
                logger::warn("Overlay: v2 AddNodeOverride SEH on {} — disabling Override v2", node);
                g_override = nullptr;
                return false;
            }
            if (a.tint >= 0) {
                skee::IntVariant tint{ a.tint };
                AddNodeOverride_SEH(g_override, actor, female, node.c_str(), skee::OverrideParam::kParam_ShaderTintColor,
                    static_cast<skee::skee_u8>(-1), &tint);
            }
            ApplyNodeOverrides_SEH(g_override, actor);
            return true;
        }

        void WriteOne(RE::Actor* actor, bool female, const OverlayAssignment& a) {
            if (!actor || a.path.empty()) {
                return;
            }
            CallNiOverride("EnsureOverlays", actor, female, nullptr, nullptr, -1);
            if (WriteViaOverrideV2(actor, female, a)) {
                return;
            }
            const auto node = OverlayNodeName(a.area, a.slot);
            CallNiOverride("WriteOverlay", actor, female, node.c_str(), a.path.c_str(), a.tint);
        }

        void ClearOne(RE::Actor* actor, bool female, const OverlayAssignment& a) {
            if (!actor) {
                return;
            }
            const auto node = OverlayNodeName(a.area, a.slot);
            CallNiOverride("ClearOverlay", actor, female, node.c_str(), nullptr, -1);
        }

        void RebuildAssignments(RE::Actor* actor, FollowerState& state, bool female) {
            std::vector<MutId> wanted;
            for (auto m : state.muts) {
                if (OverlayPriority(m) < 99) {
                    wanted.push_back(m);
                }
            }
            std::stable_sort(wanted.begin(), wanted.end(),
                [](MutId a, MutId b) { return OverlayPriority(a) < OverlayPriority(b); });

            std::vector<OverlayAssignment> kept;
            for (const auto& old : state.overlays) {
                const bool stillHas = std::find(wanted.begin(), wanted.end(), old.mutId) != wanted.end();
                if (stillHas && !old.path.empty() && TextureExists(old.path)) {
                    kept.push_back(old);
                } else if (actor) {
                    ClearOne(actor, female, old);
                }
            }
            state.overlays = std::move(kept);

            auto alreadyCovered = [&](MutId id, OverlayArea area) {
                return std::any_of(state.overlays.begin(), state.overlays.end(),
                    [&](const OverlayAssignment& a) { return a.mutId == id && a.area == area; });
            };

            for (auto mut : wanted) {
                const auto areas = OverlayAreasFor(mut);
                bool placedAny = false;
                for (auto area : areas) {
                    if (alreadyCovered(mut, area)) {
                        placedAny = true;
                        continue;
                    }
                    if (placedAny) {
                        // Extra area only when a free slot remains.
                        if (FindFreeSlot(area, state) < 0) {
                            continue;
                        }
                    }
                    auto path = ResolveOverlayPath(mut, area, female, ExistsForward);
                    if (path.empty()) {
                        NFFA_DEBUG("Overlay: no texture for {} / {}", MutIdName(mut), OverlayAreaName(area));
                        continue;
                    }
                    const auto slot = FindFreeSlot(area, state);
                    if (slot < 0) {
                        if (!placedAny) {
                            logger::info("Overlay: no free {} slot for {}", OverlayAreaName(area), MutIdName(mut));
                        }
                        continue;
                    }
                    OverlayAssignment a;
                    a.mutId = mut;
                    a.area = area;
                    a.slot = static_cast<std::uint8_t>(slot);
                    a.path = std::move(path);
                    a.tint = OverlayTintFor(mut);
                    state.overlays.push_back(std::move(a));
                    placedAny = true;
                }
            }
        }

        void WriteAll(RE::Actor* actor, const FollowerState& state, bool female) {
            if (!actor) {
                return;
            }
            CallNiOverride("EnsureOverlays", actor, female, nullptr, nullptr, -1);
            for (const auto& a : state.overlays) {
                WriteOne(actor, female, a);
            }
        }
    }

    void InitOverrideApi() {
        if (g_override || g_override_v1) {
            return;
        }
        auto* messaging = SKSE::GetMessagingInterface();
        if (!messaging) {
            return;
        }
        skee::InterfaceExchangeMessage msg{};
        if (!messaging->Dispatch(skee::InterfaceExchangeMessage::kMessage_ExchangeInterface, &msg, sizeof(msg), "skee") ||
            !msg.interfaceMap) {
            // Retry on PostPostLoad — SKEE may not be ready yet.
            return;
        }
        auto* iface = msg.interfaceMap->QueryInterface("Override");
        if (!iface) {
            logger::info("Overlay: Override interface missing (overlays disabled)");
            return;
        }
        const auto version = iface->GetVersion();
        if (version >= skee::IOverrideInterface::kPluginVersion2) {
            g_override = static_cast<skee::IOverrideInterface*>(iface);
            logger::info("Overlay: SKEE Override ready (v{})", version);
            return;
        }
        if (version == skee::IOverrideInterface::kPluginVersion1) {
            g_override_v1 = reinterpret_cast<skee::IOverrideInterfaceV1*>(iface);
            logger::info("Overlay: SKEE Override v1 (legacy) — textures via Papyrus NiOverride");
            return;
        }
        logger::warn("Overlay: Override interface v{} unsupported", version);
    }

    bool OverrideReady() { return g_override != nullptr || g_override_v1 != nullptr; }

    void NoteOverlayDeferred(std::uint32_t formId) {
        if (!formId) {
            return;
        }
        std::lock_guard lock(g_deferMx);
        g_deferred.insert(formId);
    }

    void ApplyOverlays(RE::Actor* actor, FollowerState& state) {
        if (!actor) {
            return;
        }
        if (!OverrideReady()) {
            return;
        }
        if (!actor->Is3DLoaded()) {
            NoteOverlayDeferred(actor->GetFormID());
            NFFA_DEBUG("Overlay: defer {:08X} (no 3D)", actor->GetFormID());
            return;
        }
        const bool female = IsFemaleActor(actor);
        RebuildAssignments(actor, state, female);
        WriteAll(actor, state, female);
        {
            std::lock_guard lock(g_deferMx);
            g_deferred.erase(actor->GetFormID());
        }
    }

    void ApplyOverlaysToClone(RE::Actor* clone, const FollowerState& state) {
        if (!clone || !OverrideReady() || state.overlays.empty()) {
            return;
        }
        if (!clone->Is3DLoaded()) {
            return;
        }
        WriteAll(clone, state, IsFemaleActor(clone));
    }

    void FlushDeferredOverlays(Ledger& ledger) {
        if (!OverrideReady()) {
            return;
        }
        std::vector<std::uint32_t> ids;
        {
            std::lock_guard lock(g_deferMx);
            ids.assign(g_deferred.begin(), g_deferred.end());
        }
        for (auto id : ids) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(id);
            if (!actor || !actor->Is3DLoaded()) {
                continue;
            }
            auto ref = model::RefOfRuntimeId(id);
            if (ref.empty()) {
                continue;
            }
            auto it = ledger.followers.find(ref.key());
            if (it == ledger.followers.end()) {
                std::lock_guard lock(g_deferMx);
                g_deferred.erase(id);
                continue;
            }
            ApplyOverlays(actor, it->second);
        }
    }
}
