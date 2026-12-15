#include "portrait/BodySync.h"

#include "Debug.h"
#include "mission/Engine.h"
#include "mutation/EyesApply.h"
#include "mutation/OverlayApply.h"
#include "portrait/SKEEBodyMorph.h"

// OBody's API uses bare Actor / TESForm; alias before including.
using Actor = RE::Actor;
using TESForm = RE::TESForm;
#include "portrait/OBodyAPI.h"

namespace nffa::portrait {
    namespace {
        skee::IBodyMorphInterface* g_bodyMorph = nullptr;

        OBody::API::IPluginInterface* g_obody = nullptr;
        bool g_obodyReady = false;

        class OBodyReadiness final : public OBody::API::IOBodyReadinessEventListener {
        public:
            void OBodyIsReady() override {
                g_obodyReady = true;
                logger::info("BodySync: OBody API ready");
            }

            void OBodyIsNoLongerReady() override { g_obodyReady = false; }
        };

        OBodyReadiness g_obodyReadiness;

        struct MorphValue {
            std::string name;
            std::string key;
            float value = 0.0F;
        };

        bool IsOBodyKey(const char* key) {
            return key && (_stricmp(key, "OBody") == 0 || _stricmp(key, "OClothe") == 0);
        }

        std::vector<MorphValue> CollectMorphs(RE::Actor* source) {
            if (!g_bodyMorph || !source) {
                return {};
            }

            struct NameCollector final : skee::IBodyMorphInterface::MorphVisitor {
                void Visit(RE::TESObjectREFR*, const char* name) override {
                    if (name) {
                        names.emplace_back(name);
                    }
                }
                std::vector<std::string> names;
            } names;

            g_bodyMorph->VisitMorphs(source, names);

            struct KeyCollector final : skee::IBodyMorphInterface::MorphKeyVisitor {
                void Visit(const char* key, float value) override {
                    // OBody owns these; copying them races AssignPreset (same as OBody's own preview).
                    if (!key || IsOBodyKey(key)) {
                        return;
                    }
                    morphs.push_back({*name, key, value});
                }
                std::vector<MorphValue> morphs;
                const std::string* name = nullptr;
            } keys;

            for (const auto& name : names.names) {
                keys.name = &name;
                g_bodyMorph->VisitKeys(source, name.c_str(), keys);
            }
            return keys.morphs;
        }

        void ApplyCollectedMorphs(RE::Actor* dest, const std::vector<MorphValue>& morphs) {
            if (!g_bodyMorph || !dest) {
                return;
            }
            for (const auto& morph : morphs) {
                g_bodyMorph->SetMorph(dest, morph.name.c_str(), morph.key.c_str(), morph.value);
            }
        }

        void MirrorOBodyPreset(RE::Actor* target, RE::Actor* clone) {
            if (!g_obody || !g_obodyReady || !target || !clone) {
                return;
            }

            OBody::API::PresetAssignmentInformation info{};
            info.flags = OBody::API::PresetAssignmentInformation::Flags::None;
            g_obody->GetPresetAssignedToActor(target, info);
            if (info.presetName.empty()) {
                logger::info("BodySync: target {:08X} has no OBody preset yet", target->GetFormID());
                return;
            }

            // Keep the string alive for the call (AssignPresetPayload holds a string_view).
            const std::string preset{info.presetName};
            OBody::API::AssignPresetPayload payload{};
            // No ForceImmediate — OBody's own preview sets morphs before 3D and lets attach apply them.
            payload.flags = OBody::API::AssignPresetPayload::Flags::None;
            payload.presetName = preset;
            if (g_obody->AssignPresetToActor(clone, payload)) {
                logger::info("BodySync: assigned OBody preset '{}' to clone {:08X}", preset, clone->GetFormID());
            } else {
                logger::warn("BodySync: OBody preset '{}' not found for clone {:08X}", preset, clone->GetFormID());
            }
        }
    }  // namespace

