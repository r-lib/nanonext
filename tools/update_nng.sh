#!/bin/bash

# Vendor / refresh the bundled NNG sources and regenerate the build files.
#
# Usage:
#   MBEDTLS_ROOT_DIR=/path/to/mbedtls-3.6 ./tools/update_nng.sh [VERSION]
#                                       refresh src/nng from upstream VERSION
#   MBEDTLS_ROOT_DIR=/path/to/mbedtls-3.6 ./tools/update_nng.sh --verify [VERSION]
#                                       check the committed source lists against
#                                       a fresh cmake "oracle" build (no writes)
#
# The bundled NNG compiles directly into nanonext.so via the per-object rules in
# src/Makevars*. cmake is used here ONLY as the verification oracle for the
# object set (export of compile_commands.json) -- it is not part of the package
# build. This script is the maintenance contract: it derives the authoritative
# tools/nng_*.list source lists from that oracle, applies tools/patch_nng.sh, and
# regenerates the three Makevars via tools/generate_makevars.sh.
#
# The oracle is a library-only, TLS-enabled configure matching the package
# build: Mbed TLS engine, UDP and DTLS transports off, everything else at the
# NNG defaults. NNG 2 refuses a TLS configure without an engine, so a Mbed TLS
# 3.6.x SDK (headers plus the mbedtls, mbedx509 and mbedcrypto libraries, built
# with MBEDTLS_SSL_COOKIE_C) is a maintainer-only prerequisite here. Point
# MBEDTLS_ROOT_DIR at its install prefix when it is not on the default search
# path. Package users never need it: the package build uses the bundled sources.
#
# For offline testing the oracle build dir can be supplied via NNG_ORACLE_DIR
# (must contain compile_commands.json); the upstream clone/cmake steps are then
# skipped.
#
# A POSIX oracle says nothing about Windows. To verify tools/nng_windows.list and
# the Windows defines in src/Makevars.ucrt, also pass NNG_WIN_ORACLE_DIR: the
# build dir of the same cmake configure run for Windows (natively, or with a
# mingw-w64 UCRT cross toolchain), plus NNG_WIN_ORACLE_SRC when its source tree
# is not named nng.

set -e
export LC_ALL=C

# Upstream repo. Override with NNG_REPO=/path/to/local/clone for an offline run.
NNG_REPO="${NNG_REPO:-https://github.com/nanomsg/nng.git}"
# Pinned upstream ref -- update together with the vendored tree. Any git ref
# (tag, branch, or commit) is accepted. This is main at v2.1.0-19 (2.2.0-dev).
NNG_DEFAULT_VERSION="a19fd17815cff1a67761bb4dc36bd317c1627c26"

PKG_ROOT=$(cd "$(dirname "$0")/.." && pwd)
TOOLS="$PKG_ROOT/tools"

VERIFY=0
VERSION=""
for arg in "$@"; do
  case "$arg" in
    --verify) VERIFY=1 ;;
    *) VERSION="$arg" ;;
  esac
done
[ -n "$VERSION" ] || VERSION="$NNG_DEFAULT_VERSION"

# Source paths (relative to nng/src) that nanonext does not bundle: the
# deprecated legacy API, the OpenSSL / wolfSSL engines and the TLS stubs (the
# Mbed TLS engine is always built), the UDP and DTLS transports, every unit
# test, NNG's own CLI tools / test framework, and core/log.c (unreferenced once
# tools/patch_nng.sh stubs the nng/nng.h logging API to no-ops). These are
# removed from the staged tree AND filtered from the derived object lists (and
# from --verify).
PRUNE_RE='^(testing|tools)/|/(openssl|wolfssl)/|^sp/transport/(udp|dtls)/|_test\.c$|^nng_legacy\.c$|^core/log\.c$|^supplemental/tls/tls_stubs\.c$|^supplemental/websocket/stub\.c$'

