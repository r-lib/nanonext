#!/bin/sh
# Regenerate the TLS test credentials (OpenSSL >= 3.4 command line required):
#   sh generate.sh
#
# root signs inter and leaf; inter signs leaf-inter; other is unrelated. All leaf
# certificates share leaf.key. Serial numbers: inter 2, leaf 3, leaf-inter 4.
set -e
cd "$(dirname "$0")"
OPENSSL=${OPENSSL:-openssl}
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

START=20200101000000Z
END=21200101000000Z
LOCAL="IP:127.0.0.1,IP:::1,DNS:localhost"
CA="basicConstraints=critical,CA:TRUE"

key() { $OPENSSL genpkey -algorithm EC -pkeyopt ec_paramgen_curve:P-256 -out "$1"; }

# cert NAME KEY SERIAL EXTENSION [ISSUER]
cert() {
  name=$1 key=$2 serial=$3 ext=$4 issuer=$5
  set --
  [ -z "$issuer" ] || set -- -CA "$issuer.crt" -CAkey "$TMP/$issuer.key"
  $OPENSSL req -x509 -new -config "$TMP/req.cnf" -subj "/CN=nanonext $name" -key "$key" \
    -set_serial "$serial" -not_before $START -not_after $END -addext "$ext" "$@" -out "$name.crt"
}

# crl NAME ISSUER NEXT_UPDATE [REVOKED_SERIAL]
crl() {
  : > "$TMP/index.txt"
  [ -z "$4" ] || printf 'R\t21200101000000Z\t200101000000Z\t%s\tunknown\t/CN=revoked\n' "$4" > "$TMP/index.txt"
  $OPENSSL ca -gencrl -config "$TMP/ca.cnf" -cert "$2.crt" -keyfile "$TMP/$2.key" \
    -crl_lastupdate $START -crl_nextupdate "$3" -out "$1.crl" 2> /dev/null
}

printf '[req]\ndistinguished_name=dn\n[dn]\n' > "$TMP/req.cnf"
printf '[ca]\ndefault_ca=d\n[d]\ndatabase=%s/index.txt\ndefault_md=sha256\n' "$TMP" > "$TMP/ca.cnf"

for name in root inter other; do key "$TMP/$name.key"; done
key leaf.key
$OPENSSL pkcs8 -topk8 -in leaf.key -passout pass:secret -out leaf-encrypted.key

cert root "$TMP/root.key" 1 "$CA"
cert other "$TMP/other.key" 1 "$CA"
cert inter "$TMP/inter.key" 2 "$CA" root
cert leaf leaf.key 3 "subjectAltName=$LOCAL" root
cert leaf-inter leaf.key 4 "subjectAltName=$LOCAL" inter
cert leaf-wrong-host leaf.key 5 "subjectAltName=DNS:other.example" root

crl root-none root $END
crl root-leaf root $END 03
crl root-inter root $END 02
crl root-expired root 20200201000000Z
crl inter-none inter $END
crl inter-leaf inter $END 04
