#include "portrait/Writer.h"

#include "Debug.h"
#include "portrait/Crop.h"
#include "portrait/History.h"
#include "portrait/Settings.h"
#include "portrait/Stem.h"

namespace nffa::portrait {
    namespace {
        std::string HrText(HRESULT hr) { return std::format("0x{:08X}", static_cast<std::uint32_t>(hr)); }

        HRESULT ToOpaqueRgba(DirectX::ScratchImage& frame, DirectX::ScratchImage& out) {
            const DirectX::Image* source = frame.GetImage(0, 0, 0);
            if (!source) {
                return E_FAIL;
            }
            DirectX::Image view = *source;
            view.format = DirectX::MakeLinear(view.format);
            HRESULT hr = view.format == DXGI_FORMAT_R8G8B8A8_UNORM
                             ? out.InitializeFromImage(view)
                             : DirectX::Convert(view, DXGI_FORMAT_R8G8B8A8_UNORM, DirectX::TEX_FILTER_DEFAULT,
                                   DirectX::TEX_THRESHOLD_DEFAULT, out);
            if (FAILED(hr)) {
                return hr;
            }
            const DirectX::Image* image = out.GetImage(0, 0, 0);
            for (size_t y = 0; y < image->height; ++y) {
                std::uint8_t* row = image->pixels + y * image->rowPitch;
                for (size_t x = 0; x < image->width; ++x) {
                    row[x * 4 + 3] = 0xFF;
                }
            }
            return S_OK;
        }

        HRESULT CropAndResize(const DirectX::Image& source, const Rect& rect, int width, int height, DirectX::ScratchImage& out) {
            DirectX::ScratchImage cropped;
            HRESULT hr = cropped.Initialize2D(source.format, rect.width, rect.height, 1, 1);
            if (FAILED(hr)) {
                return hr;
            }
            const DirectX::Rect area(rect.x, rect.y, rect.width, rect.height);
            hr = DirectX::CopyRectangle(source, area, *cropped.GetImage(0, 0, 0), DirectX::TEX_FILTER_DEFAULT, 0, 0);
            if (FAILED(hr)) {
                return hr;
            }
            if (rect.width == width && rect.height == height) {
                out = std::move(cropped);
                return S_OK;
            }
            return DirectX::Resize(*cropped.GetImage(0, 0, 0), width, height, DirectX::TEX_FILTER_CUBIC, out);
        }

        HRESULT WritePng(const DirectX::Image& image, const std::filesystem::path& target) {
            std::filesystem::path temp = target;
            temp += L".tmp";
            HRESULT hr = DirectX::SaveToWICFile(image, DirectX::WIC_FLAGS_NONE, DirectX::GetWICCodec(DirectX::WIC_CODEC_PNG),
                temp.c_str(), &GUID_WICPixelFormat24bppBGR);
            if (FAILED(hr)) {
                DeleteFileW(temp.c_str());
                return hr;
            }
            if (!MoveFileExW(temp.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
                hr = HRESULT_FROM_WIN32(GetLastError());
                DeleteFileW(temp.c_str());
                return hr;
            }
            return S_OK;
        }

        std::string SaveOne(const DirectX::Image& frame, const Rect& rect, int width, int height, const std::filesystem::path& target) {
            std::error_code ec;
            std::filesystem::create_directories(target.parent_path(), ec);
            DirectX::ScratchImage sized;
            HRESULT hr = CropAndResize(frame, rect, width, height, sized);
            if (FAILED(hr)) {
                return "resize " + HrText(hr);
            }
            hr = WritePng(*sized.GetImage(0, 0, 0), target);
            if (FAILED(hr)) {
                return "write " + HrText(hr);
            }
            logger::info("Wrote {} ({}x{} from {},{} {}x{})", target.string(), width, height, rect.x, rect.y, rect.width,
                rect.height);
            return {};
        }
    }

    void DeletePortraitFiles(const std::wstring& formIdHexStem) {
        std::string stem;
        std::ranges::transform(formIdHexStem, std::back_inserter(stem), [](wchar_t c) { return static_cast<char>(c); });
        DeleteLatest(Settings::Get().outputRoot, stem);
    }

    void SaveImages(const Job& job, DirectX::ScratchImage& frame) {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        const auto& settings = Settings::Get();

        std::string error;
        DirectX::ScratchImage rgba;
        if (!std::filesystem::is_directory(settings.outputRoot)) {
            error = "NFF Adventures folder not found";
            logger::error("{} does not exist", settings.outputRoot.string());
        } else if (const HRESULT hr = ToOpaqueRgba(frame, rgba); FAILED(hr)) {
            error = "convert " + HrText(hr);
        } else {
            const DirectX::Image& image = *rgba.GetImage(0, 0, 0);
            const int width = static_cast<int>(image.width);
            const int height = static_cast<int>(image.height);
            std::string stem;  // ASCII by construction (sanitized plugin name + hex)
            std::ranges::transform(job.slug, std::back_inserter(stem), [](wchar_t c) { return static_cast<char>(c); });
            MigrateLegacyStem(settings.outputRoot, stem, job.legacy);

            const auto pending = PendingFileName(stem);
            const std::wstring pendingWide(pending.begin(), pending.end());
            error = SaveOne(image, MugshotRect(width, height, settings.mugshotFraction), settings.mugshotSize, settings.mugshotSize,
                settings.outputRoot / L"portraits" / pendingWide);
            if (error.empty()) {
                error = SaveOne(image, DossierRect(width, height), settings.dossierWidth, settings.dossierHeight,
                    settings.outputRoot / L"dossiers" / pendingWide);
            }
        }

        const bool ok = error.empty();
        if (!ok) {
            logger::error("Portrait for {} failed: {}", job.name, error);
            Notify(std::format("NFF Adventures portrait for {} failed: {}", job.name, error));
        }
        if (auto* tasks = SKSE::GetTaskInterface()) {
            tasks->AddTask([job, ok] { Capture::Get().OnSaveComplete(ok, job); });
        }
        if (SUCCEEDED(com)) {
            CoUninitialize();
        }
    }
}
