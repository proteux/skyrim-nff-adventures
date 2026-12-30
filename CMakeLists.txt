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

set(_nffa_mutations_json "${CMAKE_CURRENT_SOURCE_DIR}/data/SKSE/Plugins/NFFAdventures/mutations.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_nffa_mutations_json}")
file(READ "${_nffa_mutations_json}" NFFA_MUTATIONS_JSON)
configure_file(src/mutation/EmbeddedMutations.h.in "${CMAKE_CURRENT_BINARY_DIR}/generated/EmbeddedMutations.h" @ONLY)

# Pure logic shared with offline tests (no RE:: / SKSE).
add_library(nffa_core STATIC
    src/portrait/CopyLedger.cpp
    src/portrait/Crop.cpp
    src/portrait/Hdr.cpp
    src/portrait/History.cpp
    src/portrait/PoseConfig.cpp
    src/portrait/PoseScan.cpp
    src/mission/Catalog.cpp
    src/mission/Scoring.cpp
    src/mission/GearLoot.cpp
    src/mission/Rest.cpp
    src/model/Slots.cpp
    src/mutation/Bonds.cpp
    src/mutation/Catalog.cpp
    src/mutation/CatalogData.cpp
    src/mutation/Cures.cpp
    src/mutation/OverlayCatalog.cpp
    src/mutation/HairCatalog.cpp
    src/mutation/Hemomancy.cpp
    src/mutation/Beastblood.cpp
    src/mutation/Roll.cpp
    src/mutation/ScoreMods.cpp
    src/mutation/UserMutations.cpp
    src/stats/Stats.cpp
)
target_include_directories(nffa_core PUBLIC src "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(nffa_core PUBLIC nlohmann_json::nlohmann_json)
target_compile_features(nffa_core PUBLIC cxx_std_23)

add_commonlibsse_plugin(${PROJECT_NAME}
    NAME "NFFAdventures"
    AUTHOR "proteux"
    USE_ADDRESS_LIBRARY
    SOURCES
        src/main.cpp
        src/game/Nff.cpp
        src/game/KeepGear.cpp
        src/game/GearTrace.cpp
        src/game/OutfitKit.cpp
        src/game/Park.cpp
        src/game/Travel.cpp
        src/game/Depart.cpp
        src/game/Vacation.cpp
        src/game/Mood.cpp
        src/game/Rewards.cpp
        src/game/CritLootName.cpp
        src/game/BoardTalk.cpp
        src/game/WantsWord.cpp
        src/game/Papyrus.cpp
        src/game/ActivateSink.cpp
        src/game/TutorialNotify.cpp
        src/game/Task.cpp
        src/game/ScriptCheck.cpp
        src/model/FormRef.cpp
        src/ui/Board.cpp
        src/ui/UiSettings.cpp
        src/mission/Score.cpp
        src/mission/Consumable.cpp
        src/mission/Engine.cpp
        src/mission/Serialize.cpp
        src/mutation/SoftDeps.cpp
        src/mutation/Apply.cpp
        src/mutation/BeastForm.cpp
        src/mutation/ViceApply.cpp
        src/mutation/OverlayApply.cpp
        src/mutation/HairApply.cpp
        src/mutation/HairTintApply.cpp
        src/mutation/FaceTintApply.cpp
        src/mutation/EyesApply.cpp
        src/portrait/Settings.cpp
        src/portrait/Capture.cpp
        src/portrait/Writer.cpp
        src/portrait/Input.cpp
        src/portrait/BodySync.cpp
        src/portrait/BoothUi.cpp
        src/portrait/SmpPhysics.cpp
        src/portrait/Stage.cpp
        src/portrait/Portrait.cpp
        src/portrait/Stem.cpp
)
target_include_directories(${PROJECT_NAME} PRIVATE src include include/magelight "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(${PROJECT_NAME} PRIVATE
    nffa_core
    nlohmann_json::nlohmann_json
    Microsoft::DirectXTex
    d3d11
    dxgi
    SimpleIni::SimpleIni
)
target_precompile_headers(${PROJECT_NAME} PRIVATE src/pch.h)
if(MSVC)
    # Keep this machine's folder names out of the DLL (__FILE__ and the PDB path).
    cmake_path(NATIVE_PATH CMAKE_CURRENT_SOURCE_DIR NFFA_NATIVE_DIR)
    foreach(target nffa_core ${PROJECT_NAME})
        target_compile_options(${target} PRIVATE "/d1trimfile:${NFFA_NATIVE_DIR}")
    endforeach()
    target_link_options(${PROJECT_NAME} PRIVATE "/PDBALTPATH:%_PDB%")
endif()
if(NFFADVENTURES_DEBUG)
    target_compile_definitions(${PROJECT_NAME} PRIVATE NFFADVENTURES_DEBUG=1)
endif()

if(BUILD_TESTING)
    add_executable(nffa_tests tests/main.cpp tests/copies.cpp tests/user_mutations.cpp tests/rest.cpp tests/roster.cpp)
    target_include_directories(nffa_tests PRIVATE src)
    target_link_libraries(nffa_tests PRIVATE nffa_core nlohmann_json::nlohmann_json)
    target_compile_definitions(nffa_tests PRIVATE NFFA_SCORING_JSON="${CMAKE_CURRENT_SOURCE_DIR}/data/SKSE/Plugins/NFFAdventures/scoring.json"
        NFFA_MUTATIONS_FILE="${CMAKE_CURRENT_SOURCE_DIR}/data/SKSE/Plugins/NFFAdventures/mutations.json"
        NFFA_ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/Magelight/NFFAdventures/assets/")
    add_test(NAME nffa_tests COMMAND nffa_tests)
endif()
