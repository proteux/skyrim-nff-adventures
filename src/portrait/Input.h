#pragma once

namespace nffa::portrait {
    class InputSink : public RE::BSTEventSink<RE::InputEvent*> {
    public:
        static InputSink& Get();
        void Register();

        RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* events, RE::BSTEventSource<RE::InputEvent*>* source) override;
    };

    // Game-thread pump: Magelight UI mode swallows InputEvents, so booth camera/orbit
    // cannot rely on the input sink alone. Call when the booth opens / guides return.
    void PumpBoothFrames();
}