# Normalise a compile_commands.json into the sorted set of bundled objects in
# $(NNG)/<path>.o form (paths relative to nng/src). Keeps only sources under the
# nng src tree, prunes per PRUNE_RE, emits one object per line.
oracle_objects() {
  base=$(basename "$2")
  grep '"file"' "$1/compile_commands.json" |
    sed -E 's/.*"file"[[:space:]]*:[[:space:]]*"([^"]+)".*/\1/' |
    grep "/$base/src/" |
    sed -E "s#.*/$base/src/##" |
    grep -E '\.c$' |
    grep -vE "$PRUNE_RE" |
    sed -E 's#\.c$#.o#; s#^#\$(NNG)/#' |
    sort -u
}

# Verify a Mbed TLS SDK prefix: matched 3.6.x headers and libraries, including
# the SSL cookie module NNG 2.1's Mbed TLS engine always uses. Prints the
# reason and returns non-zero when the prefix is unusable.
check_mbedtls_sdk() {
  root=$1
  inc="$root/include"
  if [ ! -f "$inc/mbedtls/build_info.h" ] || [ ! -f "$inc/mbedtls/ssl_cookie.h" ]; then
    echo "  $root: no Mbed TLS 3.6 headers (mbedtls/build_info.h, mbedtls/ssl_cookie.h)" >&2
    return 1
  fi
  ver=$(sed -nE 's/^#define[[:space:]]+MBEDTLS_VERSION_STRING[[:space:]]+"([^"]+)".*/\1/p' "$inc/mbedtls/build_info.h")
  case "$ver" in
    3.6.*) ;;
    *) echo "  $root: holds Mbed TLS '$ver', 3.6.x is required" >&2; return 1 ;;
  esac
  libdir=""
  for d in "$root/lib" "$root/lib64"; do
    if ls "$d"/libmbedtls.* "$d"/libmbedx509.* "$d"/libmbedcrypto.* > /dev/null 2>&1; then
      libdir=$d; break
    fi
  done
  if [ -z "$libdir" ]; then
    echo "  $root: the mbedtls, mbedx509 and mbedcrypto libraries were not found" >&2
    return 1
  fi
  probe=$(mktemp -d)
  cat > "$probe/cookie.c" <<'EOF'
#include <mbedtls/build_info.h>
#include <mbedtls/ssl_cookie.h>
#if MBEDTLS_VERSION_MAJOR != 3 || MBEDTLS_VERSION_MINOR != 6
#error "Mbed TLS 3.6 required"
#endif
int main(void) {
  mbedtls_ssl_cookie_ctx ctx;
  mbedtls_ssl_cookie_init(&ctx);
  (void) mbedtls_ssl_cookie_setup;
  mbedtls_ssl_cookie_free(&ctx);
  return 0;
}
EOF
  if ! ${CC:-cc} -I"$inc" "$probe/cookie.c" -L"$libdir" -lmbedtls -lmbedx509 -lmbedcrypto -o "$probe/cookie"; then
    rm -rf "$probe"
    echo "  $root: Mbed TLS $ver lacks a working SSL cookie module (MBEDTLS_SSL_COOKIE_C)" >&2
    return 1
  fi
  rm -rf "$probe"
  echo "Using Mbed TLS $ver SDK at $root" >&2
}

# Select the Mbed TLS SDK prefix: MBEDTLS_ROOT_DIR when set, else the first
# usable standard location.
resolve_mbedtls_root() {
  if [ -n "$MBEDTLS_ROOT_DIR" ]; then
    check_mbedtls_sdk "$MBEDTLS_ROOT_DIR" || {
      echo "Error: MBEDTLS_ROOT_DIR does not hold a usable Mbed TLS 3.6.x SDK." >&2
      exit 1
    }
    MBED_ROOT=$MBEDTLS_ROOT_DIR
    return
  fi
  for r in /usr/local /usr /opt/homebrew/opt/mbedtls@3 /usr/local/opt/mbedtls@3; do
    if check_mbedtls_sdk "$r" 2> /dev/null; then
      MBED_ROOT=$r
      return
    fi
  done
  echo "Error: no Mbed TLS 3.6.x SDK found. The NNG cmake oracle needs one (with" >&2
  echo "MBEDTLS_SSL_COOKIE_C): install it and set MBEDTLS_ROOT_DIR to its prefix." >&2
  exit 1
}

