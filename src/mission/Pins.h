#pragma once

#include "mission/GearFormulas.h"
#include "mission/WeaponPick.h"

#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <vector>

namespace nffa::mission {
    // Gear the player pinned on a follower: always part of their best kit, and nothing else may take its place.
    struct PinnedPiece {
        GearClass cls = GearClass::Cloth;
        std::uint32_t slots = 0;  // biped slots; 0 for a weapon

        bool IsWeapon() const { return slots == 0; }
    };

    // Whether two pieces can't both be pinned. A follower has one pinned weapon at most: their main one.
    inline bool PinsClash(const PinnedPiece& a, const PinnedPiece& b) {
        if (a.IsWeapon() && b.IsWeapon()) {
            return true;
        }
        const auto noHandFor = [](const PinnedPiece& weapon, const PinnedPiece& shield) {
            return weapon.IsWeapon() && shield.cls == GearClass::Shield && TakesBothHands(weapon.cls);
        };
        return (a.slots & b.slots) != 0 || noHandFor(a, b) || noHandFor(b, a);
    }

    // The pin that leaves no use for this piece, as an index into pins, or -1 if they could still use it.
    // Only for pieces that aren't pinned themselves.
    inline int LockingPin(const std::vector<PinnedPiece>& pins, const PinnedPiece& piece, bool dualWields) {
        int weapon = -1;
        int shield = -1;
        for (int i = 0; i < static_cast<int>(pins.size()); ++i) {
            if ((pins[i].slots & piece.slots) != 0) {
                return i;
            }
            if (pins[i].IsWeapon()) {
                weapon = i;
            } else if (pins[i].cls == GearClass::Shield) {
                shield = i;
            }
        }
        if (piece.cls == GearClass::Shield) {
            // An archer can still use one with their backup weapon.
            return weapon >= 0 && pins[weapon].cls == GearClass::TwoHanded ? weapon : -1;
        }
        if (!piece.IsWeapon()) {
            return -1;
        }
        if (weapon >= 0) {
            const bool bow = piece.cls == GearClass::Bow;
            const bool backup = pins[weapon].cls == GearClass::Bow ? !bow : bow;
            const bool offHand = dualWields && shield < 0 && piece.cls == GearClass::OneHanded &&
                                 pins[weapon].cls == GearClass::OneHanded;
            return backup || offHand ? -1 : weapon;
        }
        return shield >= 0 && piece.cls == GearClass::TwoHanded ? shield : -1;
    }

    // FNV-1a. Pins save this, so it must never change.
    constexpr std::uint64_t NameHash(std::string_view text) {
        std::uint64_t hash = 0xCBF29CE484222325ull;
        for (const char c : text) {
            hash = (hash ^ static_cast<unsigned char>(c)) * 0x100000001B3ull;
        }
        return hash;
    }

    // What tells copies of one item apart: "<enchantment form id>.<temper %>.<name hash>", empty for a plain
    // copy. The enchantment's id depends on the load order, so saves keep it apart from the rest.
    inline std::string MakeCopyKey(std::uint32_t enchantment, std::string_view rest) {
        return std::format("{:X}.{}", enchantment, rest);
    }
    inline bool SplitCopyKey(std::string_view key, std::uint32_t& enchantment, std::string& rest) {
        const auto dot = key.find('.');
        if (dot == std::string_view::npos || dot == 0 || dot > 8) {
            return false;
        }
        enchantment = 0;
        for (const char c : key.substr(0, dot)) {
            const int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
            if (digit < 0) {
                return false;
            }
            enchantment = enchantment * 16 + static_cast<std::uint32_t>(digit);
        }
        rest = key.substr(dot + 1);
        return !rest.empty();
    }
}