    void InitBodySync() {
        if (g_bodyMorph) {
            return;
        }

        auto* messaging = SKSE::GetMessagingInterface();
        if (!messaging) {
            logger::warn("BodySync: no SKSE messaging interface");
            return;
        }

        skee::InterfaceExchangeMessage msg{};
        const bool dispatched =
            messaging->Dispatch(skee::InterfaceExchangeMessage::kMessage_ExchangeInterface, &msg, sizeof(msg), "skee");
        if (!dispatched || !msg.interfaceMap) {
            logger::info("BodySync: SKEE not present (morph copy disabled)");
            return;
        }

        auto* iface = msg.interfaceMap->QueryInterface("BodyMorph");
        if (!iface) {
            logger::warn("BodySync: SKEE BodyMorph interface missing");
            return;
        }

        g_bodyMorph = static_cast<skee::IBodyMorphInterface*>(iface);
        logger::info("BodySync: SKEE BodyMorph v{}", g_bodyMorph->GetVersion());
    }

    void InitBodySyncPostPostLoad() {
        if (g_obody) {
            return;
        }

        auto* messaging = SKSE::GetMessagingInterface();
        if (!messaging) {
            return;
        }

        // Installed OBody NG may only speak API v1 (v2 was rejected as unsupported in-game).
        OBody::API::SKSEMessages::RequestPluginInterface req{};
        req.version = OBody::API::PluginAPIVersion::v1;
        req.pluginInterface = &g_obody;
        req.readinessEventListener = &g_obodyReadiness;

        messaging->Dispatch(decltype(req)::type, &req, sizeof(req), "OBody");
        if (!g_obody) {
            logger::info("BodySync: OBody not present (preset mirror disabled)");
            return;
        }

        logger::info("BodySync: OBody plugin API v{}", static_cast<int>(g_obody->PluginAPIVersion()));
        g_obody->SetOwner("NFFAdventures");
    }

    void SyncCloneBody(RE::Actor* target, RE::Actor* clone, bool mirrorOBody, bool allowRebuild) {
        if (!target || !clone || target == clone) {
            return;
        }

        logger::info("BodySync: sync {:08X} -> clone {:08X} (3D={} obody={})", target->GetFormID(), clone->GetFormID(),
                     clone->Is3DLoaded(), mirrorOBody && g_obody && g_obodyReady);

        // Prefer OBody's own preset assignment first so its bookkeeping matches the real NPC.
        if (mirrorOBody) {
            MirrorOBodyPreset(target, clone);
        }

        // Copy non-OBody SKEE keys (RaceMenu etc.). Set before/while 3D attaches — do not ApplyBodyMorphs
        // on a mesh-less clone (that path CTD'd with BodyMorph v5; OBody's preview only SetMorphs here).
        if (g_bodyMorph) {
            const auto morphs = CollectMorphs(target);
            if (morphs.empty()) {
                NFFA_DEBUG("BodySync: target {:08X} has no non-OBody SKEE morphs", target->GetFormID());
            } else {
                ApplyCollectedMorphs(clone, morphs);
                if (clone->Is3DLoaded()) {
                    g_bodyMorph->UpdateModelWeight(clone, false);
                }
                logger::info("BodySync: copied {} morphs {:08X} -> clone {:08X}", morphs.size(), target->GetFormID(),
                    clone->GetFormID());
            }
        }

        // Adventure overlay scars/paints — same soft-map assignments as the subject.
        mission::Engine::Get().SyncCloneOverlays(target, clone, allowRebuild);
        // MTF tattoos (+ any other RaceMenu overlay textures on the subject) — PlaceAtMe
        // clones start with an empty NiOverride store, so scars alone aren't enough.
        mutation::CopySubjectOverlaysToClone(target, clone);
        // MTF tattoo eye glow lives on Eye nodes (not Face ovl slots).
        mutation::CopySubjectEyeGlowToClone(target, clone);

        // Haunted / other alpha — PlaceAtMe clones start fully opaque.
        if (const float alpha = target->GetAlpha(); alpha < 0.999f) {
            clone->SetAlpha(alpha);
            logger::info("BodySync: mirrored alpha {:.2f} {:08X} -> {:08X}", alpha, target->GetFormID(),
                clone->GetFormID());
        }
    }
}
