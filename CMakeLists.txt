cmake_minimum_required(VERSION 3.21)

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" NFFA_VERSION)
string(STRIP "${NFFA_VERSION}" NFFA_VERSION)

project(NFFAdventures VERSION ${NFFA_VERSION} DESCRIPTION "NFF Adventures mission board" LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(CTest)

find_package(nlohmann_json CONFIG REQUIRED)
find_package(CommonLibSSE CONFIG REQUIRED)
find_package(directxtex CONFIG REQUIRED)
find_package(SimpleIni CONFIG REQUIRED)

option(NFFADVENTURES_DEBUG "Verbose NFF Adventures debug logging" OFF)

configure_file(src/Version.h.in "${CMAKE_CURRENT_BINARY_DIR}/generated/Version.h" @ONLY)
configure_file(tools/PortraitCapture/src/Version.h.in "${CMAKE_CURRENT_BINARY_DIR}/generated/PortraitVersion.h" @ONLY)

# --- Mission board plugin ---
add_commonlibsse_plugin(${PROJECT_NAME}
    NAME "NFFAdventures"
    AUTHOR "white"
    USE_ADDRESS_LIBRARY
    SOURCES
        src/main.cpp
        src/game/Nff.cpp
        src/game/Park.cpp
        src/game/Rewards.cpp
        src/game/Papyrus.cpp
        src/game/ActivateSink.cpp
        src/ui/Board.cpp
        src/mission/Score.cpp
        src/mission/Catalog.cpp
        src/mission/Engine.cpp
        src/mission/Serialize.cpp
)
target_include_directories(${PROJECT_NAME} PRIVATE src include include/magelight "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(${PROJECT_NAME} PRIVATE nlohmann_json::nlohmann_json)
target_precompile_headers(${PROJECT_NAME} PRIVATE src/pch.h)
if(NFFADVENTURES_DEBUG)
    target_compile_definitions(${PROJECT_NAME} PRIVATE NFFADVENTURES_DEBUG=1)
endif()

# --- Portrait capture plugin ---
add_library(nffa_portrait_core STATIC
    tools/PortraitCapture/src/Crop.cpp
)
target_include_directories(nffa_portrait_core PUBLIC tools/PortraitCapture/src)

add_commonlibsse_plugin(NFFAdventuresPortrait
    NAME "NFFAdventuresPortrait"
    AUTHOR "white"
    USE_ADDRESS_LIBRARY
    SOURCES
        tools/PortraitCapture/src/main.cpp
        tools/PortraitCapture/src/Settings.cpp
        tools/PortraitCapture/src/Input.cpp
        tools/PortraitCapture/src/Capture.cpp
        tools/PortraitCapture/src/Writer.cpp
)
target_include_directories(NFFAdventuresPortrait PRIVATE
    tools/PortraitCapture/src
    "${CMAKE_CURRENT_BINARY_DIR}/generated"
)
target_link_libraries(NFFAdventuresPortrait PRIVATE nffa_portrait_core Microsoft::DirectXTex d3d11 dxgi SimpleIni::SimpleIni)
target_precompile_headers(NFFAdventuresPortrait PRIVATE tools/PortraitCapture/src/pch.h)
target_compile_definitions(NFFAdventuresPortrait PRIVATE NFFA_PORTRAIT=1)

if(BUILD_TESTING)
    add_executable(nffa_tests tests/main.cpp)
    target_include_directories(nffa_tests PRIVATE src)
    add_test(NAME nffa_tests COMMAND nffa_tests)
endif()
