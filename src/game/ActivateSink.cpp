#include "game/ActivateSink.h"

#include "Debug.h"
#include "game/Nff.h"
#include "game/OutfitKit.h"
#include "game/Rewards.h"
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

            RE::BSEventNotifyControl ProcessEvent(const RE::TESActivateEvent* ev,
                RE::BSTEventSource<RE::TESActivateEvent>*) override {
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
                        Notify("See Sera for the haul.");
                    }
                });
                return RE::BSEventNotifyControl::kContinue;
            }
        };

        class HaulMenuSink final : public RE::BSTEventSink<RE::MenuOpenCloseEvent> {
        public:
            static HaulMenuSink& Get() {
                static HaulMenuSink s;
                return s;
            }

            RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* ev,
                RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override {
                if (!ev || ev->opening || ev->menuName != RE::ContainerMenu::MENU_NAME) {
                    return RE::BSEventNotifyControl::kContinue;
                }

                RE::NiPointer<RE::TESObjectREFR> target;
                if (RE::LookupReferenceByHandle(RE::ContainerMenu::GetTargetRefHandle(), target) && target &&
                    target->As<RE::Actor>()) {
                    RunOnGame([id = target->GetFormID()] { DressAfterTrade(ActorByFormId(id)); });
                }

                // Prefer the session flag set when we opened the Order Haul chest; also
                // accept a still-valid target handle (player opened the world chest).
                bool ours = ConsumeHaulMenuSession();
                if (!ours) {
                    auto* haul = HaulChest();
                    if (!haul) {
                        return RE::BSEventNotifyControl::kContinue;
                    }
                    const auto handle = RE::ContainerMenu::GetTargetRefHandle();
                    RE::NiPointer<RE::TESObjectREFR> refr;
                    if (!RE::LookupReferenceByHandle(handle, refr) || refr.get() != haul) {
                        return RE::BSEventNotifyControl::kContinue;
                    }
                    ours = true;
                }
                if (!ours) {
                    return RE::BSEventNotifyControl::kContinue;
                }

                RunOnGame([] { mission::Engine::Get().TryAutoSettleEmptyHaul(); });
                return RE::BSEventNotifyControl::kContinue;
            }
        };
    }

    void RegisterActivateSink() {
        if (auto* src = RE::ScriptEventSourceHolder::GetSingleton()) {
            src->AddEventSink<RE::TESActivateEvent>(&ActivateSink::Get());
            logger::info("Activate haul sink registered");
        }
        if (auto* ui = RE::UI::GetSingleton()) {
            ui->AddEventSink<RE::MenuOpenCloseEvent>(&HaulMenuSink::Get());
            logger::info("Haul container menu sink registered");
        }
    }
}