# Build the cmake oracle for a checked-out NNG tree into $2.
build_oracle() {
  src=$1; bld=$2
  CC=`"${R_HOME:-$(R RHOME)}/bin/R" CMD config CC 2>/dev/null || echo cc`
  export CC
  resolve_mbedtls_root
  mbed_args="-DCMAKE_PREFIX_PATH=$MBED_ROOT -DMBEDTLS_ROOT=$MBED_ROOT"
  if [ -d "$MBED_ROOT/lib/cmake/MbedTLS" ]; then
    mbed_args="$mbed_args -DMbedTLS_DIR=$MBED_ROOT/lib/cmake/MbedTLS"
  fi
  if ! cmake -S "$src" -B "$bld" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
        -DCMAKE_BUILD_TYPE=Release -DNNG_TESTS=OFF -DNNG_TOOLS=OFF \
        -DNNG_ENABLE_TLS=ON -DNNG_TLS_ENGINE=mbed \
        -DNNG_TRANSPORT_UDP=OFF -DNNG_TRANSPORT_DTLS=OFF \
        $mbed_args > "$bld.log" 2>&1; then
    cat "$bld.log" >&2
    echo "Error: cmake oracle configure failed." >&2
    exit 1
  fi
  if [ "$MBED_ROOT" != /usr ] && ! grep -q "$MBED_ROOT/include" "$bld/compile_commands.json"; then
    cat "$bld.log" >&2
    echo "Error: the oracle did not use the Mbed TLS headers under $MBED_ROOT/include." >&2
    exit 1
  fi
}

read_list() { grep -v '^#' "$1" | grep -v '^[[:space:]]*$'; }

# The package-relevant -D set of an oracle (from the core/aio.c command). Drops
# library-build defines and those equal to in-source defaults (protocol
# NNG_HAVE_*, thread limits, receive-size default, endianness), plus the
# cmake-only Windows sanity checks and NNG_HAVE_UNIX_SOCKETS, which
# tools/patch_nng.sh derives from <afunix.h> on Windows.
oracle_defines() {
  grep '"command"' "$1/compile_commands.json" | grep '/core/aio\.c' | head -1 |
    tr ' ' '\n' | grep '^-D' |
    grep -vE '^-D(NDEBUG|nng_EXPORTS|NNG_(PRIVATE|SHARED_LIB|HIDDEN_VISIBILITY|RECVMAXSZ_DEFAULT|LITTLE_ENDIAN|BIG_ENDIAN)|NNG_MAX_[A-Z_]+|NNG_HAVE_(BUS0|PAIR0|PAIR1|PUB0|SUB0|REQ0|REP0|PUSH0|PULL0|SURVEYOR0|RESPONDENT0|CONDVAR|SNPRINTF|TIMESPEC_GET|UNIX_SOCKETS))(=|$)' |
    sort -u
}

# List the poller / random-source / Windows variants present in a source tree.
variant_objects() {
  dir=$1; pattern=$2
  for f in "$dir"/$pattern; do
    [ -f "$f" ] || continue
    b=$(basename "$f" .c)
    case "$b" in *_test) continue ;; esac
    printf '$(NNG)/%s/%s.o\n' "${dir##*/src/}" "$b"
  done
}

# Obtain an oracle build dir (clone + cmake, unless NNG_ORACLE_DIR supplied).
WORK=""
NNG_TREE=""
get_oracle_dir() {
  if [ -n "$NNG_ORACLE_DIR" ]; then
    NNG_TREE="${NNG_ORACLE_SRC:?set NNG_ORACLE_SRC to the configured NNG tree}"
    return
  fi
  WORK=$(mktemp -d)
  echo "Cloning NNG ($VERSION) ..." >&2
  git clone --quiet "$NNG_REPO" "$WORK/nng"
  git -C "$WORK/nng" checkout --quiet "$VERSION"
  echo "Configuring cmake oracle ..." >&2
  build_oracle "$WORK/nng" "$WORK/build"
  NNG_ORACLE_DIR="$WORK/build"
  NNG_TREE=$(cd "$WORK/nng" && pwd -P)
}

