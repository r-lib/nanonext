#!/bin/bash

# Vendor / refresh the bundled Mbed TLS sources and regenerate the build files.
#
# Usage:
#   ./tools/update_mbedtls.sh [REF]           refresh src/mbedtls from REF
#   ./tools/update_mbedtls.sh --verify [REF]  check tools/mbedtls.list against a
#                                             fresh cmake "oracle" (no writes)
#
# The bundle is cut from the trimmed Mbed TLS 3.6.5 branch of nanonext's fork
# (365lite: upstream v3.6.5 with PSA crypto, unused curves, programs, tests and
# source comments removed). That branch, not stock upstream, is the source:
# its code edits cannot be replayed as patches. Override with MBEDTLS_REPO for
# an offline run from a local clone.
#
# The bundled Mbed TLS compiles directly into nanonext.so via the per-object
# rules in src/Makevars*. cmake is used here ONLY as the oracle for the object
# set; it is not part of the package build. The package configuration is the
# committed src/mbedtls/include/mbedtls/mbedtls_config.h, carried across every
# refresh and used for the oracle. Generated sources (error.c) are committed in
# the branch; nothing is generated at build or refresh time.
#
# PRUNE lists the branch's sources and headers that nanonext does not bundle.
# Refresh removes them from the staged tree, and tools/mbedtls.list is the
# oracle object set minus PRUNE. --verify requires that result to match
# tools/mbedtls.list exactly and every PRUNE entry to exist in the branch, so
# a new or vanished upstream file fails as drift.
#
# For offline testing the oracle build dir can be supplied via
# MBEDTLS_ORACLE_DIR with its source tree in MBEDTLS_ORACLE_SRC; the clone and
# cmake steps are then skipped.

set -e
export LC_ALL=C

MBEDTLS_REPO="${MBEDTLS_REPO:-https://github.com/shikokuchuo/mbedtls.git}"
# Pinned ref -- update together with the vendored tree. Tip of 365lite.
MBEDTLS_DEFAULT_VERSION="e3ae8cac886dd151ab9051414629d4800c7eb9fc"

PRUNE="
library/block_cipher.c
library/cmac.c
library/hkdf.c
library/net_sockets.c
library/ssl_cache.c
library/ssl_debug_helpers_generated.c
library/ssl_ticket.c
library/timing.c
library/x509write_csr.c
include/mbedtls/cmac.h
include/mbedtls/ssl_cache.h
include/mbedtls/ssl_ticket.h
include/mbedtls/timing.h
"

PKG_ROOT=$(cd "$(dirname "$0")/.." && pwd)
TOOLS="$PKG_ROOT/tools"
CONFIG_REL="include/mbedtls/mbedtls_config.h"

VERIFY=0
VERSION=""
for arg in "$@"; do
  case "$arg" in
    --verify) VERIFY=1 ;;
    *) VERSION="$arg" ;;
  esac
done
[ -n "$VERSION" ] || VERSION="$MBEDTLS_DEFAULT_VERSION"

prune_objects() {
  printf '%s\n' $PRUNE | sed -nE 's#^library/(.*)\.c$#$(MBED)/\1.o#p' | sort -u
}

# Normalise compile_commands.json against the oracle's source root into the
# sorted set of $(MBED)/<file>.o, minus PRUNE.
oracle_objects() {
  root=$(cd "$2" && pwd -P)
  grep '"file"' "$1/compile_commands.json" |
    sed -E 's/.*"file"[[:space:]]*:[[:space:]]*"([^"]+)".*/\1/' |
    grep -F "$root/library/" |
    sed "s#^$root/library/##" |
    grep -E '^[^/]+\.c$' |
    sed -E 's#\.c$#.o#; s#^#$(MBED)/#' |
    sort -u |
    comm -23 - <(prune_objects)
}

fetch_tree() {
  dest=$1
  git init --quiet "$dest"
  git -C "$dest" fetch --quiet --depth 1 "$MBEDTLS_REPO" "$VERSION"
  git -C "$dest" checkout --quiet FETCH_HEAD
}

build_oracle() {
  src=$(cd "$1" && pwd -P); bld=$2
  cp "$PKG_ROOT/src/mbedtls/$CONFIG_REL" "$src/$CONFIG_REL"
  CC=`"${R_HOME:-$(R RHOME)}/bin/R" CMD config CC 2>/dev/null || echo cc`
  export CC
  if ! cmake -S "$src" -B "$bld" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
        -DCMAKE_INSTALL_LIBDIR=lib > "$bld.log" 2>&1; then
    cat "$bld.log" >&2
    echo "Error: cmake oracle configure failed." >&2
    exit 1
  fi
}

