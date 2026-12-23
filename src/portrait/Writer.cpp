#include "portrait/Writer.h"

#include "Debug.h"
#include "portrait/Crop.h"
#include "portrait/Hdr.h"
#include "portrait/History.h"
#include "portrait/Settings.h"
#include "portrait/Stem.h"
#include "ui/Board.h"

#include <fstream>

namespace nffa::portrait {
    namespace {
        std::string HrText(HRESULT hr) { return std::format("0x{:08X}", static_cast<std::uint32_t>(hr)); }

        // Read for every photo: HDR can be switched in game.
        HdrDisplay ReadHdrDisplay() {
            std::ifstream in(GameDir() / "Data" / "SKSE" / "Plugins" / "CommunityShaders" / "SettingsUser.json", std::ios::binary);
            const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            return ParseHdrDisplay(text);
        }

        // The back buffer is copied as presented. Community Shaders and Open Shaders write PQ/BT.2020 to it when
        // HDR is on, in either format below; saved undecoded it looks washed out. Leaves SDR frames alone.
        HRESULT DecodeHdrFrame(DirectX::ScratchImage& frame) {
            const auto format = frame.GetMetadata().format;
            const bool holdsHdr = format == DXGI_FORMAT_R10G10B10A2_UNORM || format == DXGI_FORMAT_R16G16B16A16_FLOAT;
            const bool shaderMod = GetModuleHandleW(L"CommunityShaders.dll") != nullptr;
            const HdrDisplay display = holdsHdr ? ReadHdrDisplay() : HdrDisplay{};
            const bool decode = ShouldDecodeHdr(Settings::Get().hdr, holdsHdr, shaderMod, display);
            logger::info("Portrait frame format {}: {}", static_cast<int>(format),
                decode ? std::format("HDR, paper white {} nits, peak {} nits", display.paperWhite, display.peakNits) : "SDR"s);
            if (!decode) {
                return S_OK;
            }
            const DirectX::Image* source = frame.GetImage(0, 0, 0);
            if (!source) {
                return E_FAIL;
            }
            DirectX::ScratchImage out;
            HRESULT hr = DirectX::TransformImage(
                *source,
                [&display](DirectX::XMVECTOR* to, const DirectX::XMVECTOR* from, size_t width, size_t) {
                    for (size_t x = 0; x < width; ++x) {
                        DirectX::XMFLOAT4 pixel;
                        DirectX::XMStoreFloat4(&pixel, from[x]);
                        const Rgb sdr = HdrToSdr({ pixel.x, pixel.y, pixel.z }, display);
                        to[x] = DirectX::XMVectorSet(sdr.r, sdr.g, sdr.b, 1.0f);
                    }
                },
                out);
            if (SUCCEEDED(hr)) {
                frame = std::move(out);
            }
            return hr;
        }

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
            // Without FORCE_SRGB the PNG is tagged gamma 1.0 and the board shows it washed out.
            HRESULT hr = DirectX::SaveToWICFile(image, DirectX::WIC_FLAGS_FORCE_SRGB, DirectX::GetWICCodec(DirectX::WIC_CODEC_PNG),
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

    namespace {
        struct CardJob {
            std::filesystem::path root;
            std::string stem;
            std::uint64_t dossierRev = 0;
        };

        std::mutex g_cardMx;
        std::vector<CardJob> g_cardQueue;
        std::unordered_set<std::string> g_cardQueued;  // stem.rev, so a board refresh does not queue twice
        std::unordered_set<std::string> g_cardFailed;  // stem.rev that failed: not retried this session
        bool g_cardWorker = false;

        // 2:3 centre crop of the dossier, shrunk to the card size.
        std::string MakeCard(const CardJob& job) {
            const auto latest = LatestFileName(job.stem);
            const auto dossier = job.root / L"dossiers" / std::wstring(latest.begin(), latest.end());
            if (FileRev(dossier) != job.dossierRev) {
                return {};  // retaken or deleted since it was queued; the next board refresh queues again
            }
            DirectX::ScratchImage loaded;
            // Keep the bytes as stored: WritePng tags the result sRGB again.
            HRESULT hr = DirectX::LoadFromWICFile(dossier.c_str(), DirectX::WIC_FLAGS_IGNORE_SRGB, nullptr, loaded);
            if (FAILED(hr)) {
                return "load " + HrText(hr);
            }
            const DirectX::Image& source = *loaded.GetImage(0, 0, 0);
            const int w = static_cast<int>(source.width);
            const int h = static_cast<int>(source.height);
            Rect rect{ 0, 0, w, h };
            if (w * kCardHeight > h * kCardWidth) {
                rect.width = h * kCardWidth / kCardHeight;
                rect.x = (w - rect.width) / 2;
            } else {
                rect.height = w * kCardHeight / kCardWidth;
                rect.y = (h - rect.height) / 2;
            }
            const auto name = CardFileName(job.stem, job.dossierRev);
            const auto target = job.root / L"cards" / std::wstring(name.begin(), name.end());
            if (auto error = SaveOne(source, rect, kCardWidth, kCardHeight, target); !error.empty()) {
                return error;
            }
            std::error_code ec;
            for (const auto& old : StaleCards(job.root, job.stem, job.dossierRev)) {
                std::filesystem::remove(old, ec);
            }
            return {};
        }

        void CardWorker() {
            const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            int made = 0;
            for (;;) {
                CardJob job;
                {
                    std::lock_guard lock(g_cardMx);
                    if (g_cardQueue.empty()) {
                        g_cardWorker = false;
                        g_cardQueued.clear();
                        break;
                    }
                    job = std::move(g_cardQueue.back());
                    g_cardQueue.pop_back();
                }
                if (const auto error = MakeCard(job); !error.empty()) {
                    logger::warn("Roster card for {} failed: {}", job.stem, error);
                    std::lock_guard lock(g_cardMx);
                    g_cardFailed.insert(std::format("{}.{}", job.stem, job.dossierRev));
                } else {
                    ++made;
                }
            }
            if (SUCCEEDED(com)) {
                CoUninitialize();
            }
            if (made > 0) {
                if (auto* tasks = SKSE::GetTaskInterface()) {
                    tasks->AddTask([] { ui::PushState(); });
                }
            }
        }
    }

    std::string RosterCard(const std::filesystem::path& root, std::string_view stem) {
        std::uint64_t rev = 0;
        auto card = CurrentCard(root, stem, &rev);
        if (!card.empty() || !rev) {
            return card;
        }
        std::lock_guard lock(g_cardMx);
        const auto key = std::format("{}.{}", stem, rev);
        if (!g_cardFailed.contains(key) && g_cardQueued.insert(key).second) {
            g_cardQueue.push_back({ root, std::string(stem), rev });
            if (!g_cardWorker) {
                g_cardWorker = true;
                std::thread(CardWorker).detach();
            }
        }
        return {};
    }

    void DeletePortraitFiles(const std::wstring& formIdHexStem) {
        std::string stem;
        std::ranges::transform(formIdHexStem, std::back_inserter(stem), [](wchar_t c) { return static_cast<char>(c); });
        DeleteLatest(ActiveRoot(), stem);
    }

    void SaveImages(const Job& job, DirectX::ScratchImage& frame) {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        const auto& settings = Settings::Get();
        const auto root = ActiveRoot();

        std::string error;
        DirectX::ScratchImage rgba;
        if (!std::filesystem::is_directory(settings.outputRoot)) {
            error = "NFF Adventures folder not found";
            logger::error("{} does not exist", settings.outputRoot.string());
        } else if (const HRESULT decoded = DecodeHdrFrame(frame); FAILED(decoded)) {
            error = "decode HDR " + HrText(decoded);
        } else if (const HRESULT hr = ToOpaqueRgba(frame, rgba); FAILED(hr)) {
            error = "convert " + HrText(hr);
        } else {
            const DirectX::Image& image = *rgba.GetImage(0, 0, 0);
            const int width = static_cast<int>(image.width);
            const int height = static_cast<int>(image.height);
            std::string stem;  // ASCII by construction (sanitized plugin name + hex)
            std::ranges::transform(job.slug, std::back_inserter(stem), [](wchar_t c) { return static_cast<char>(c); });
            PrepareStem(stem, job.legacy);

            const auto pending = PendingFileName(stem);
            const std::wstring pendingWide(pending.begin(), pending.end());
            error = SaveOne(image, MugshotRect(width, height, settings.mugshotFraction), settings.mugshotSize, settings.mugshotSize,
                root / L"portraits" / pendingWide);
            if (error.empty()) {
                error = SaveOne(image, DossierRect(width, height), settings.dossierWidth, settings.dossierHeight,
                    root / L"dossiers" / pendingWide);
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