hdr="# Generated by tools/update_nng.sh -- single source of truth for the build.\n# Object paths use the \$(NNG) make variable. Do not edit by hand.\n"

# Categorise the oracle object set and (re)write tools/nng_*.list. $1 = oracle
# dir, $2 = checked-out NNG tree (for the poller/rand/windows variants).
write_lists() {
  oracle=$1; tree=$2
  objs=$(oracle_objects "$oracle" "$tree")

  common=$(printf '%s\n' "$objs" | grep -v '\$(NNG)/platform/')
  posix=$(printf '%s\n' "$objs" | grep '\$(NNG)/platform/posix/' | grep -vE 'posix_pollq_|posix_rand_')

  printf "$hdr%s\n" "$common" > "$TOOLS/nng_common.list"
  printf "$hdr%s\n" "$posix"  > "$TOOLS/nng_posix.list"
  # Every poller / rand / windows variant in the tree: the POSIX build selects
  # one poller + one rand at configure time; rules exist for all of them.
  { printf "$hdr"; variant_objects "$tree/src/platform/posix" 'posix_pollq_*.c'; } > "$TOOLS/nng_pollers.list"
  { printf "$hdr"; variant_objects "$tree/src/platform/posix" 'posix_rand_*.c'; } > "$TOOLS/nng_rand.list"
  { printf "$hdr"; variant_objects "$tree/src/platform/windows" '*.c'; } > "$TOOLS/nng_windows.list"
}

