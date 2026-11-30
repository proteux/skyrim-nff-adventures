#include "portrait/Capture.h"

#include "Debug.h"
#include "portrait/Booth.h"
#include "portrait/BoothUi.h"
#include "portrait/Settings.h"
#include "portrait/Writer.h"

using Microsoft::WRL::ComPtr;

namespace nffa::portrait {
    namespace {
        using PresentFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
        PresentFn originalPresent = nullptr;

        HRESULT STDMETHODCALLTYPE HookedPresent(IDXGISwapChain* swapChain, UINT syncInterval, UINT flags) {
            Capture::Get().OnPresent(swapChain, flags);
            return originalPresent(swapChain, syncInterval, flags);
        }

        constexpr std::size_t kPresentSlot = 8;
        constexpr auto kStuckAfter = 3s;
    }

    Capture& Capture::Get() {
        static Capture capture;
        return capture;
    }

    bool Capture::InstallHook() {
        auto* window = RE::BSGraphics::Renderer::GetCurrentRenderWindow();
        auto* swapChain = window ? reinterpret_cast<IDXGISwapChain*>(window->swapChain) : nullptr;
        if (!swapChain) {
            logger::error("No swap chain yet; captures are unavailable");
            return false;
        }
        auto** vtable = *reinterpret_cast<void***>(swapChain);
        originalPresent = reinterpret_cast<PresentFn>(vtable[kPresentSlot]);
        REL::safe_write(reinterpret_cast<std::uintptr_t>(&vtable[kPresentSlot]), reinterpret_cast<std::uintptr_t>(&HookedPresent));
        hooked_ = true;
        logger::info("Hooked Present");
        return true;
    }

    bool Capture::Request(Job job) {
        auto* ui = RE::UI::GetSingleton();
        if (!hooked_ || !ui || Busy()) {
            return false;
        }
        if (job.fromBooth) {
            HideGuides();
            HideReview();
        }
        job_ = std::move(job);
        menusWereShown_ = ui->IsShowingMenus();
        ui->ShowMenus(false);
        framesSeen_ = 0;
        requestedAt_ = std::chrono::steady_clock::now();
        state_ = State::kHiding;
        return true;
    }

    void Capture::AbandonIfStuck() {
        if (state_.load() == State::kHiding && std::chrono::steady_clock::now() - requestedAt_ > kStuckAfter) {
            logger::warn("Present never came for {}; giving up", job_.name);
            state_ = State::kIdle;
            RestoreMenus();
            if (job_.fromBooth) {
                ShowGuides();
            }
        }
    }

    void Capture::RestoreMenus() {
        if (menusWereShown_) {
            if (auto* ui = RE::UI::GetSingleton()) {
                ui->ShowMenus(true);
            }
        }
    }

    void Capture::OnPresent(IDXGISwapChain* swapChain, UINT flags) {
        if (state_.load() != State::kHiding || (flags & DXGI_PRESENT_TEST)) {
            return;
        }
        if (++framesSeen_ < Settings::Get().hideFrames) {
            return;
        }

        auto image = std::make_unique<DirectX::ScratchImage>();
        ComPtr<ID3D11Texture2D> backBuffer;
        HRESULT hr = swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer));
        if (SUCCEEDED(hr)) {
            ComPtr<ID3D11Device> device;
            backBuffer->GetDevice(&device);
            ComPtr<ID3D11DeviceContext> context;
            device->GetImmediateContext(&context);
            hr = DirectX::CaptureTexture(device.Get(), context.Get(), backBuffer.Get(), *image);
        }

        Job job = std::move(job_);
        state_ = State::kRestoring;
        SKSE::GetTaskInterface()->AddTask([this] {
            RestoreMenus();
            state_ = State::kIdle;
        });

        if (FAILED(hr)) {
            logger::error("Could not copy the frame for {}: 0x{:08X}", job.name, static_cast<std::uint32_t>(hr));
            Notify(std::format("NFF Adventures portrait failed for {}", job.name));
            if (job.fromBooth) {
                SKSE::GetTaskInterface()->AddTask([] { ShowGuides(); });
            }
            return;
        }
        std::thread([job = std::move(job), image = std::move(image)]() mutable { SaveImages(job, *image); }).detach();
    }

    void Capture::OnSaveComplete(bool ok, const Job& job) {
        if (!job.fromBooth) {
            if (ok) {
                Notify(std::format("Saved NFF Adventures portrait for {}", job.name));
            }
            return;
        }
        if (!ok) {
            ShowGuides();
            return;
        }
        const std::string stem(job.slug.begin(), job.slug.end());
        ShowReview(stem, job.name);
    }
}
