// SKEE Override (NiOverride) interface surface.
// Vtable layout must match skee64 — do not reorder or omit virtuals.
// Adapted in spirit from Magic Tattoos Framework's skee_interface.h (reference only).
#pragma once

#include "portrait/SKEEBodyMorph.h"

#include <cstddef>
#include <cstdint>

namespace skee {
    // Opaque forwards for Override ABI (never dereferenced through these names).
    class TESObjectARMO;
    class TESObjectARMA;
    class NiAVObject;
    class BGSTextureSet;

    using skee_u32 = std::uint32_t;
    using skee_i32 = std::int32_t;
    using skee_u16 = std::uint16_t;
    using skee_u8 = std::uint8_t;
    using skee_i8 = std::int8_t;

    namespace OverrideParam {
        enum : skee_u16 {
            kParam_ShaderEmissiveColor = 0,
            kParam_ShaderEmissiveMultiple = 1,
            kParam_ShaderGlossiness = 2,
            kParam_ShaderSpecularStrength = 3,
            kParam_ShaderLightingEffect1 = 4,
            kParam_ShaderLightingEffect2 = 5,
            kParam_ShaderTextureSet = 6,
            kParam_ShaderTintColor = 7,
            kParam_ShaderAlpha = 8,
            kParam_ShaderTexture = 9,
        };
        constexpr skee_u8 kIndexMax = 0xFF;
    }

    // Wrapper ABI (GetVersion >= 2). Order is the ABI.
    class IOverrideInterface : public IPluginInterface {
    public:
        enum {
            kPluginVersion1 = 1,
            kPluginVersion2 = 2,
            kCurrentPluginVersion = kPluginVersion2,
        };

        class GetVariant {
        public:
            virtual void Int(const skee_i32) = 0;
            virtual void Float(const float) = 0;
            virtual void String(const char*) = 0;
            virtual void Bool(const bool) = 0;
            virtual void TextureSet(const BGSTextureSet*) = 0;
        };

        class SetVariant {
        public:
            enum class Type { None, Int, Float, String, Bool, TextureSet };
            virtual Type GetType() { return Type::None; }
            virtual skee_i32 Int() { return 0; }
            virtual float Float() { return 0.0f; }
            virtual const char* String() { return nullptr; }
            virtual bool Bool() { return false; }
            virtual BGSTextureSet* TextureSet() { return nullptr; }
        };

        virtual bool HasArmorAddonNode(RE::TESObjectREFR*, bool, TESObjectARMO*, TESObjectARMA*, const char*, bool) = 0;
        virtual bool HasArmorOverride(RE::TESObjectREFR*, bool, TESObjectARMO*, TESObjectARMA*, const char*, skee_u16, skee_u8) = 0;
        virtual void AddArmorOverride(RE::TESObjectREFR*, bool, TESObjectARMO*, TESObjectARMA*, const char*, skee_u16, skee_u8, SetVariant&) = 0;
        virtual bool GetArmorOverride(RE::TESObjectREFR*, bool, TESObjectARMO*, TESObjectARMA*, const char*, skee_u16, skee_u8, GetVariant&) = 0;
        virtual void RemoveArmorOverride(RE::TESObjectREFR*, bool, TESObjectARMO*, TESObjectARMA*, const char*, skee_u16, skee_u8) = 0;
        virtual void SetArmorProperties(RE::TESObjectREFR*, bool) = 0;
        virtual void SetArmorProperty(RE::TESObjectREFR*, bool, TESObjectARMO*, TESObjectARMA*, const char*, skee_u16, skee_u8, SetVariant&, bool) = 0;
        virtual bool GetArmorProperty(RE::TESObjectREFR*, bool, TESObjectARMO*, TESObjectARMA*, const char*, skee_u16, skee_u8, GetVariant&) = 0;
        virtual void ApplyArmorOverrides(RE::TESObjectREFR*, TESObjectARMO*, TESObjectARMA*, NiAVObject*, bool) = 0;
        virtual void RemoveAllArmorOverrides() = 0;
        virtual void RemoveAllArmorOverridesByReference(RE::TESObjectREFR*) = 0;
        virtual void RemoveAllArmorOverridesByArmor(RE::TESObjectREFR*, bool, TESObjectARMO*) = 0;
        virtual void RemoveAllArmorOverridesByAddon(RE::TESObjectREFR*, bool, TESObjectARMO*, TESObjectARMA*) = 0;
        virtual void RemoveAllArmorOverridesByNode(RE::TESObjectREFR*, bool, TESObjectARMO*, TESObjectARMA*, const char*) = 0;

