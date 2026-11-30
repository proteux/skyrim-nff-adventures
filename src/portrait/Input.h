#pragma once

namespace nffa::portrait {
    class InputSink : public RE::BSTEventSink<RE::InputEvent*> {
    public:
        static InputSink& Get();
        void Register();

        RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* events, RE::BSTEventSource<RE::InputEvent*>* source) override;
    };
}
