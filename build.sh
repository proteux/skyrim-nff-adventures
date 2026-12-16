#!/usr/bin/env bash
# Build NFF Adventures: SKSE DLL (missions + portraits), Papyrus, ESP, Magelight UI.
# Usage: build.sh [live|package|test|esp|uninstall-live]
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
TARGET="${1:-live}"
if [[ -f "$ROOT/build.local.sh" ]]; then
  # shellcheck source=/dev/null
  source "$ROOT/build.local.sh"
fi
GAME="${SKYRIM_DIR:-/c/Program Files (x86)/Steam/steamapps/common/Skyrim Special Edition}"
DATA="$GAME/Data"
DIST="$ROOT/dist"
if [[ -z "${VCPKG_ROOT:-}" ]] && command -v vcpkg > /dev/null; then
  VCPKG_ROOT="$(dirname "$(command -v vcpkg)")"
fi
export VCPKG_ROOT="${VCPKG_ROOT:-}"

case "$TARGET" in
  uninstall-live)
    rm -f "$DATA/SKSE/Plugins/NFFAdventures.dll" "$DATA/SKSE/Plugins/NFFAdventures.pdb" \
      "$DATA/SKSE/Plugins/NFFAdventures.ini" \
      "$DATA/SKSE/Plugins/NFFAdventuresPortrait.dll" "$DATA/SKSE/Plugins/NFFAdventuresPortrait.pdb" \
      "$DATA/SKSE/Plugins/NFFAdventuresPortrait.ini" \
      "$DATA/NFFAdventures.esp" "$DATA/Seq/NFFAdventures.seq" \
      "$DATA/Scripts/NFFAdventures.pex" "$DATA/Scripts/nffa_"*.pex
    rm -f "$DATA/Scripts/Source/NFFAdventures.psc" "$DATA/Scripts/Source/nffa_"*.psc
    # Keep player portraits/dossiers; only strip shipped views + assets.
    rm -rf "$DATA/Magelight/NFFAdventures/views" "$DATA/Magelight/NFFAdventures/assets"
    rm -f "$DATA/SKSE/Plugins/NFFAdventures/README.md" \
      "$DATA/SKSE/Plugins/NFFAdventures/mutations.json" \
      "$DATA/SKSE/Plugins/NFFAdventures/scoring.json"
    echo "Removed NFF Adventures from $DATA (portraits/dossiers left in place)"
    exit 0
    ;;
  live|package|test|esp) ;;
  *)
    echo "Unknown target '$TARGET'" >&2
    exit 1
    ;;
esac

VERSION="$(tr -d '[:space:]' < "$ROOT/VERSION")"
LIVE_DLL="$DATA/SKSE/Plugins/NFFAdventures.dll"

skyrim_holds_dll() {
  if MSYS_NO_PATHCONV=1 tasklist.exe /FI "IMAGENAME eq SkyrimSE.exe" /NH 2> /dev/null | grep -qi "SkyrimSE.exe"; then
    return 0
  fi
  [[ -f "$LIVE_DLL" ]] && ! (: >> "$LIVE_DLL") 2> /dev/null
}
QUIT_MSG="Skyrim is running and has NFFAdventures.dll locked. Quit Skyrim to desktop, then rerun."

