#include "portrait/AnimProbe.h"

#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace nffa::portrait {
#ifdef NFFADVENTURES_DEBUG
    namespace {
        constexpr std::array kBoneNames{ "NPC Spine1 [Spn1]", "NPC Head [Head]", "NPC L UpperArm [LUar]",
            "NPC L Forearm [LLar]", "NPC R UpperArm [RUar]", "NPC R Forearm [RLar]", "NPC L Thigh [LThg]",
            "NPC L Calf [LClf]" };
        constexpr std::size_t kUpperArm = 2;
        constexpr std::size_t kForearm = 3;

        void CollectNodes(RE::NiAVObject* object, std::unordered_set<const void*>& nodes) {
            auto* node = object ? object->AsNode() : nullptr;
            if (!node) {
                return;
            }
            nodes.insert(node);
            for (const auto& child : node->GetChildren()) {
                CollectNodes(child.get(), nodes);
            }
        }

        float DegreesBetween(const RE::NiMatrix3& a, const RE::NiMatrix3& b) {
            float trace = 0.0F;
            for (int row = 0; row < 3; ++row) {
                for (int col = 0; col < 3; ++col) {
                    trace += a.entry[row][col] * b.entry[row][col];
                }
            }
            return std::acos(std::clamp((trace - 1.0F) * 0.5F, -1.0F, 1.0F)) * 57.29578F;
        }
    }

    void AnimProbe::Mark(RE::Actor* actor) {
        auto* root = actor ? actor->Get3D(false) : nullptr;
        for (std::size_t i = 0; i < kBones; ++i) {
            auto* bone = root ? root->GetObjectByName(kBoneNames[i]) : nullptr;
            nodes_[i] = bone;
            if (bone) {
                marked_[i] = bone->local.rotate;
            }
        }
    }

    void AnimProbe::Report(RE::Actor* actor, const char* when) {
        auto* root = actor ? actor->Get3D(false) : nullptr;
        if (!root) {
            logger::debug("AnimProbe {}: no 3D", when);
            return;
        }

        float turned = 0.0F;
        int replaced = 0;
        std::array<RE::NiAVObject*, kBones> bones{};
        for (std::size_t i = 0; i < kBones; ++i) {
            bones[i] = root->GetObjectByName(kBoneNames[i]);
            if (bones[i] != nodes_[i]) {
                ++replaced;
            } else if (bones[i]) {
                turned = std::max(turned, DegreesBetween(marked_[i], bones[i]->local.rotate));
            }
        }
        // 0 = arm straight down, about 45 or more with straight elbows = bind pose.
        float arm = -1.0F;
        if (bones[kUpperArm] && bones[kForearm]) {
            const auto dir = bones[kForearm]->world.translate - bones[kUpperArm]->world.translate;
            if (const float length = dir.Length(); length > 0.01F) {
                arm = std::acos(std::clamp(-dir.z / length, -1.0F, 1.0F)) * 57.29578F;
            }
        }
        const auto* process = actor->GetActorRuntimeData().currentProcess;
        logger::debug("AnimProbe {} {:08X}: turned={:.2f} replaced={} arm={:.0f} root={} culled={} ai={} high={}", when,
            actor->GetFormID(), turned, replaced, arm, static_cast<const void*>(root), root->GetAppCulled(),
            actor->IsAIEnabled(), process && process->high);

        RE::BSTSmartPointer<RE::BSAnimationGraphManager> manager;
        actor->GetAnimationGraphManager(manager);
        if (!manager) {
            logger::debug("AnimProbe {}: no graph manager", when);
            return;
        }
        std::unordered_set<const void*> shown;
        CollectNodes(root, shown);
        RE::BSSpinLockGuard lock(manager->GetRuntimeData().updateLock);
        logger::debug("AnimProbe {}: manager={} graphs={} active={}", when, static_cast<const void*>(manager.get()),
            manager->graphs.size(), manager->GetRuntimeData().activeGraph);
        for (const auto& graph : manager->graphs) {
            if (!graph) {
                logger::debug("AnimProbe {}:   null graph", when);
                continue;
            }
            // Compared by address only: a graph left on an old body may hold freed nodes.
            const auto onBody = std::ranges::count_if(graph->boneNodes,
                [&](const auto& entry) { return shown.contains(entry.node); });
            logger::debug("AnimProbe {}:   {} rootMatch={} holderMatch={} bones={} onBody={} animBones={} behavior={} "
                          "lod={} tracks={}",
                when, graph->projectName.c_str(), static_cast<const void*>(graph->rootNode) == root,
                graph->holder == actor, graph->boneNodes.size(), onBody, graph->numAnimBones,
                graph->behaviorGraph != nullptr, graph->characterInstance.currentLOD,
                graph->characterInstance.numTracksInLOD);
        }
    }
#else
    void AnimProbe::Mark(RE::Actor*) {}
    void AnimProbe::Report(RE::Actor*, const char*) {}
#endif
}
