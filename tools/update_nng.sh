#!/bin/bash

# Vendor / refresh the bundled NNG sources and regenerate the build files.
#
# Usage:
#   OPENSSL_ROOT_DIR=/path/to/openssl ./tools/update_nng.sh [VERSION]
#                                       refresh src/nng from upstream VERSION
#   OPENSSL_ROOT_DIR=/path/to/openssl ./tools/update_nng.sh --verify [VERSION]
#                                       check the committed sources, lists,
#                                       defines and Makevars template against
#                                       a fresh refresh (no writes)
#
# The bundled NNG compiles directly into nanonext.so via the per-object rules in
# src/Makevars. cmake is used here ONLY as the verification oracle for the
# object and define sets (export of compile_commands.json) -- it is not part of
# the package build. This script is the maintenance contract: it derives the
# authoritative tools/nng_*.list source lists from the oracles, applies
# tools/patch_nng.sh, and regenerates src/Makevars.in via
# tools/generate_makevars.sh.
#
# There are two library-only oracles, matching the two package builds: the
# OpenSSL TLS engine, and TLS disabled. Both have the UDP and DTLS transports
# off and everything else at the NNG defaults. The first needs an OpenSSL >= 3.5
# SDK: point OPENSSL_ROOT_DIR at its install prefix when it is not in a standard
# location.
#
# For offline testing the oracle build dirs can be supplied via NNG_ORACLE_DIR
# (OpenSSL), NNG_NOTLS_ORACLE_DIR and NNG_ORACLE_SRC (the configured NNG tree);
# the upstream clone/cmake steps are then skipped.
#
# A POSIX oracle says nothing about Windows. To verify tools/nng_windows.list and
# the Windows defines in configure, also pass NNG_WIN_ORACLE_DIR and
# NNG_WIN_NOTLS_ORACLE_DIR: the build dirs of the same two cmake configures run
# for Windows (natively, or with a mingw-w64 UCRT cross toolchain), plus
# NNG_WIN_ORACLE_SRC when their source tree is not named nng.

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

die() { echo "Error: $*" >&2; exit 1; }

# Source paths (relative to nng/src) that nanonext does not bundle: the
# deprecated legacy API, the Mbed TLS / wolfSSL engines, the UDP and DTLS
# transports, every unit test, NNG's own CLI tools / test framework, and
# core/log.c (unreferenced once tools/patch_nng.sh stubs the nng/nng.h logging
# API to no-ops). These are removed from the staged tree AND filtered from the
# derived object lists.
PRUNE_RE='^(testing|tools)/|/(mbedtls|wolfssl)/|^sp/transport/(udp|dtls)/|_test\.c$|^nng_legacy\.c$|^core/log\.c$|^supplemental/websocket/stub\.c$'

# The TLS-dependent objects of each variant. The oracles must differ by exactly
# these: one engine, or the stubs.
TLS_OBJECTS='$(NNG)/sp/transport/tls/tls.o
$(NNG)/supplemental/tls/openssl/openssl.o
$(NNG)/supplemental/tls/tls_common.o
$(NNG)/supplemental/tls/tls_dialer.o
$(NNG)/supplemental/tls/tls_listener.o
$(NNG)/supplemental/tls/tls_stream.o'
NOTLS_OBJECTS='$(NNG)/supplemental/tls/tls_stubs.o'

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

# Print the version of the OpenSSL SDK at a prefix; fail unless it is >= 3.5
# with libraries.
openssl_sdk_version() {
  hdr="$1/include/openssl/opensslv.h"
  [ -f "$hdr" ] || return 1
  ls "$1"/lib*/libssl.* "$1"/lib/*/libssl.* > /dev/null 2>&1 || return 1
  ver=$(sed -nE 's/^#[[:space:]]*define[[:space:]]+OPENSSL_VERSION_(MAJOR|MINOR)[[:space:]]+([0-9]+).*/\2/p' "$hdr" | paste -sd. -)
  case "$ver" in
    3.[5-9]|3.[1-9][0-9]*|[4-9].*|[1-9][0-9]*.*) echo "$ver" ;;
    *) return 1 ;;
  esac
}

