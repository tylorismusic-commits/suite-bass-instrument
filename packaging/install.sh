#!/usr/bin/env bash
# Suite Bass — one-command Linux installer
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Installs the CLAP/LV2 plugin into the user's plugin folders and the
# Karoryfer Black And Blue Basses sample library into the documented
# per-user location. The samples are CC0; the original source links are
# printed at the end.
set -euo pipefail

VERSION="0.2.1"
SAMPLES_VERSION="0.2.0"
PLUGIN_URL="https://github.com/tylorismusic-commits/suite-bass-instrument/releases/download/v${VERSION}/suite-bass-${VERSION}-linux-x86_64.tar.gz"
SAMPLES_URL="https://github.com/tylorismusic-commits/suite-bass-instrument/releases/download/v${SAMPLES_VERSION}/Black_And_Blue_Basses_1002.zip"
PLUGIN_SHA256="ae74b892830435e978482318014c8f09c1f76fd42e3350ae27db7fa208efd628"
SAMPLES_SHA256="cf77fc782abf996826fe75cfd948d356968de7c8b967c471c6a433835d2b4f55"

CLAP_DIR="${CLAP_DIR:-$HOME/.clap}"
LV2_DIR="${LV2_DIR:-$HOME/.lv2}"
LIB_ROOT="${SUITE_BASS_LIBRARY:-$HOME/.local/share/suite-bass-instrument/Black_And_Blue_Basses}"

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
DO_PLUGIN=1
DO_SAMPLES=1
FORCE=0

usage() {
  cat <<EOF
Suite Bass ${VERSION} installer

Usage: bash install.sh [options]

Options:
  --plugin-only    Install the CLAP/LV2 plugin, not the samples
  --samples-only   Install the sample library, not the plugin
  --force          Reinstall even if the target already exists
  -h, --help       Show this help

Environment:
  CLAP_DIR                 CLAP folder (default: ~/.clap)
  LV2_DIR                  LV2 folder (default: ~/.lv2)
  SUITE_BASS_LIBRARY       Sample root containing Programs/
                           (default: ~/.local/share/suite-bass-instrument/Black_And_Blue_Basses)

If the plugin archive or sample archive is next to this script, it is used.
Otherwise the installer downloads them from the GitHub release.
The sample download is about 1 GB.

Samples: Black And Blue Basses by Drogomir Smolken / Karoryfer Samples, CC0.
  https://shop.karoryfer.com/pages/free-black-and-blue-basses
  https://github.com/sfzinstruments/karoryfer.black-and-blue-basses
EOF
}

die() {
  printf 'install.sh: %s\n' "$*" >&2
  exit 1
}

say() {
  printf '%s\n' "$*"
}

while [ "$#" -gt 0 ]; do
  case "$1" in
    --plugin-only) DO_SAMPLES=0 ;;
    --samples-only) DO_PLUGIN=0 ;;
    --force) FORCE=1 ;;
    -h|--help) usage; exit 0 ;;
    *) die "unknown option: $1 (try --help)" ;;
  esac
  shift
done

[ "$(uname -s)" = "Linux" ] || die "this package is for Linux"
case "$(uname -m)" in
  x86_64|amd64) ;;
  *) die "this package is for Linux x86_64; detected $(uname -m)" ;;
esac

for cmd in tar sha256sum; do
  command -v "$cmd" >/dev/null 2>&1 || die "missing required command: $cmd"
done
if ! command -v curl >/dev/null 2>&1 && ! command -v wget >/dev/null 2>&1; then
  die "missing downloader: install curl or wget"
fi
if ! command -v unzip >/dev/null 2>&1 && ! command -v python3 >/dev/null 2>&1; then
  die "missing unzip (or python3 for the fallback extractor)"
fi

TMP_DIR="$(mktemp -d "${TMPDIR:-/tmp}/suite-bass-install.XXXXXX")"
cleanup() {
  rm -rf "$TMP_DIR"
}
trap cleanup EXIT

download() {
  local url="$1" dest="$2"
  if command -v curl >/dev/null 2>&1; then
    curl --fail --location --retry 3 --progress-bar --output "$dest" "$url"
  else
    wget --tries=3 --output-document="$dest" "$url"
  fi
}

verify_sha256() {
  local expected="$1" file="$2" actual
  actual="$(sha256sum "$file" | awk '{print $1}')"
  if [ "$actual" != "$expected" ]; then
    die "checksum mismatch for $(basename "$file")
  expected: $expected
  actual:   $actual"
  fi
}

find_local() {
  local candidate
  for candidate in "$@"; do
    if [ -f "$candidate" ]; then
      printf '%s\n' "$candidate"
      return 0
    fi
  done
  return 1
}

extract_zip() {
  local archive="$1" dest="$2"
  mkdir -p "$dest"
  if command -v unzip >/dev/null 2>&1; then
    unzip -q -o "$archive" -d "$dest"
  else
    python3 -m zipfile -e "$archive" "$dest"
  fi
}

