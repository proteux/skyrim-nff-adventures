#include "portrait/Portrait.h"

#include "Debug.h"
#include "portrait/BodySync.h"
#include "portrait/Booth.h"
#include "portrait/BoothUi.h"
#include "portrait/Capture.h"
#include "portrait/Input.h"
#include "portrait/Settings.h"

namespace nffa::portrait {
    void Init() {
        Settings::Get().Load();
        Capture::Get().InstallHook();
        InputSink::Get().Register();
        InitBoothUi();
        InitBodySync();
    }

    void InitBodyApis() {
        InitBodySync();
        InitBodySyncPostPostLoad();
    }

    void OnSaveGame() { Booth::Get().OnSave(); }

    void OnLoadGame() { Booth::Get().Abandon(); }

    bool CanCaptureNearPlayer(RE::Actor* target) {
        return target && target->Is3DLoaded() && Booth::Get().CanBringToPlayer(target);
    }

    bool BeginBooth(RE::Actor* target, std::string& error) {
        if (!target) {
            error = "No follower selected";
            return false;
        }
        if (!Booth::Get().Begin(target, error)) {
            return false;
        }
        ShowGuides();
        Notify("Portrait booth — F9 to shoot, Esc to cancel, +/- zoom, 0 reset view");
        return true;
    }
}
