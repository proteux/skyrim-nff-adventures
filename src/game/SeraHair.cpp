#include "game/SeraHair.h"

#include "game/Task.h"

namespace nffa::game {
    namespace {
        constexpr std::string_view kEsp = "NFFAdventures.esp";
        constexpr RE::FormID kSeraRef = 0x821;  // her persistent ACHR in the Bannered Mare

        // PluginGen's seraHeadParts: the hair her FaceGen is exported with.
        constexpr RE::FormID kVanillaHair = 0xEAA74;  // HairFemaleNord17, Skyrim.esm
        // Not KSHairdosSMP.esp: SMP hair on her crashed Faster HDT-SMP.
        constexpr std::string_view kKsEsp = "KS Hairdo's.esp";
        constexpr RE::FormID kKsHair = 0x5FCCC;  // 0FontanaDiTrevi (its hairline comes as an extra part)

        RE::Actor* Sera() {
            auto* data = RE::TESDataHandler::GetSingleton();
            return data ? data->LookupForm<RE::Actor>(kSeraRef, kEsp) : nullptr;
        }

        void Apply(RE::Actor* actor) {
            auto* data = RE::TESDataHandler::GetSingleton();
            auto* base = actor ? actor->GetActorBase() : nullptr;
            if (!data || !base || !actor->Is3DLoaded() || !data->LookupModByName(kKsEsp)) {
                return;
            }
            auto* ks = data->LookupForm<RE::BGSHeadPart>(kKsHair, kKsEsp);
            auto* vanilla = data->LookupForm<RE::BGSHeadPart>(kVanillaHair, "Skyrim.esm");
            auto* current = base->GetCurrentHeadPartByType(RE::BGSHeadPart::HeadPartType::kHair);
            // Only over the hair she ships with: a HairShift mutation or any other change wins.
            if (!ks || !vanilla || current != vanilla) {
                return;
            }
            actor->ChangeHeadPart(current, ks);
            actor->DoReset3D(false);
            actor->Update3DModel();
            logger::info("Sera: hair {} -> {} ({})", vanilla->GetFormEditorID(), ks->GetFormEditorID(), kKsEsp);
        }

        class LoadedSink final : public RE::BSTEventSink<RE::TESObjectLoadedEvent> {
        public:
            static LoadedSink& Get() {
                static LoadedSink s;
                return s;
            }

            RE::BSEventNotifyControl ProcessEvent(const RE::TESObjectLoadedEvent* ev,
                RE::BSTEventSource<RE::TESObjectLoadedEvent>*) override {
                if (!ev || !ev->loaded) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                auto* sera = Sera();
                if (sera && ev->formID == sera->GetFormID()) {
                    // Her 3D is still being set up inside this event: swap on the next game task.
                    RunOnGame([] { Apply(Sera()); });
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };
    }

    void RegisterSeraHairSink() {
        auto* data = RE::TESDataHandler::GetSingleton();
        const bool ks = data && data->LookupModByName(kKsEsp);
        logger::info("Sera hair: {}", ks ? "KS Fontana Di Trevi (KS Hairdo's.esp loaded)" : "vanilla");
        if (!ks) {
            return;
        }
        if (auto* src = RE::ScriptEventSourceHolder::GetSingleton()) {
            src->AddEventSink<RE::TESObjectLoadedEvent>(&LoadedSink::Get());
        }
    }

    void ApplySeraHairNow() {
        RunOnGame([] { Apply(Sera()); });
    }
}
