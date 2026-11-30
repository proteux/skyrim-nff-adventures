#include "game/ActivateSink.h"

#include "Debug.h"
#include "game/Task.h"
#include "mission/Engine.h"

namespace nffa::game {
    namespace {
        class ActivateSink final : public RE::BSTEventSink<RE::TESActivateEvent> {
        public:
            static ActivateSink& Get() {
                static ActivateSink s;
                return s;
            }

            RE::BSEventNotifyControl ProcessEvent(const RE::TESActivateEvent* ev, RE::BSTEventSource<RE::TESActivateEvent>*) override {
                if (!ev || !ev->actionRef || !ev->objectActivated) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                auto* player = RE::PlayerCharacter::GetSingleton();
                if (!player || ev->actionRef.get() != player) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                auto* actor = ev->objectActivated.get() ? ev->objectActivated.get()->As<RE::Actor>() : nullptr;
                if (!actor) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                auto& eng = mission::Engine::Get();
                const auto id = actor->GetFormID();
                const bool isGm = id == eng.GuildMasterId();
                bool anyHaul = false;
                for (const auto& m : eng.Active()) {
                    if (m.completed && m.success && !m.claimed) {
                        anyHaul = true;
                        break;
                    }
                }
                const bool memberHaul = eng.HasUnclaimedLoot(id);
                RunOnGame([id, isGm, anyHaul, memberHaul] {
                    mission::Engine::Get().OnFollowerActivated(id);
                    if (isGm && anyHaul) {
                        mission::Engine::Get().OpenHaulForSpeaker(id);
                    } else if (memberHaul && !isGm) {
                        Notify("See the guild master for the haul.");
                    }
                });
                return RE::BSEventNotifyControl::kContinue;
            }
        };
    }

    void RegisterActivateSink() {
        if (auto* src = RE::ScriptEventSourceHolder::GetSingleton()) {
            src->AddEventSink<RE::TESActivateEvent>(&ActivateSink::Get());
            logger::info("Activate haul sink registered");
        }
    }
}