if [ "$VERIFY" -eq 1 ]; then
  echo "=== Verifying NNG source lists against cmake oracle ($VERSION) ==="
  get_oracle_dir
  objs=$(oracle_objects "$NNG_ORACLE_DIR" "$NNG_TREE")
  always=$( { read_list "$TOOLS/nng_common.list"; read_list "$TOOLS/nng_posix.list"; } | sort -u)
  variants=$( { read_list "$TOOLS/nng_pollers.list"; read_list "$TOOLS/nng_rand.list"; } | sort -u)
  allknown=$(printf '%s\n%s\n' "$always" "$variants" | sort -u)

  rc=0
  # (1) Every object the oracle compiles must have a known rule.
  missing=$(comm -23 <(printf '%s\n' "$objs") <(printf '%s\n' "$allknown"))
  if [ -n "$missing" ]; then
    echo "NEW upstream object(s) not in any tools/nng_*.list (add them):"
    printf '  %s\n' $missing; rc=1
  fi
  # (2) Every always-on object must still be compiled upstream.
  stale=$(comm -23 <(printf '%s\n' "$always") <(printf '%s\n' "$objs"))
  if [ -n "$stale" ]; then
    echo "Object in nng_common/nng_posix no longer compiled upstream (remove it):"
    printf '  %s\n' $stale; rc=1
  fi
  # (3) The variant lists must match the variants present upstream exactly.
  for spec in "pollers:posix:posix_pollq_*.c" "rand:posix:posix_rand_*.c" "windows:windows:*.c"; do
    name=${spec%%:*}; rest=${spec#*:}; plat=${rest%%:*}; pat=${rest#*:}
    want=$(variant_objects "$NNG_TREE/src/platform/$plat" "$pat" | sort -u)
    have=$(read_list "$TOOLS/nng_$name.list" | sort -u)
    if [ "$want" != "$have" ]; then
      echo "tools/nng_$name.list differs from the upstream $plat variants:"
      diff <(printf '%s\n' "$have") <(printf '%s\n' "$want") | sed 's/^/  /'; rc=1
    fi
  done
  # (4) Optional Windows oracle: objects and defines.
  if [ -n "$NNG_WIN_ORACLE_DIR" ]; then
    wobjs=$(oracle_objects "$NNG_WIN_ORACLE_DIR" "${NNG_WIN_ORACLE_SRC:-nng}")
    wlist=$( { read_list "$TOOLS/nng_common.list"; read_list "$TOOLS/nng_windows.list"; } | sort -u)
    if [ "$wobjs" != "$wlist" ]; then
      echo "Windows oracle objects differ from nng_common + nng_windows (< lists, > oracle):"
      diff <(printf '%s\n' "$wlist") <(printf '%s\n' "$wobjs") | sed 's/^/  /'; rc=1
    fi
    wdefs=$(oracle_defines "$NNG_WIN_ORACLE_DIR")
    mdefs=$(sed -nE 's/^NNG_CPPFLAGS = //p' "$PKG_ROOT/src/Makevars.ucrt" | tr ' ' '\n' |
      grep '^-D' | grep -v '^-DNNG_STATIC_LIB$' | sort -u)
    if [ "$wdefs" != "$mdefs" ]; then
      echo "Windows oracle defines differ from src/Makevars.ucrt (< Makevars, > oracle):"
      diff <(printf '%s\n' "$mdefs") <(printf '%s\n' "$wdefs") | sed 's/^/  /'; rc=1
    fi
  fi
  [ -n "$WORK" ] && rm -rf "$WORK"
  [ "$rc" -eq 0 ] && echo "OK: source lists match the oracle." || echo "DRIFT detected."
  exit $rc
fi

# --- Full refresh -----------------------------------------------------------
WORK=$(mktemp -d)
echo "Cloning NNG ($VERSION) ..."
git clone --quiet "$NNG_REPO" "$WORK/nng"
git -C "$WORK/nng" checkout --quiet "$VERSION"
NNG_TREE=$(cd "$WORK/nng" && pwd -P)
echo "Building cmake oracle (for source-list derivation) ..."
build_oracle "$NNG_TREE" "$WORK/build"

echo "Staging sources (stripping cmake / build infrastructure) ..."
STAGE="$WORK/stage"
mkdir -p "$STAGE"
cp -R "$WORK/nng/src" "$STAGE/"
cp -R "$WORK/nng/include" "$STAGE/"
cp "$WORK/nng/LICENSE.txt" "$STAGE/" 2>/dev/null || true
# Strip every cmake / autotools artifact: we compile in place.
find "$STAGE" -name 'CMakeLists.txt' -delete
find "$STAGE" -type d -name cmake -exec rm -rf {} + 2>/dev/null || true
find "$STAGE" \( -name '*.cmake' -o -name '*.cmake.in' \) -delete 2>/dev/null || true
# Drop the sources nanonext does not bundle (mirror of PRUNE_RE).
rm -f  "$STAGE/src/nng_legacy.c" "$STAGE/src/core/log.c"
rm -rf "$STAGE/src/testing" "$STAGE/src/tools"
rm -rf "$STAGE/src/sp/transport/udp" "$STAGE/src/sp/transport/dtls"
rm -rf "$STAGE/src/supplemental/tls/openssl" "$STAGE/src/supplemental/tls/wolfssl"
rm -f  "$STAGE/src/supplemental/tls/tls_stubs.c" "$STAGE/src/supplemental/websocket/stub.c"
find "$STAGE" \( -name '*_test.c' -o -name '*_test.h' \) -delete
# The header-only argument parser serves NNG's CLI tools only.
rm -f "$STAGE/include/nng/args.h"
# Drop stray documentation that rides along in the source tree (README.adoc, ...).
find "$STAGE" \( -name '*.adoc' -o -name '*.md' -o -name 'README*' \) -delete

# Strip non-license comments so the vendored tree carries only the // license
# header. Keeps the sources lean and focuses the diff against a fresh upstream
# checkout on real code.
echo "Stripping non-license comments ..."
find "$STAGE" -type f \( -name '*.c' -o -name '*.h' \) | while IFS= read -r f; do
  perl "$TOOLS/strip_comments.pl" < "$f" > "$f.stripped" && mv "$f.stripped" "$f"
done

echo "Replacing src/nng ..."
rm -rf "$PKG_ROOT/src/nng"
mkdir -p "$PKG_ROOT/src/nng"
cp -R "$STAGE/." "$PKG_ROOT/src/nng/"

echo "Applying patches ..."
"$TOOLS/patch_nng.sh" "$PKG_ROOT/src/nng/src"

echo "Regenerating source lists + Makevars ..."
write_lists "$WORK/build" "$NNG_TREE"
sh "$TOOLS/generate_makevars.sh"

rm -rf "$WORK"
echo "=== NNG update complete ($VERSION) ==="