plugin_gen() {
  (
    cd "$ROOT/Tools/PluginGen/PluginGen"
    export MSYS_NO_PATHCONV=1
    dotnet run -c Release -- "$@"
  )
}
build_esp() {
  mkdir -p "$DIST/Seq"
  plugin_gen "$(cygpath -w "$DIST/NFFAdventures.esp")"
}
# $1: --scrub-pex or --check-pex, $2: folder
pex_headers() {
  local files=()
  for file in "$2"/*.pex; do
    files+=("$(cygpath -w "$file")")
  done
  plugin_gen "$1" "${files[@]}"
}

if [[ "$TARGET" == "esp" ]]; then
  build_esp
  exit 0
fi

if [[ "$TARGET" == "live" ]] && skyrim_holds_dll; then
  echo "$QUIT_MSG" >&2
  exit 2
fi

if [[ ! -x "$VCPKG_ROOT/vcpkg.exe" ]]; then
  echo "vcpkg not found. Set VCPKG_ROOT in build.local.sh" >&2
  exit 1
fi

tool_dir() { dirname "$(cygpath -u "$("$VCPKG_ROOT/vcpkg.exe" fetch "$1" 2>/dev/null | tail -1)")"; }
command -v cmake > /dev/null || PATH="$(tool_dir cmake):$PATH"
command -v ninja > /dev/null || PATH="$(tool_dir ninja):$PATH"
export PATH

export MSYS_NO_PATHCONV=1
MSVC="$ROOT/tools/msvc.cmd"
cd "$ROOT"
# Release zips never get debug logging or the board's Debug commands. Other targets follow the preset,
# which sets the value again on every configure.
DEBUG_ARGS=()
if [[ "$TARGET" == "package" ]]; then
  DEBUG_ARGS=(-DNFFADVENTURES_DEBUG=OFF)
fi
"$MSVC" cmake --preset release "${DEBUG_ARGS[@]}"
"$MSVC" cmake --build --preset release
"$MSVC" ctest --preset release --output-on-failure
unset MSYS_NO_PATHCONV

if [[ "$TARGET" == "test" ]]; then
  echo "Built and tested $VERSION"
  exit 0
fi

BUILD="$ROOT/build/release"
rm -rf "$DIST"
mkdir -p "$DIST/SKSE/Plugins" "$DIST/Scripts/Source" "$DIST/Seq" \
  "$DIST/Magelight/NFFAdventures/views/board" \
  "$DIST/Magelight/NFFAdventures/views/booth" \
  "$DIST/Magelight/NFFAdventures/portraits" \
  "$DIST/Magelight/NFFAdventures/dossiers" \
  "$DIST/Magelight/NFFAdventures/assets"

cp -f "$BUILD/NFFAdventures.dll" "$DIST/SKSE/Plugins/"
cp -f "$BUILD/NFFAdventures.pdb" "$DIST/SKSE/Plugins/" 2>/dev/null || true
# Only seed INI when absent in the live tree (deploy_tree); always put a copy in dist for packaging.
cp -f "$ROOT/data/SKSE/Plugins/NFFAdventures.ini" "$DIST/SKSE/Plugins/"
cp -f "$ROOT/data/SKSE/Plugins/skee64_custom.ini" "$DIST/SKSE/Plugins/"
mkdir -p "$DIST/SKSE/Plugins/NFFAdventures"
cp -f "$ROOT/data/SKSE/Plugins/NFFAdventures/mutations.json" "$DIST/SKSE/Plugins/NFFAdventures/"
cp -f "$ROOT/data/SKSE/Plugins/NFFAdventures/scoring.json" "$DIST/SKSE/Plugins/NFFAdventures/"
cp -a "$ROOT/data/Magelight/NFFAdventures/views/board/." "$DIST/Magelight/NFFAdventures/views/board/"
cp -f "$ROOT/data/Magelight/NFFAdventures/views/booth/"*.html "$DIST/Magelight/NFFAdventures/views/booth/"
# Magelight art pack + prompt archive + local fonts
if [[ -d "$ROOT/data/Magelight/NFFAdventures/assets" ]]; then
  cp -a "$ROOT/data/Magelight/NFFAdventures/assets/." "$DIST/Magelight/NFFAdventures/assets/"
fi
touch "$DIST/Magelight/NFFAdventures/portraits/.gitkeep"
touch "$DIST/Magelight/NFFAdventures/dossiers/.gitkeep"

# FaceGen: copy Training Dummy female head onto Sera (FormID 00000820).
# Skip any nif that embeds HDT-SMP physics (e.g. Fontana Di Trevi hair) — Faster HDT-SMP
# AVs in SkinnedMeshBody::internalUpdate when those FaceGen heads load.
FACE_SRC_GEOM="$ROOT/../skyrim-training-dummy/Data/meshes/actors/character/FaceGenData/FaceGeom/PTX_TrainingDummy.esp/00000802.nif"
FACE_SRC_TINT="$ROOT/../skyrim-training-dummy/Data/textures/actors/character/FaceGenData/FaceTint/PTX_TrainingDummy.esp/00000802.dds"
# Prefer repo-staged copies under data/ when present (new FormID 820, or legacy 800 rename).
[[ -f "$ROOT/data/meshes/actors/character/FaceGenData/FaceGeom/NFFAdventures.esp/00000820.nif" ]] \
  && FACE_SRC_GEOM="$ROOT/data/meshes/actors/character/FaceGenData/FaceGeom/NFFAdventures.esp/00000820.nif"
[[ -f "$ROOT/data/textures/actors/character/FaceGenData/FaceTint/NFFAdventures.esp/00000820.dds" ]] \
  && FACE_SRC_TINT="$ROOT/data/textures/actors/character/FaceGenData/FaceTint/NFFAdventures.esp/00000820.dds"
FACE_DST_GEOM="$DIST/meshes/actors/character/FaceGenData/FaceGeom/NFFAdventures.esp"
FACE_DST_TINT="$DIST/textures/actors/character/FaceGenData/FaceTint/NFFAdventures.esp"
facegen_has_smp() {
  # Binary scan: RaceMenu FaceGen that baked SMP hair includes these markers.
  grep -a -q -E 'hdtSSEPhysics|SMP_Fontana' "$1" 2>/dev/null
}
if [[ -f "$FACE_SRC_GEOM" && -f "$FACE_SRC_TINT" ]]; then
  if facegen_has_smp "$FACE_SRC_GEOM"; then
    echo "Skipping FaceGen (embeds HDT-SMP physics) — Sera will use EncBandit head" >&2
    rm -rf "$FACE_DST_GEOM" "$FACE_DST_TINT"
  else
    mkdir -p "$FACE_DST_GEOM" "$FACE_DST_TINT"
    cp -f "$FACE_SRC_GEOM" "$FACE_DST_GEOM/00000820.nif"
    cp -f "$FACE_SRC_TINT" "$FACE_DST_TINT/00000820.dds"
    echo "Copied FaceGen -> NFFAdventures 00000820"
  fi
else
  echo "Warning: Training Dummy FaceGen not found — Sera will use EncBandit head" >&2
fi

# NFFA wash overlay DDS (FelTouched etc.)
WASH_SRC="$ROOT/data/textures/actors/character/overlays/NFFA"
if [[ -d "$WASH_SRC" ]]; then
  mkdir -p "$DIST/textures/actors/character/overlays/NFFA"
  cp -a "$WASH_SRC/." "$DIST/textures/actors/character/overlays/NFFA/"
fi

build_esp

COMPILER="$(cygpath -w "${PAPYRUS_COMPILER:-$DATA/Nemesis_Engine/Papyrus Compiler/PapyrusCompiler.exe}")"
FLAGS=""
for flg in "$DATA/Source/Scripts/TESV_Papyrus_Flags.flg" "$DATA/Scripts/Source/TESV_Papyrus_Flags.flg"; do
  if [[ -f "$flg" ]]; then
    FLAGS="$(cygpath -w "$flg")"
    break
  fi
done
if [[ -z "$FLAGS" ]]; then
  echo "TESV_Papyrus_Flags.flg not found" >&2
  exit 1
fi

INC="$(cygpath -w "$ROOT/Scripts/Source");$(cygpath -w "$ROOT/Scripts/CompileStubs")"
OUT="$(cygpath -w "$DIST/Scripts")"
SCRIPTS=(NFFAdventures nffa_OverlayUtil nffa_HairUtil nffa_EyesUtil nffa_DepartUtil nffa_SweatUtil nffa_MainQuest nffa_TrackSera nffa_TalkFollowers nffa_TrackFollowers nffa_TalkRevealFragment nffa_OpenEffect nffa_PortraitEffect nffa_GuildContact nffa_OpenBoardFragment nffa_OpenHaulFragment nffa_SellHaulFragment nffa_IntroFragment nffa_SkipFragment nffa_PlayerAlias)
export MSYS_NO_PATHCONV=1
for script in "${SCRIPTS[@]}"; do
  "$COMPILER" "$script.psc" -f="$FLAGS" -i="$INC" -o="$OUT" -op
done
unset MSYS_NO_PATHCONV

mkdir -p "$DIST/Scripts/Source"
for script in "${SCRIPTS[@]}"; do
  if [[ ! -f "$DIST/Scripts/$script.pex" ]]; then
    echo "Missing $script.pex" >&2
    exit 1
  fi
  cp -f "$ROOT/Scripts/Source/$script.psc" "$DIST/Scripts/Source/"
done

# PapyrusCompiler writes the Windows username and PC name into every .pex.
pex_headers --scrub-pex "$DIST/Scripts"

# Never ship CompileStubs .pex (compile-only).
if compgen -G "$DIST/Scripts/StorageUtil.pex" > /dev/null || \
   compgen -G "$DIST/Scripts/SKI_ConfigBase.pex" > /dev/null || \
   compgen -G "$DIST/Scripts/WICourierScript.pex" > /dev/null || \
   compgen -G "$DIST/Scripts/PO3_SKSEFunctions.pex" > /dev/null || \
   compgen -G "$DIST/Scripts/ndnd_*.pex" > /dev/null; then
  echo "Refusing to ship stub .pex files in dist/Scripts" >&2
  exit 1
fi

deploy_tree() {
  local dest="$1"
  mkdir -p "$dest/SKSE/Plugins" "$dest/Seq" "$dest/Scripts/Source" \
    "$dest/Magelight/NFFAdventures/views/board" \
    "$dest/Magelight/NFFAdventures/views/booth" \
    "$dest/Magelight/NFFAdventures/portraits" \
    "$dest/Magelight/NFFAdventures/dossiers" \
    "$dest/Magelight/NFFAdventures/assets"
  cp -f "$DIST/SKSE/Plugins/NFFAdventures.dll" "$dest/SKSE/Plugins/"
  # PDB stays in dist for local debugging; not copied into package zips.
  if [[ "$TARGET" == "live" ]]; then
    cp -f "$DIST/SKSE/Plugins/NFFAdventures.pdb" "$dest/SKSE/Plugins/" 2>/dev/null || true
  fi
  if [[ ! -f "$dest/SKSE/Plugins/NFFAdventures.ini" ]]; then
    cp -f "$DIST/SKSE/Plugins/NFFAdventures.ini" "$dest/SKSE/Plugins/"
  fi
  # Always overwrite — raises overlay slots + keeps MTF's bPlayerOnly=0 when we win the conflict.
  cp -f "$DIST/SKSE/Plugins/skee64_custom.ini" "$dest/SKSE/Plugins/"
  mkdir -p "$dest/SKSE/Plugins/NFFAdventures"
  cp -f "$ROOT/README.md" "$dest/SKSE/Plugins/NFFAdventures/README.md"
  cp -f "$DIST/SKSE/Plugins/NFFAdventures/mutations.json" "$dest/SKSE/Plugins/NFFAdventures/"
  cp -f "$DIST/SKSE/Plugins/NFFAdventures/scoring.json" "$dest/SKSE/Plugins/NFFAdventures/"
  # Drop legacy split portrait plugin if present
  rm -f "$dest/SKSE/Plugins/NFFAdventuresPortrait.dll" "$dest/SKSE/Plugins/NFFAdventuresPortrait.pdb" \
    "$dest/SKSE/Plugins/NFFAdventuresPortrait.ini"
  cp -f "$DIST/NFFAdventures.esp" "$dest/"
  cp -f "$DIST/Seq/NFFAdventures.seq" "$dest/Seq/"
  cp -f "$DIST/Scripts/"*.pex "$dest/Scripts/"
  cp -f "$DIST/Scripts/Source/"*.psc "$dest/Scripts/Source/"
  # Clear css/js first so files renamed or removed here do not linger in the game folder.
  rm -rf "$dest/Magelight/NFFAdventures/views/board/css" "$dest/Magelight/NFFAdventures/views/board/js"
  cp -a "$DIST/Magelight/NFFAdventures/views/board/." "$dest/Magelight/NFFAdventures/views/board/"
  cp -f "$DIST/Magelight/NFFAdventures/views/booth/"*.html "$dest/Magelight/NFFAdventures/views/booth/"
  rm -f "$dest/Magelight/NFFAdventures/views/booth/guides.html"  # obsolete free-cam overlay
  if [[ -d "$DIST/Magelight/NFFAdventures/assets" ]]; then
    cp -a "$DIST/Magelight/NFFAdventures/assets/." "$dest/Magelight/NFFAdventures/assets/"
  fi
  mkdir -p "$dest/Magelight/NFFAdventures/portraits" "$dest/Magelight/NFFAdventures/dossiers"
  if [[ -d "$DIST/meshes" ]]; then
    mkdir -p "$dest/meshes"
    cp -a "$DIST/meshes/." "$dest/meshes/"
  else
    # Drop a previously installed SMP-laden Sera FaceGen if this build skipped it.
    rm -rf "$dest/meshes/actors/character/FaceGenData/FaceGeom/NFFAdventures.esp"
  fi
  if [[ -d "$DIST/textures" ]]; then
    mkdir -p "$dest/textures"
    cp -a "$DIST/textures/." "$dest/textures/"
  else
    rm -rf "$dest/textures/actors/character/FaceGenData/FaceTint/NFFAdventures.esp"
  fi
}

third_party_notices() {
  local share="$BUILD/vcpkg_installed/x64-windows-skse/share"
  echo "NFF Adventures includes code from the projects below. NFF Adventures itself is under the GPL-3.0 (LICENSE.txt)."
  echo
  echo "OBody NG API header: GPL-3.0, https://github.com/Aietos/OBody-NG"
  echo "Cinzel and Source Sans 3 fonts: SIL Open Font License 1.1, in Magelight/NFFAdventures/assets/fonts"
  printf '\n\n==== Magelight UI API headers ====\n\n'
  cat "$ROOT/include/magelight/LICENSE.txt"
  local lib
  for lib in commonlibsse-ng directxmath directxtex directxtk fmt nlohmann-json rapidcsv SimpleIni spdlog toml11 xbyak; do
    if [[ ! -f "$share/$lib/copyright" ]]; then
      echo "No licence text found for $lib" >&2
      return 1
    fi
    printf '\n\n==== %s ====\n\n' "$lib"
    if [[ "$lib" == "commonlibsse-ng" ]]; then
      echo "GPL-3.0-or-later with a Modding Exception, https://github.com/alandtse/CommonLibSSE-NG"
      echo "The GPL-3.0 text is in LICENSE.txt."
    else
      cat "$share/$lib/copyright"
    fi
  done
}

case "$TARGET" in
  live)
    if ! deploy_tree "$DATA"; then
      echo "$QUIT_MSG" >&2
      exit 2
    fi
    echo "Copied $VERSION into $DATA — restart Skyrim"
    ;;
  package)
    PACKAGE="$DIST/package"
    ZIP="$DIST/NFFAdventures-$VERSION.zip"
    rm -rf "$PACKAGE" "$ZIP"
    deploy_tree "$PACKAGE"
    cp -f "$ROOT/LICENSE" "$PACKAGE/SKSE/Plugins/NFFAdventures/LICENSE.txt"
    third_party_notices > "$PACKAGE/SKSE/Plugins/NFFAdventures/THIRD_PARTY_NOTICES.txt"
    # This message is only compiled in when debug is off.
    if ! grep -aq "Debug commands disabled" "$PACKAGE/SKSE/Plugins/NFFAdventures.dll"; then
      echo "Package has a debug DLL" >&2
      exit 1
    fi
    pex_headers --check-pex "$PACKAGE/Scripts"
    TAR_ARGS=(SKSE Scripts Seq Magelight NFFAdventures.esp)
    [[ -d "$PACKAGE/meshes" ]] && TAR_ARGS+=(meshes)
    [[ -d "$PACKAGE/textures" ]] && TAR_ARGS+=(textures)
    "$(cygpath -u "$SYSTEMROOT")/System32/tar.exe" -a -cf "$(cygpath -w "$ZIP")" -C "$(cygpath -w "$PACKAGE")" \
      "${TAR_ARGS[@]}"
    echo "Packaged $ZIP"
    ;;
esac