read_list() { grep -v '^#' "$1" | grep -v '^[[:space:]]*$'; }

WORK=""
ORACLE=""
TREE=""
get_oracle() {
  if [ -n "$MBEDTLS_ORACLE_DIR" ]; then
    ORACLE=$MBEDTLS_ORACLE_DIR
    TREE="${MBEDTLS_ORACLE_SRC:?set MBEDTLS_ORACLE_SRC to the oracle source tree}"
    return
  fi
  WORK=$(mktemp -d)
  echo "Fetching Mbed TLS ($VERSION) ..." >&2
  fetch_tree "$WORK/mbedtls"
  echo "Configuring cmake oracle ..." >&2
  build_oracle "$WORK/mbedtls" "$WORK/build"
  ORACLE="$WORK/build"
  TREE="$WORK/mbedtls"
}

if [ "$VERIFY" -eq 1 ]; then
  echo "=== Verifying Mbed TLS source list against cmake oracle ($VERSION) ==="
  get_oracle
  objs=$(oracle_objects "$ORACLE" "$TREE")
  known=$(read_list "$TOOLS/mbedtls.list" | sort -u)
  rc=0
  missing=$(comm -23 <(printf '%s\n' "$objs") <(printf '%s\n' "$known"))
  stale=$(comm -13 <(printf '%s\n' "$objs") <(printf '%s\n' "$known"))
  if [ -n "$missing" ]; then echo "Oracle object(s) neither in tools/mbedtls.list nor pruned:"; printf '  %s\n' $missing; rc=1; fi
  if [ -n "$stale" ];   then echo "Object(s) in tools/mbedtls.list not compiled by the oracle:"; printf '  %s\n' $stale; rc=1; fi
  for p in $PRUNE; do
    if [ ! -f "$TREE/$p" ]; then echo "Pruned file absent from the source tree (drop it from PRUNE): $p"; rc=1; fi
  done
  [ -n "$WORK" ] && rm -rf "$WORK"
  [ "$rc" -eq 0 ] && echo "OK: source list matches the oracle." || echo "DRIFT detected."
  exit $rc
fi

# --- Full refresh -----------------------------------------------------------
WORK=$(mktemp -d)
echo "Fetching Mbed TLS ($VERSION) ..."
fetch_tree "$WORK/mbedtls"
echo "Building cmake oracle (for source-list derivation) ..."
build_oracle "$WORK/mbedtls" "$WORK/build"

echo "Staging sources ..."
STAGE="$WORK/stage"
mkdir -p "$STAGE"
cp -R "$WORK/mbedtls/library" "$WORK/mbedtls/include" "$WORK/mbedtls/LICENSE" "$STAGE/"
find "$STAGE" \( -name 'CMakeLists.txt' -o -name '*.cmake' -o -name '*.cmake.in' -o -name '.gitignore' \) -delete
for p in $PRUNE; do
  [ -f "$STAGE/$p" ] || { echo "Error: pruned file absent from the source tree: $p" >&2; exit 1; }
  rm -f "$STAGE/$p"
done
cp "$PKG_ROOT/src/mbedtls/$CONFIG_REL" "$STAGE/$CONFIG_REL"

echo "Replacing src/mbedtls ..."
rm -rf "$PKG_ROOT/src/mbedtls"
mkdir -p "$PKG_ROOT/src/mbedtls"
cp -R "$STAGE/." "$PKG_ROOT/src/mbedtls/"

echo "Applying patches ..."
"$TOOLS/patch_mbedtls.sh" "$PKG_ROOT/src/mbedtls"

echo "Regenerating source list + Makevars ..."
hdr="# Generated by tools/update_mbedtls.sh -- single source of truth for the build.\n# Object paths use the \$(MBED) make variable. Do not edit by hand.\n"
printf "$hdr%s\n" "$(oracle_objects "$WORK/build" "$WORK/mbedtls")" > "$TOOLS/mbedtls.list"
sh "$TOOLS/generate_makevars.sh"

rm -rf "$WORK"
echo "=== Mbed TLS update complete ($VERSION) ==="
