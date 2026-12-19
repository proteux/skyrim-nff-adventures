#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <string_view>

namespace nffa::mission {
    enum class MissionPhase : std::uint8_t { Pending, Outbound, Working, Returning, Done };

    struct PhaseDelayRoll {
        float hours = 0.0f;
        std::string_view label;
    };

    // Chance a phase goes wrong: ~15% + 5%×tier, capped at 40%.
    inline float PhaseDelayChance(int tier) {
        return std::clamp(0.15f + 0.05f * static_cast<float>(std::max(1, tier)), 0.15f, 0.40f);
    }

    inline std::string_view PhaseDelayLabel(MissionPhase phase, std::uint32_t pick) {
        static constexpr std::string_view kOutbound[] = {
            "Wrong turn", "Washed-out road", "Bandit checkpoint", "Lost the trail"
        };
        static constexpr std::string_view kWorking[] = {
            "Harder than expected", "Equipment failure", "Local trouble", "Bad intel"
        };
        static constexpr std::string_view kReturn[] = {
            "Storm on the road", "Injured pace", "Forced detour", "Blocked pass"
        };
        const std::string_view* table = kWorking;
        std::size_t n = 4;
        if (phase == MissionPhase::Outbound) {
            table = kOutbound;
        } else if (phase == MissionPhase::Returning) {
            table = kReturn;
        }
        return table[pick % n];
    }

    // Extra hours = 25–75% of the phase baseline when a setback hits.
    template <class Rng>
    inline PhaseDelayRoll RollPhaseDelay(int tier, float baselineHours, MissionPhase phase, Rng& rng) {
        PhaseDelayRoll out;
        const float base = std::max(0.0f, baselineHours);
        if (base <= 0.0f) {
            return out;
        }
        std::uniform_real_distribution<float> unit(0.0f, 1.0f);
        if (unit(rng) > PhaseDelayChance(tier)) {
            return out;
        }
        const float frac = 0.25f + 0.50f * unit(rng);
        out.hours = base * frac;
        out.label = PhaseDelayLabel(phase, static_cast<std::uint32_t>(unit(rng) * 1000.0f));
        return out;
    }

    struct PhaseClock {
        float oneWayHours = 0.0f;
        float workHours = 0.0f;
        float delayOutbound = 0.0f;
        float delayWork = 0.0f;
        float delayReturn = 0.0f;

        float OutboundHours() const { return std::max(0.0f, oneWayHours) + std::max(0.0f, delayOutbound); }
        float WorkingHours() const { return std::max(0.0f, workHours) + std::max(0.0f, delayWork); }
        float ReturnHours() const { return std::max(0.0f, oneWayHours) + std::max(0.0f, delayReturn); }
        float BaselineDurationHours() const {
            return std::max(0.0f, workHours) + 2.0f * std::max(0.0f, oneWayHours);
        }
        float ActualDurationHours() const { return OutboundHours() + WorkingHours() + ReturnHours(); }
    };

    struct PhaseView {
        MissionPhase phase = MissionPhase::Pending;
        float phaseProgress = 0.0f;
        float revealedDurationHours = 0.0f;
        float revealedRemainingHours = 0.0f;
        std::string_view setback;
    };

    inline const char* MissionPhaseName(MissionPhase p) {
        switch (p) {
        case MissionPhase::Pending:
            return "pending";
        case MissionPhase::Outbound:
            return "outbound";
        case MissionPhase::Working:
            return "working";
        case MissionPhase::Returning:
            return "returning";
        case MissionPhase::Done:
            return "done";
        }
        return "pending";
    }

    // elapsedHours is wall time since start; pending/completed short-circuit.
    // Revealed duration hides future delays until that phase is entered.
    inline PhaseView ComputePhaseView(const PhaseClock& clock, float elapsedHours, bool pending, bool completed,
        std::string_view setbackOutbound, std::string_view setbackWork, std::string_view setbackReturn) {
        PhaseView v;
        const float baseline = clock.BaselineDurationHours();
        if (pending) {
            v.phase = MissionPhase::Pending;
            v.phaseProgress = 0.0f;
            v.revealedDurationHours = baseline;
            v.revealedRemainingHours = baseline;
            return v;
        }
        if (completed) {
            v.phase = MissionPhase::Done;
            v.phaseProgress = 1.0f;
            v.revealedDurationHours = clock.ActualDurationHours();
            v.revealedRemainingHours = 0.0f;
            return v;
        }

        const float outH = clock.OutboundHours();
        const float workH = clock.WorkingHours();
        const float retH = clock.ReturnHours();
        const float elapsed = std::max(0.0f, elapsedHours);

        float revealed = baseline;
        if (elapsed < outH) {
            v.phase = MissionPhase::Outbound;
            v.phaseProgress = outH > 0.0f ? std::clamp(elapsed / outH, 0.0f, 1.0f) : 1.0f;
            revealed += std::max(0.0f, clock.delayOutbound);
            v.setback = clock.delayOutbound > 0.0f ? setbackOutbound : std::string_view{};
        } else if (elapsed < outH + workH) {
            v.phase = MissionPhase::Working;
            const float into = elapsed - outH;
            v.phaseProgress = workH > 0.0f ? std::clamp(into / workH, 0.0f, 1.0f) : 1.0f;
            revealed += std::max(0.0f, clock.delayOutbound) + std::max(0.0f, clock.delayWork);
            v.setback = clock.delayWork > 0.0f ? setbackWork : std::string_view{};
        } else {
            v.phase = MissionPhase::Returning;
            const float into = elapsed - outH - workH;
            v.phaseProgress = retH > 0.0f ? std::clamp(into / retH, 0.0f, 1.0f) : 1.0f;
            revealed += std::max(0.0f, clock.delayOutbound) + std::max(0.0f, clock.delayWork) +
                        std::max(0.0f, clock.delayReturn);
            v.setback = clock.delayReturn > 0.0f ? setbackReturn : std::string_view{};
        }
        v.revealedDurationHours = revealed;
        v.revealedRemainingHours = std::max(0.0f, revealed - elapsed);
        return v;
    }
}
