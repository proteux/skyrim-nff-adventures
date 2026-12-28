#include "game/Mood.h"

#include "Debug.h"
#include "game/Nff.h"

#include <algorithm>
#include <unordered_set>

namespace nffa::game {
    namespace {
        // The "mood" set holds; the dialogue one snaps back.
        constexpr std::uint32_t kHappy = RE::BSFaceGenKeyframeMultiple::MoodHappy;

        std::unordered_set<std::uint32_t> g_happy;  // whose smile is ours

        RE::BSFaceGenAnimationData* Face(std::uint32_t id) {
            auto* actor = ActorByFormId(id);
            return actor && actor->Is3DLoaded() ? actor->GetFaceGenAnimationData() : nullptr;
        }

        // Read directly: GetActiveExpression would need another Address Library ID. Call with the face locked.
        bool ShowsHappy(const RE::BSFaceGenAnimationData& face) {
            const auto& expr = face.expressionKeyFrame;
            return face.exprOverride && expr.values && expr.count > kHappy && expr.values[kHappy] > 0.0f;
        }
    }

    void SyncHappyFaces(const std::vector<std::uint32_t>& actorIds) {
        for (auto it = g_happy.begin(); it != g_happy.end();) {
            if (std::ranges::contains(actorIds, *it)) {
                ++it;
                continue;
            }
            // Not loaded: the smile went with their 3D.
            if (auto* face = Face(*it)) {
                RE::BSSpinLockGuard lock(face->lock);
                if (ShowsHappy(*face)) {
                    face->ClearExpressionOverride();
                    face->Reset(0.0f, true, false, false, false);
                }
            }
            NFFA_DEBUG("Mood: {:08X} back to normal", *it);
            it = g_happy.erase(it);
        }
        for (const auto id : actorIds) {
            auto* face = Face(id);
            if (!face) {
                continue;
            }
            RE::BSSpinLockGuard lock(face->lock);
            // Held already, by us or by another mod (a Magic Tattoos mood): theirs stays.
            if (face->exprOverride) {
                continue;
            }
            face->SetExpressionOverride(kHappy, 1.0f);
            face->exprOverride = true;
            if (g_happy.insert(id).second) {
                NFFA_DEBUG("Mood: {:08X} is happy", id);
            }
        }
    }
}