# Select the OpenSSL SDK prefix: OPENSSL_ROOT_DIR when set, else the first
# usable standard location.
resolve_openssl_root() {
  for r in ${OPENSSL_ROOT_DIR:-/opt/homebrew/opt/openssl /usr/local/opt/openssl /usr/local /usr}; do
    if ver=$(openssl_sdk_version "$r"); then
      SSL_ROOT=$r
      echo "Using OpenSSL $ver SDK at $r" >&2
      return
    fi
  done
  die "no OpenSSL >= 3.5 SDK found; install one and set OPENSSL_ROOT_DIR to its prefix."
}

# Build the cmake oracles for a checked-out NNG tree into $2 (OpenSSL) and $3
# (no TLS).
build_oracles() {
  src=$1
  CC=$("${R_HOME:-$(R RHOME)}/bin/R" CMD config CC 2>/dev/null || echo cc)
  export CC
  resolve_openssl_root
  build_oracle "$src" "$2" -DNNG_ENABLE_TLS=ON -DNNG_TLS_ENGINE=openssl -DOPENSSL_ROOT_DIR="$SSL_ROOT"
  build_oracle "$src" "$3" -DNNG_ENABLE_TLS=OFF
  if [ "$SSL_ROOT" != /usr ] && ! grep -q "$SSL_ROOT/include" "$2/compile_commands.json"; then
    die "the oracle did not use the OpenSSL headers under $SSL_ROOT/include."
  fi
}

build_oracle() {
  bld=$2
  if ! cmake -S "$1" -B "$bld" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
        -DCMAKE_BUILD_TYPE=Release -DNNG_TESTS=OFF -DNNG_TOOLS=OFF \
        -DNNG_TRANSPORT_UDP=OFF -DNNG_TRANSPORT_DTLS=OFF \
        "${@:3}" > "$bld.log" 2>&1; then
    cat "$bld.log" >&2
    die "cmake oracle configure failed."
  fi
}

read_list() { grep -v '^#' "$1" | grep -v '^[[:space:]]*$'; }

# The package-relevant -D set of an oracle (from the core/aio.c command). Drops
# library-build defines and those equal to in-source defaults (protocol
# NNG_HAVE_*, thread limits, receive-size default, endianness), the cmake-only
# Windows sanity checks, NNG_HAVE_UNIX_SOCKETS, which tools/patch_nng.sh derives
# from <afunix.h> on Windows, and NNG_SUPP_DTLS_1_3, which cmake derives from
# the OpenSSL headers although DTLS is not built.
oracle_defines() {
  grep '"command"' "$1/compile_commands.json" | grep '/core/aio\.c' | head -1 |
    tr ' ' '\n' | grep '^-D' |
    grep -vE '^-D(NDEBUG|nng_EXPORTS|NNG_SUPP_DTLS_1_3|NNG_(PRIVATE|SHARED_LIB|HIDDEN_VISIBILITY|RECVMAXSZ_DEFAULT|LITTLE_ENDIAN|BIG_ENDIAN)|NNG_MAX_[A-Z_]+|NNG_HAVE_(BUS0|PAIR0|PAIR1|PUB0|SUB0|REQ0|REP0|PUSH0|PULL0|SURVEYOR0|RESPONDENT0|CONDVAR|SNPRINTF|TIMESPEC_GET|UNIX_SOCKETS))(=|$)' |
    sort -u
}

# The -D set of the named configure variables.
configure_defines() {
  for v in "$@"; do
    sed -nE "s/^$v=\"(.*)\"\$/\1/p" "$PKG_ROOT/configure"
  done | tr ' ' '\n' | grep '^-D' | grep -v '^-DNNG_STATIC_LIB$' | sort -u
}

# Defines that configure derives from the platform and its feature probes.
PLATFORM_DEFS_RE='^-D(_|NNG_(PLATFORM|HAVE|USE|POLLQ)_)'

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

write_list() {
  {
    echo "# Generated by tools/update_nng.sh -- single source of truth for the build."
    echo "# Object paths use the \$(NNG) make variable. Do not edit by hand."
    cat
  } > "$1"
}

