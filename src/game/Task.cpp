#include "game/Task.h"

#include "Debug.h"

#include <thread>

namespace nffa::game {
    void RunOnGame(std::function<void()> fn) {
        auto* task = SKSE::GetTaskInterface();
        if (!task || !fn) {
            return;
        }
        task->AddTask([fn = std::move(fn)] { fn(); });
    }

    void PostFromMagelight(MAGELIGHT_API::MagelightApi4 const* api, std::function<void()> fn) {
        if (!fn) {
            return;
        }
        if (api && api->PostGameTask) {
            auto* heap = new std::function<void()>(std::move(fn));
            if (api->PostGameTask(
                    [](void* user) {
                        auto* f = static_cast<std::function<void()>*>(user);
                        try {
                            (*f)();
                        } catch (const std::exception& e) {
                            logger::error("PostGameTask fault: {}", e.what());
                        } catch (...) {
                            logger::error("PostGameTask fault");
                        }
                        delete f;
                    },
                    heap) != MAGELIGHT_API::Result::Ok) {
                delete heap;
                logger::error("PostGameTask rejected");
            }
            return;
        }
        // Host older than 0.30.1: leave the render/page thread before AddTask.
        std::thread([fn = std::move(fn)]() mutable { RunOnGame(std::move(fn)); }).detach();
    }
}