        virtual bool HasNodeOverride(RE::TESObjectREFR*, bool, const char*, skee_u16, skee_u8) = 0;
        virtual void AddNodeOverride(RE::TESObjectREFR*, bool, const char*, skee_u16, skee_u8, SetVariant&) = 0;
        virtual bool GetNodeOverride(RE::TESObjectREFR*, bool, const char*, skee_u16, skee_u8, GetVariant&) = 0;
        virtual void RemoveNodeOverride(RE::TESObjectREFR*, bool, const char*, skee_u16, skee_u8) = 0;
        virtual void SetNodeProperties(RE::TESObjectREFR*, bool) = 0;
        virtual void SetNodeProperty(RE::TESObjectREFR*, bool, const char*, skee_u16, skee_u8, SetVariant&, bool) = 0;
        virtual bool GetNodeProperty(RE::TESObjectREFR*, bool, const char*, skee_u16, skee_u8, GetVariant&) = 0;
        virtual void ApplyNodeOverrides(RE::TESObjectREFR*, NiAVObject*, bool) = 0;
        virtual void RemoveAllNodeOverrides() = 0;
        virtual void RemoveAllNodeOverridesByReference(RE::TESObjectREFR*) = 0;
        virtual void RemoveAllNodeOverridesByNode(RE::TESObjectREFR*, bool, const char*) = 0;

        virtual bool HasSkinOverride(RE::TESObjectREFR*, bool, bool, skee_u32, skee_u16, skee_u8) = 0;
        virtual void AddSkinOverride(RE::TESObjectREFR*, bool, bool, skee_u32, skee_u16, skee_u8, SetVariant&) = 0;
        virtual bool GetSkinOverride(RE::TESObjectREFR*, bool, bool, skee_u32, skee_u16, skee_u8, GetVariant&) = 0;
        virtual void RemoveSkinOverride(RE::TESObjectREFR*, bool, bool, skee_u32, skee_u16, skee_u8) = 0;
        virtual void SetSkinProperties(RE::TESObjectREFR*, bool) = 0;
        virtual void SetSkinProperty(RE::TESObjectREFR*, bool, skee_u32, skee_u16, skee_u8, SetVariant&, bool) = 0;
        virtual bool GetSkinProperty(RE::TESObjectREFR*, bool, skee_u32, skee_u16, skee_u8, GetVariant&) = 0;
        virtual void ApplySkinOverrides(RE::TESObjectREFR*, bool, TESObjectARMO*, TESObjectARMA*, skee_u32, NiAVObject*, bool) = 0;
        virtual void RemoveAllSkinOverrides() = 0;
        virtual void RemoveAllSkinOverridesByReference(RE::TESObjectREFR*) = 0;
        virtual void RemoveAllSkinOverridesBySlot(RE::TESObjectREFR*, bool, bool, skee_u32) = 0;
    };

    class StringVariant : public IOverrideInterface::SetVariant {
    public:
        explicit StringVariant(const char* v) noexcept : _v(v) {}
        Type GetType() override { return Type::String; }
        const char* String() override { return _v; }

    private:
        const char* _v;
    };

    class FloatVariant : public IOverrideInterface::SetVariant {
    public:
        explicit FloatVariant(float v) noexcept : _v(v) {}
        Type GetType() override { return Type::Float; }
        float Float() override { return _v; }

    private:
        float _v;
    };

    class IntVariant : public IOverrideInterface::SetVariant {
    public:
        explicit IntVariant(skee_i32 v) noexcept : _v(v) {}
        Type GetType() override { return Type::Int; }
        skee_i32 Int() override { return _v; }

    private:
        skee_i32 _v;
    };

    // Legacy RaceMenu 0.4.19.x (GetVersion == 1): concrete OverrideInterface vtable.
    // Only SetNodeProperty (slot 14) is used for numeric props; textures go through Papyrus.
    struct OverrideVariantV1 {
        enum : skee_u8 { kType_None = 0, kType_String = 2, kType_Int = 3, kType_Float = 4, kType_Bool = 5 };

        skee_u16 key = 0;
        skee_u8 type = 0;
        skee_i8 index = -1;
        union {
            skee_i32 i;
            skee_u32 u;
            float f;
            bool b;
            void* p;
        } data{};
        void* _str0 = nullptr;
        void* _str1 = nullptr;

        void SetFloat(skee_u16 k, skee_i8 idx, float v) {
            key = k;
            type = kType_Float;
            index = idx;
            data.f = v;
        }
        void SetInt(skee_u16 k, skee_i8 idx, skee_i32 v) {
            key = k;
            type = kType_Int;
            index = idx;
            data.i = v;
        }
    };
    static_assert(sizeof(OverrideVariantV1) == 32, "OverrideVariant v1 layout drift");
    static_assert(offsetof(OverrideVariantV1, data) == 8, "OverrideVariant v1 data offset");

    class IOverrideInterfaceV1 {
    public:
        virtual ~IOverrideInterfaceV1() = default;
        virtual skee_u32 GetVersion() = 0;
        virtual void _vf02() = 0;
        virtual void _vf03() = 0;
        virtual void _vf04() = 0;
        virtual void _vf05() = 0;
        virtual void _vf06() = 0;
        virtual void _vf07() = 0;
        virtual void _vf08() = 0;
        virtual void _vf09() = 0;
        virtual void _vf10() = 0;
        virtual void _vf11() = 0;
        virtual void _vf12() = 0;
        virtual void _vf13() = 0;
        virtual void SetNodeProperty(RE::TESObjectREFR* refr, void* nodeName, OverrideVariantV1* value, bool immediate) = 0;
    };
}
