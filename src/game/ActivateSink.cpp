#include "game/ActivateSink.h"

#include "Debug.h"
#include "game/Task.h"
#include "game/TutorialNotify.h"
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
                bool can = eng.HasUnclaimedLoot(id);
                if (!can && id == eng.GuildMasterId()) {
                    const auto active = eng.Active();
                    for (const auto& m : active) {
                        if (m.completed && m.success && !m.claimed) {
                            can = true;
                            break;
                        }
                    }
                }
                RunOnGame([id, can] {
                    mission::Engine::Get().OnFollowerActivated(id);
                    if (can && mission::Engine::Get().ClaimForSpeaker(id) == "ok") {
                        NotifyMainQuest("OnFirstClaim");
                    }
                });
                return RE::BSEventNotifyControl::kContinue;
            }
        };
    }

    void RegisterActivateSink() {
        if (auto* src = RE::ScriptEventSourceHolder::GetSingleton()) {
            src->AddEventSink<RE::TESActivateEvent>(&ActivateSink::Get());
            logger::info("Activate claim sink registered");
        }
    }
}
