#include "mutation/FaceTintApply.h"

#include "Debug.h"
#include "model/FormRef.h"
#include "mutation/OverlayApply.h"

#include <RE/B/BSLightingShaderMaterialFacegen.h>
#include <RE/B/BSLightingShaderProperty.h>
#include <RE/B/BSShaderManager.h>
#include <RE/N/NiSourceTexture.h>

namespace nffa::mutation {
    namespace {
        RE::BSLightingShaderMaterialFacegen* FaceMaterial(RE::Actor* actor) {
            auto* object = actor->GetHeadPartObject(RE::BGSHeadPart::HeadPartType::kFace);
            auto* geom = object ? object->AsGeometry() : nullptr;
            auto* prop = geom ? geom->GetGeometryRuntimeData().shaderProperty.get() : nullptr;
            auto* lighting = prop ? netimmerse_cast<RE::BSLightingShaderProperty*>(prop) : nullptr;
            auto* material = lighting ? lighting->material : nullptr;
            return material && material->GetFeature() == RE::BSShaderMaterial::Feature::kFaceGen
                       ? static_cast<RE::BSLightingShaderMaterialFacegen*>(material)
                       : nullptr;
        }
    }

    void RestoreBakedFaceTint(RE::Actor* actor) {
        if (!actor || !actor->Is3DLoaded()) {
            return;
        }
        auto* base = actor->GetActorBase();
        auto* face = base ? base->GetRootFaceNPC() : nullptr;
        const auto path = model::FaceTintPath(model::RefOf(face ? face : base));
        if (path.empty() || !OverlayTextureExists(path)) {
            return;
        }
        auto* material = FaceMaterial(actor);
        if (!material) {
            return;
        }
        RE::NiPointer<RE::NiTexture> loaded;
        RE::BSShaderManager::GetTexture(("textures\\" + path).c_str(), true, loaded, false);
        auto* baked = loaded ? netimmerse_cast<RE::NiSourceTexture*>(loaded.get()) : nullptr;
        if (!baked || !baked->rendererTexture || material->tintTexture.get() == baked) {
            return;
        }
        material->tintTexture = RE::NiPointer<RE::NiSourceTexture>(baked);
        logger::info("FaceTint: {:08X} back to {} ({}x{})", actor->GetFormID(), path, baked->rendererTexture->width,
            baked->rendererTexture->height);
    }

    void TickFaceTints(const Ledger& ledger, const std::function<RE::Actor*(const std::string&)>& actorOf) {
        for (const auto& [key, state] : ledger.followers) {
            if (state.headRebuilt && !state.wereTransformed) {
                RestoreBakedFaceTint(actorOf(key));
            }
        }
    }
}
