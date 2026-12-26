#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <format>
#include <string>
#include <string_view>

namespace nffa::model {
    // 25 -> "25", 1.8 -> "1.8": weak enchantments are easy to miss when rounded.
    inline std::string EffectNumber(float value) {
        const float tenths = std::round(value * 10.0f) / 10.0f;
        return tenths == std::round(tenths) ? std::format("{:.0f}", tenths) : std::format("{:.1f}", tenths);
    }

    // An effect's own description with its numbers filled in: <mag>, <dur> and <area>. Other tags only
    // highlight what is inside them ("<50>% chance"), so they lose their brackets.
    inline std::string EffectText(std::string_view text, float magnitude, float duration, float area) {
        std::string out;
        while (!text.empty()) {
            const auto open = text.find('<');
            const auto close = open == text.npos ? text.npos : text.find('>', open);
            if (close == text.npos) {
                out += text;
                break;
            }
            out += text.substr(0, open);
            std::string tag(text.substr(open + 1, close - open - 1));
            std::string lower = tag;
            std::ranges::transform(lower, lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            out += lower == "mag"    ? EffectNumber(std::fabs(magnitude))
                   : lower == "dur"  ? EffectNumber(duration)
                   : lower == "area" ? EffectNumber(area)
                                     : tag;
            text.remove_prefix(close + 1);
        }
        const auto space = [](unsigned char c) { return std::isspace(c) != 0; };
        std::ranges::replace_if(out, space, ' ');
        out.erase(out.begin(), std::ranges::find_if_not(out, space));
        while (!out.empty() && out.back() == ' ') {
            out.pop_back();
        }
        return out;
    }

    // The game's word for how far an item is tempered, from its health (1.0 untempered). Empty below 1.1.
    inline const char* TemperName(float health) {
        constexpr const char* kNames[] = { "", "Fine", "Superior", "Exquisite", "Flawless", "Epic", "Legendary" };
        const int step = static_cast<int>(std::floor((health - 1.0f) * 10.0f + 0.01f));
        return kNames[std::clamp(step, 0, 6)];
    }
}
