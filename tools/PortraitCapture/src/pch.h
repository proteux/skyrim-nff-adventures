#pragma once

#include "RE/Skyrim.h"
#include "SKSE/SKSE.h"

#include <Windows.h>
#include <DirectXTex.h>
#include <d3d11.h>
#include <dxgi.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <thread>

// COM headers define `interface` as a macro.
#ifdef interface
#    undef interface
#endif
// Win32 maps GetObject to GetObjectW, which breaks RE::BSScript::Variable::GetObject.
#ifdef GetObject
#    undef GetObject
#endif

#include <SimpleIni.h>
#include <spdlog/sinks/basic_file_sink.h>

using namespace std::literals;

namespace logger = SKSE::log;
