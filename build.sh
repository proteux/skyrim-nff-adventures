#!/usr/bin/env bash
# Build NFF Adventures: SKSE DLL (missions + portraits), Papyrus, ESP, Magelight UI.
# Usage: build.sh [live|package|test|esp|sera-face|uninstall-live]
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
# Sera's FaceGen (CK export staged in data/, see make sera-face).
FACE_REL_GEOM="meshes/actors/character/FaceGenData/FaceGeom/NFFAdventures.esp"
FACE_REL_TINT="textures/actors/character/FaceGenData/FaceTint/NFFAdventures.esp"
FACE_HASH_STAGED="$ROOT/data/$FACE_REL_GEOM/00000820.facehash"
FACE_HASH_ESP="$DIST/NFFAdventures.sera-face.hash"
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
    rm -rf "$DATA/$FACE_REL_GEOM" "$DATA/$FACE_REL_TINT" "$DATA/meshes/NFFAdventures" "$DATA/textures/NFFAdv_Sera"
    rm -f "$DATA/Scripts/Source/NFFAdventures.psc" "$DATA/Scripts/Source/nffa_"*.psc
    # Keep player portraits/dossiers; only strip shipped views + assets.
    rm -rf "$DATA/Magelight/NFFAdventures/views" "$DATA/Magelight/NFFAdventures/assets"
    rm -f "$DATA/SKSE/Plugins/NFFAdventures/README.md" \
      "$DATA/SKSE/Plugins/NFFAdventures/mutations.json" \
      "$DATA/SKSE/Plugins/NFFAdventures/scoring.json"
    # Other mods keep their packs in this folder: only our own two files go.
    rm -f "$DATA/SKSE/Plugins/NFFAdventures/mutations/README.md" \
      "$DATA/SKSE/Plugins/NFFAdventures/mutations/mutation-pack.schema.json"
    echo "Removed NFF Adventures from $DATA (portraits/dossiers left in place)"
    exit 0
    ;;
  live|package|test|esp|sera-face) ;;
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

# Files in Data may be Vortex hardlinks: replace the link, or the copy would also rewrite Vortex's own file.
cp() { command cp --remove-destination "$@"; }

if [[ "$TARGET" == "esp" ]]; then
  build_esp
  exit 0
fi

# After a CK export (Ctrl+F4 on nffa_StarterNpc): stage Sera's FaceGen in data/ with the hash of
# the face it was exported from, so builds ship it only while it still matches.
if [[ "$TARGET" == "sera-face" ]]; then
  build_esp
  for rel in "$FACE_REL_GEOM/00000820.nif" "$FACE_REL_TINT/00000820.dds"; do
    if [[ ! -f "$DATA/$rel" ]]; then
      echo "No CK export at $DATA/$rel" >&2
      exit 1
    fi
  done
  if [[ "$DATA/$FACE_REL_GEOM/00000820.nif" -ot "$DATA/NFFAdventures.esp" ]]; then
    echo "The FaceGen in Data is older than the installed ESP: make live, export again, then rerun" >&2
    exit 1
  fi
  if ! cmp -s "$DATA/NFFAdventures.esp" "$DIST/NFFAdventures.esp"; then
    echo "Installed NFFAdventures.esp differs from this build: make live, export again, then rerun" >&2
    exit 1
  fi
  mkdir -p "$ROOT/data/$FACE_REL_GEOM" "$ROOT/data/$FACE_REL_TINT"
  cp -f "$DATA/$FACE_REL_GEOM/00000820.nif" "$ROOT/data/$FACE_REL_GEOM/"
  cp -f "$DATA/$FACE_REL_TINT/00000820.dds" "$ROOT/data/$FACE_REL_TINT/"
  cp -f "$FACE_HASH_ESP" "$FACE_HASH_STAGED"
  echo "Staged Sera FaceGen (face $(cat "$FACE_HASH_STAGED")) — commit data/$FACE_REL_GEOM and data/$FACE_REL_TINT"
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
# Release zips never get debug logging or the board's Debug commands; live builds always do.
# Other targets follow the preset, which sets the value again on every configure.
DEBUG_ARGS=()
if [[ "$TARGET" == "package" ]]; then
  DEBUG_ARGS=(-DNFFADVENTURES_DEBUG=OFF)
elif [[ "$TARGET" == "live" ]]; then
  DEBUG_ARGS=(-DNFFADVENTURES_DEBUG=ON)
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