if [ "$DO_PLUGIN" -eq 1 ]; then
  plugin_archive="$(find_local \
    "$SCRIPT_DIR/suite-bass-${VERSION}-linux-x86_64.tar.gz" \
    "$SCRIPT_DIR/Suite Bass ${VERSION} Linux.tar.gz" \
    "$SCRIPT_DIR"/*Suite*Bass*.tar.gz 2>/dev/null || true)"
  if [ -n "$plugin_archive" ]; then
    say "Using local plugin archive: $plugin_archive"
  else
    plugin_archive="$TMP_DIR/suite-bass-${VERSION}-linux-x86_64.tar.gz"
    say "Downloading Suite Bass ${VERSION} plugin..."
    download "$PLUGIN_URL" "$plugin_archive"
  fi
  verify_sha256 "$PLUGIN_SHA256" "$plugin_archive"

  mkdir -p "$TMP_DIR/plugin"
  tar -xzf "$plugin_archive" -C "$TMP_DIR/plugin"
  [ -f "$TMP_DIR/plugin/clap/SuiteBass.clap" ] ||
    die "plugin archive does not contain clap/SuiteBass.clap"
  [ -d "$TMP_DIR/plugin/clap/SuiteBass.resources" ] ||
    die "plugin archive does not contain SuiteBass.resources"
  [ -d "$TMP_DIR/plugin/lv2/suite-bass.lv2" ] ||
    die "plugin archive does not contain lv2/suite-bass.lv2"

  mkdir -p "$CLAP_DIR" "$LV2_DIR"
  rm -rf "$CLAP_DIR/SuiteBass.clap" "$CLAP_DIR/SuiteBass.resources"
  rm -rf "$LV2_DIR/suite-bass.lv2"
  cp -R "$TMP_DIR/plugin/clap/SuiteBass.clap" "$CLAP_DIR/"
  cp -R "$TMP_DIR/plugin/clap/SuiteBass.resources" "$CLAP_DIR/"
  cp -R "$TMP_DIR/plugin/lv2/suite-bass.lv2" "$LV2_DIR/"
  say "Installed plugin:"
  say "  $CLAP_DIR/SuiteBass.clap"
  say "  $CLAP_DIR/SuiteBass.resources"
  say "  $LV2_DIR/suite-bass.lv2"
fi

if [ "$DO_SAMPLES" -eq 1 ]; then
  if [ -f "$LIB_ROOT/Programs/03-babyblue_all.sfz" ] && [ "$FORCE" -eq 0 ]; then
    say "Samples already present at $LIB_ROOT; skipping (use --force to reinstall)."
  else
    samples_archive="$(find_local \
      "$SCRIPT_DIR/Black_And_Blue_Basses_1002.zip" \
      "$SCRIPT_DIR"/*Black*Blue*Basses*.zip 2>/dev/null || true)"
    if [ -n "$samples_archive" ]; then
      say "Using local sample archive: $samples_archive"
    else
      samples_archive="$TMP_DIR/Black_And_Blue_Basses_1002.zip"
      say "Downloading the CC0 sample library (about 1 GB)..."
      download "$SAMPLES_URL" "$samples_archive"
    fi
    verify_sha256 "$SAMPLES_SHA256" "$samples_archive"

    say "Extracting samples..."
    extract_zip "$samples_archive" "$TMP_DIR/samples"
    [ -f "$TMP_DIR/samples/Programs/03-babyblue_all.sfz" ] ||
      die "sample archive does not contain Programs/03-babyblue_all.sfz"
    [ -d "$TMP_DIR/samples/Samples" ] ||
      die "sample archive does not contain Samples/"

    mkdir -p "$(dirname "$LIB_ROOT")"
    if [ -e "$LIB_ROOT" ]; then
      cp -a "$TMP_DIR/samples/." "$LIB_ROOT/"
    else
      mv "$TMP_DIR/samples" "$LIB_ROOT"
    fi
    [ -f "$LIB_ROOT/Programs/03-babyblue_all.sfz" ] ||
      die "sample installation did not complete at $LIB_ROOT"
    say "Installed samples:"
    say "  $LIB_ROOT"
  fi
fi

cat <<EOF

Done.

Rescan or restart your CLAP/LV2 host, then load Suite Bass as an instrument.

If you installed the samples to a custom location, make sure the host sees:
  SUITE_BASS_LIBRARY=$LIB_ROOT

Samples: Black And Blue Basses by Drogomir Smolken / Karoryfer Samples, CC0.
  https://shop.karoryfer.com/pages/free-black-and-blue-basses
  https://github.com/sfzinstruments/karoryfer.black-and-blue-basses
Plugin code: GPL-3.0-or-later. SFZ engine: sfizz (BSD-2-Clause).
EOF