# Categorise the oracle object sets and write nng_*.list to $4. $1 = OpenSSL
# oracle dir, $2 = no-TLS oracle dir, $3 = checked-out NNG tree (for the
# poller/rand/windows variants).
write_lists() {
  tree=$3; out=$4
  ssl=$(oracle_objects "$1" "$tree")
  none=$(oracle_objects "$2" "$tree")
  shared=$(comm -12 <(echo "$ssl") <(echo "$none"))
  tls=$(comm -23 <(echo "$ssl") <(echo "$none"))
  notls=$(comm -13 <(echo "$ssl") <(echo "$none"))
  [ "$tls" = "$TLS_OBJECTS" ] || die "unexpected TLS-only objects:
$tls"
  [ "$notls" = "$NOTLS_OBJECTS" ] || die "unexpected no-TLS-only objects:
$notls"

  echo "$shared" | grep -v '\$(NNG)/platform/' | write_list "$out/nng_common.list"
  echo "$tls" | write_list "$out/nng_tls.list"
  echo "$notls" | write_list "$out/nng_notls.list"
  echo "$shared" | grep '\$(NNG)/platform/posix/' | grep -vE 'posix_pollq_|posix_rand_' |
    write_list "$out/nng_posix.list"
  # Every poller / rand / windows variant in the tree: the POSIX build selects
  # one poller + one rand at configure time; rules exist for all of them.
  variant_objects "$tree/src/platform/posix" 'posix_pollq_*.c' | write_list "$out/nng_pollers.list"
  variant_objects "$tree/src/platform/posix" 'posix_rand_*.c' | write_list "$out/nng_rand.list"
  variant_objects "$tree/src/platform/windows" '*.c' | write_list "$out/nng_windows.list"

  unknown=$(comm -23 <(echo "$shared" | grep '\$(NNG)/platform/') \
    <(cat "$out/nng_posix.list" "$out/nng_pollers.list" "$out/nng_rand.list" | sort -u))
  [ -z "$unknown" ] || die "platform objects not in any list:
$unknown"
}

# Stage a checked-out NNG tree $1 into $2 as it is vendored: pruned, stripped of
# cmake infrastructure and non-license comments, and patched.
stage_sources() {
  STAGE=$2
  mkdir -p "$STAGE"
  cp -R "$1/src" "$1/include" "$1/LICENSE.txt" "$STAGE/"
  # Strip every cmake / autotools artifact: we compile in place.
  find "$STAGE" -name 'CMakeLists.txt' -delete
  find "$STAGE" -type d -name cmake -exec rm -rf {} + 2>/dev/null || true
  find "$STAGE" \( -name '*.cmake' -o -name '*.cmake.in' \) -delete
  # Drop the sources nanonext does not bundle (mirror of PRUNE_RE).
  rm -f  "$STAGE/src/nng_legacy.c" "$STAGE/src/core/log.c"
  rm -rf "$STAGE/src/testing" "$STAGE/src/tools"
  rm -rf "$STAGE/src/sp/transport/udp" "$STAGE/src/sp/transport/dtls"
  rm -rf "$STAGE/src/supplemental/tls/mbedtls" "$STAGE/src/supplemental/tls/wolfssl"
  rm -f  "$STAGE/src/supplemental/websocket/stub.c"
  find "$STAGE" \( -name '*_test.c' -o -name '*_test.h' \) -delete
  # The header-only argument parser serves NNG's CLI tools only.
  rm -f "$STAGE/include/nng/args.h"
  # Drop stray documentation that rides along in the source tree (README.adoc, ...).
  find "$STAGE" \( -name '*.adoc' -o -name '*.md' -o -name 'README*' \) -delete
  find "$STAGE" -type d -empty -delete

  # Strip non-license comments so the vendored tree carries only the // license
  # header. Keeps the sources lean and focuses the diff against a fresh upstream
  # checkout on real code.
  find "$STAGE" -type f \( -name '*.c' -o -name '*.h' \) | while IFS= read -r f; do
    perl "$TOOLS/strip_comments.pl" < "$f" > "$f.stripped" && mv "$f.stripped" "$f"
  done

  "$TOOLS/patch_nng.sh" "$STAGE/src"
}

# compare LABEL EXPECTED ACTUAL
compare() {
  if [ "$2" != "$3" ]; then
    echo "$1 (< package, > oracle):"
    diff <(echo "$2") <(echo "$3") | sed 's/^/  /'
    rc=1
  fi
}

WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

