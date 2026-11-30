#include "mission/Chance.h"
#include "mission/TravelMath.h"
#include "model/FormRef.h"
#include "portrait/Crop.h"

#include <cstdio>
#include <string>

namespace {
    int failures = 0;

#define CHECK(cond) \
    do { \
        if (!(cond)) { \
            ++failures; \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        } \
    } while (0)

    void CheckRect(const char* label, nffa::portrait::Rect got, nffa::portrait::Rect want) {
        if (!(got == want)) {
            ++failures;
            std::printf("FAIL %s: got %d,%d %dx%d, want %d,%d %dx%d\n", label, got.x, got.y, got.width, got.height, want.x,
                want.y, want.width, want.height);
        }
    }
}

int main() {
    using nffa::mission::RecallRefund;
    using nffa::mission::SuccessChance;
    using nffa::mission::UndersizeFactor;
    using nffa::model::FormRef;
    using nffa::model::SanitizePlugin;
    using nffa::portrait::DossierRect;
    using nffa::portrait::MugshotRect;

    CHECK(UndersizeFactor(0) == 0.0f);
    CHECK(UndersizeFactor(1) == 0.45f);
    CHECK(UndersizeFactor(2) == 0.72f);
    CHECK(UndersizeFactor(3) == 1.0f);
    CHECK(UndersizeFactor(4) == 1.0f);

    CHECK(SuccessChance(100.0f, 1.0f, 100.0f) == 40.0f);
    CHECK(SuccessChance(0.0f, 1.0f, 1000.0f) == 15.0f);
    CHECK(SuccessChance(10000.0f, 1.0f, 0.0f) == 95.0f);
    CHECK(SuccessChance(100.0f, 0.35f, 100.0f) < 40.0f);

    CHECK(RecallRefund(100) == 50);
    CHECK(RecallRefund(1) == 0);

    using nffa::mission::Distance2D;
    using nffa::mission::MissionHoursFromOneWays;
    using nffa::mission::OneWayHoursFromDistance;
    using nffa::mission::OneWayHoursFromXy;
    using nffa::mission::ZoneXy;
    using nffa::mission::kDefaultZoneXy;
    using nffa::mission::kMinOneWayHours;
    using nffa::mission::kTravelUnitsPerHour;

    {
        const auto riften = ZoneXy("Riften");
        const auto whiterun = ZoneXy("Whiterun Hold");
        CHECK(whiterun.x == kDefaultZoneXy.x);
        CHECK(riften.x > whiterun.x);
        const float dist = Distance2D(whiterun.x, whiterun.y, riften.x, riften.y);
        const float one = OneWayHoursFromDistance(dist);
        CHECK(one >= kMinOneWayHours);
        CHECK(one < 24.0f);
        CHECK(OneWayHoursFromXy(whiterun.x, whiterun.y, "Riften") == one);
        // Farthest of three drives round-trip; work is additive.
        CHECK(MissionHoursFromOneWays(2.0f, {}) == 2.0f);
        CHECK(MissionHoursFromOneWays(2.0f, { 1.0f, 3.0f, 2.0f }) == 2.0f + 2.0f * 3.0f);
        CHECK(MissionHoursFromOneWays(4.0f, { 0.5f }) == 4.0f + 1.0f);
        CHECK(OneWayHoursFromDistance(0.0f) == kMinOneWayHours);
        CHECK(OneWayHoursFromDistance(kTravelUnitsPerHour * 100.0f) == 24.0f);
    }

    CHECK(SanitizePlugin("nwsFollowerFramework.esp") == "nwsfollowerframework_esp");
    CHECK(SanitizePlugin("Skyrim.esm") == "skyrim_esm");
    {
        FormRef r{ "nwsFollowerFramework.esp", 0x487C1 };
        CHECK(r.stem() == "nwsfollowerframework_esp_0487c1");
        CHECK(r.key() == "nwsFollowerFramework.esp:0487C1");
        nlohmann::json j = r;
        FormRef back;
        from_json(j, back);
        CHECK(back.plugin == r.plugin);
        CHECK(back.localId == r.localId);
    }

    // Cosave loot/report shape smoke (no Engine).
    {
        nlohmann::json loot = nlohmann::json::array();
        loot.push_back({ { "plugin", "Skyrim.esm" }, { "formId", "0x63B46" }, { "count", 2 } });
        nlohmann::json report = { { "missionId", "m-1" }, { "title", "Test" }, { "success", true }, { "claimed", false },
            { "summary", "ok" }, { "members", nlohmann::json::array({ FormRef{ "Skyrim.esm", 0x14 } }) } };
        CHECK(loot.size() == 1);
        CHECK(report["members"].size() == 1);
        CHECK(report.value("success", false));
    }

    CheckRect("mugshot 1080p", MugshotRect(1920, 1080, 0.3), { 798, 378, 324, 324 });
    CheckRect("mugshot 1440p", MugshotRect(2560, 1440, 0.3), { 1064, 504, 432, 432 });
    CheckRect("mugshot 4K", MugshotRect(3840, 2160, 0.3), { 1596, 756, 648, 648 });
    CheckRect("mugshot too big", MugshotRect(1920, 1080, 1.5), { 420, 0, 1080, 1080 });
    CheckRect("mugshot narrow screen", MugshotRect(600, 1080, 1.0), { 0, 240, 600, 600 });

    CheckRect("dossier 1080p", DossierRect(1920, 1080), { 690, 270, 540, 810 });
    CheckRect("dossier 1440p", DossierRect(2560, 1440), { 920, 360, 720, 1080 });
    CheckRect("dossier 4K", DossierRect(3840, 2160), { 1380, 540, 1080, 1620 });
    CheckRect("dossier narrow screen", DossierRect(400, 1080), { 0, 340, 400, 600 });
    CheckRect("dossier empty screen", DossierRect(0, 0), {});

    if (failures) {
        std::printf("%d check(s) failed\n", failures);
        return 1;
    }
    std::printf("All checks passed\n");
    return 0;
}