# Sera's hair: KS Hairdo's Fontana Di Trevi under our own paths (her FaceGen is exported with it).
mkdir -p "$DIST/meshes/NFFAdventures" "$DIST/textures/NFFAdv_Sera"
cp -a "$ROOT/data/meshes/NFFAdventures/." "$DIST/meshes/NFFAdventures/"
cp -a "$ROOT/data/textures/NFFAdv_Sera/." "$DIST/textures/NFFAdv_Sera/"

# NFFA wash overlay DDS (FelTouched etc.)
WASH_SRC="$ROOT/data/textures/actors/character/overlays/NFFA"
if [[ -d "$WASH_SRC" ]]; then
  mkdir -p "$DIST/textures/actors/character/overlays/NFFA"
  cp -a "$WASH_SRC/." "$DIST/textures/actors/character/overlays/NFFA/"
fi

build_esp

# FaceGen: Sera's CK export, staged in data/ by `make sera-face`. It ships only while its hash
# matches the face PluginGen just wrote; a stale FaceGen gives her the dark-face bug, so without
# a match the game builds her face at runtime instead.
rm -rf "$DIST/$FACE_REL_GEOM" "$DIST/$FACE_REL_TINT"
if [[ ! -f "$ROOT/data/$FACE_REL_GEOM/00000820.nif" || ! -f "$ROOT/data/$FACE_REL_TINT/00000820.dds" ]]; then
  echo "Sera FaceGen not staged: her face is built at runtime (export it, then make sera-face)" >&2
elif ! cmp -s "$FACE_HASH_STAGED" "$FACE_HASH_ESP"; then
  echo "WARNING: Sera's staged FaceGen is stale (her face changed in PluginGen) and is NOT shipped." >&2
  echo "         Export her FaceGen again in the CK, then make sera-face." >&2
else
  mkdir -p "$DIST/$FACE_REL_GEOM" "$DIST/$FACE_REL_TINT"
  cp -f "$ROOT/data/$FACE_REL_GEOM/00000820.nif" "$DIST/$FACE_REL_GEOM/"
  cp -f "$ROOT/data/$FACE_REL_TINT/00000820.dds" "$DIST/$FACE_REL_TINT/"
  echo "Copied Sera FaceGen 00000820"
fi

# The Creation Kit's compiler sits in the game folder, so it doesn't depend on which mod manager profile is deployed.
COMPILER="${PAPYRUS_COMPILER:-}"
if [[ -z "$COMPILER" ]]; then
  for candidate in "$GAME/Papyrus Compiler/PapyrusCompiler.exe" "$DATA/Nemesis_Engine/Papyrus Compiler/PapyrusCompiler.exe"; do
    if [[ -f "$candidate" ]]; then
      COMPILER="$candidate"
      break
    fi
  done
fi
if [[ -z "$COMPILER" || ! -f "$COMPILER" ]]; then
  echo "PapyrusCompiler.exe not found: install the Creation Kit, or set PAPYRUS_COMPILER" >&2
  exit 1
fi
COMPILER="$(cygpath -w "$COMPILER")"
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
SCRIPTS=(NFFAdventures nffa_Mutations nffa_OverlayUtil nffa_HairUtil nffa_EyesUtil nffa_DepartUtil nffa_SweatUtil nffa_MainQuest nffa_TrackSera nffa_TalkFollowers nffa_TrackFollowers nffa_TalkRevealFragment nffa_OpenEffect nffa_PortraitEffect nffa_GuildContact nffa_OpenBoardFragment nffa_OpenHaulFragment nffa_SellHaulFragment nffa_IntroFragment nffa_SkipFragment nffa_PlayerAlias)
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
  # Mutation packs from other mods live here too, so never clear it.
  mkdir -p "$dest/SKSE/Plugins/NFFAdventures/mutations"
  cp -f "$ROOT/doc/MUTATION-PACKS.md" "$dest/SKSE/Plugins/NFFAdventures/mutations/README.md"
  cp -f "$ROOT/data/SKSE/Plugins/NFFAdventures/mutations/mutation-pack.schema.json" \
    "$dest/SKSE/Plugins/NFFAdventures/mutations/"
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
  # Drop Sera's installed FaceGen first: this build may ship none (not staged, or stale).
  rm -rf "$dest/$FACE_REL_GEOM" "$dest/$FACE_REL_TINT"
  if [[ -d "$DIST/meshes" ]]; then
    mkdir -p "$dest/meshes"
    cp -a "$DIST/meshes/." "$dest/meshes/"
  fi
  if [[ -d "$DIST/textures" ]]; then
    mkdir -p "$dest/textures"
    cp -a "$DIST/textures/." "$dest/textures/"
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