if [ -n "$NNG_ORACLE_DIR" ]; then
  NNG_TREE="${NNG_ORACLE_SRC:?set NNG_ORACLE_SRC to the configured NNG tree}"
  : "${NNG_NOTLS_ORACLE_DIR:?set NNG_NOTLS_ORACLE_DIR to the no-TLS oracle build dir}"
else
  echo "Cloning NNG ($VERSION) ..."
  git clone --quiet "$NNG_REPO" "$WORK/nng"
  git -C "$WORK/nng" checkout --quiet "$VERSION"
  NNG_TREE=$(cd "$WORK/nng" && pwd -P)
  NNG_ORACLE_DIR="$WORK/build"
  NNG_NOTLS_ORACLE_DIR="$WORK/build-notls"
  echo "Configuring cmake oracles ..."
  build_oracles "$NNG_TREE" "$NNG_ORACLE_DIR" "$NNG_NOTLS_ORACLE_DIR"
fi

echo "Staging and patching sources ..."
stage_sources "$NNG_TREE" "$WORK/stage"

if [ "$VERIFY" -eq 1 ]; then
  echo "=== Verifying the vendored NNG against $VERSION ==="
  rc=0

  mkdir "$WORK/tools"
  write_lists "$NNG_ORACLE_DIR" "$NNG_NOTLS_ORACLE_DIR" "$NNG_TREE" "$WORK/tools"
  for f in common tls notls posix pollers rand windows; do
    compare "tools/nng_$f.list differs" "$(cat "$TOOLS/nng_$f.list")" "$(cat "$WORK/tools/nng_$f.list")"
  done

  compare "OpenSSL build defines differ" \
    "$(configure_defines NNG_COMMON_DEFS NNG_TLS_DEFS)" \
    "$(oracle_defines "$NNG_ORACLE_DIR" | grep -vE "$PLATFORM_DEFS_RE")"
  compare "No-TLS build defines differ" \
    "$(configure_defines NNG_COMMON_DEFS)" \
    "$(oracle_defines "$NNG_NOTLS_ORACLE_DIR" | grep -vE "$PLATFORM_DEFS_RE")"

  if [ -n "$NNG_WIN_ORACLE_DIR" ]; then
    : "${NNG_WIN_NOTLS_ORACLE_DIR:?set NNG_WIN_NOTLS_ORACLE_DIR to the no-TLS Windows oracle build dir}"
    wtree="${NNG_WIN_ORACLE_SRC:-nng}"
    for variant in tls notls; do
      if [ "$variant" = tls ]; then
        wdir=$NNG_WIN_ORACLE_DIR; wdefs="NNG_COMMON_DEFS NNG_TLS_DEFS NNG_WINDOWS_DEFS"
      else
        wdir=$NNG_WIN_NOTLS_ORACLE_DIR; wdefs="NNG_COMMON_DEFS NNG_WINDOWS_DEFS"
      fi
      compare "Windows $variant objects differ" \
        "$(for f in common windows $variant; do read_list "$TOOLS/nng_$f.list"; done | sort -u)" \
        "$(oracle_objects "$wdir" "$wtree")"
      compare "Windows $variant defines differ" \
        "$(configure_defines $wdefs)" "$(oracle_defines "$wdir")"
    done
  fi

  if ! diff -r -x '*.o' "$PKG_ROOT/src/nng" "$WORK/stage"; then
    echo "src/nng differs from the patched upstream sources."; rc=1
  fi
  sh "$TOOLS/generate_makevars.sh" "$WORK/Makevars.in" > /dev/null
  compare "src/Makevars.in is out of date" "$(cat "$PKG_ROOT/src/Makevars.in")" "$(cat "$WORK/Makevars.in")"

  [ "$rc" -eq 0 ] && echo "OK: sources, lists, defines and Makevars.in match." || echo "DRIFT detected."
  exit $rc
fi

echo "Replacing src/nng ..."
rm -rf "$PKG_ROOT/src/nng"
cp -R "$WORK/stage" "$PKG_ROOT/src/nng"

echo "Regenerating source lists + Makevars.in ..."
write_lists "$NNG_ORACLE_DIR" "$NNG_NOTLS_ORACLE_DIR" "$NNG_TREE" "$TOOLS"
sh "$TOOLS/generate_makevars.sh"

echo "=== NNG update complete ($VERSION) ==="
