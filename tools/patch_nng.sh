#!/bin/sh

# Apply nanonext's local patches to the vendored NNG sources.
#
# Usage: ./tools/patch_nng.sh [NNG_SRC_DIR]
#   NNG_SRC_DIR defaults to the package's vendored tree (src/nng/src).
#   tools/update_nng.sh passes the freshly-staged tree instead.
#
# This is the single replay of every nanonext edit to upstream NNG, so that
# re-vendoring a new upstream tag is just: stage upstream -> run this script.
# Every rule carries a post-condition that must hold on the result. Running the
# script on already-patched sources is a no-op, while a rule whose source no
# longer matches upstream is fatal: revisit the rule rather than skip it.
#
# Sections:
#   1. Compiler-warning fixes: narrowing casts, initialisations and NULL
#      guards so the bundled sources compile cleanly under strict diagnostics
#      and UBSAN.
#   2. OpenSSL engine: send the full certificate chain, let optional
#      authentication complete, check revocation, reject malformed CA and CRL
#      input, and accept any supplied CA as a trust anchor.
#   3. Diagnostic-pragma removal: CRAN does not permit #pragma GCC/clang
#      diagnostic in compiled code.
#   4. Diagnostics neutering: route NNG's debug abort/vprintf (flagged by R's
#      tools:::check_compiled_code()) to __builtin_trap() / no-ops, and stub
#      the nng/nng.h logging API so core/log.c can be pruned. These fire only
#      on internal NNG panics, on background threads where R is off-limits.
#   5. Windows AF_UNIX capability: define NNG_HAVE_UNIX_SOCKETS only when the
#      toolchain provides <afunix.h>, so one static Makevars serves toolchains
#      with and without it.
#   6. AIO and HTTP/TCP cancellation (nanomsg/nng#2460): preserve completed AIO
#      results, prevent canceled TCP dialer callbacks from affecting a
#      subsequent request, and retain HTTP cancellation across transaction
#      stages. Delete this section once the pinned ref contains it.
#   7. TLS send cancellation (nanomsg/nng#2451): cancelling the send at the
#      head of the queue also aborts the transport receive, as a send waiting
#      on the handshake otherwise ignores its timeout until the peer closes the
#      connection. Delete this section once the pinned ref contains it.
#   8. Windows ipc:// named-pipe shim (transitional): keep ipc:// on named
#      pipes, as in NNG 1, alongside winpipe://. Delete this section and
#      re-vendor once mirai uses winpipe:// and requires nanonext >= 2.0.0.
#   9. Non-blocking operations (nanomsg/nng#2454): admit zero-timeout message
#      queue, bus and respondent operations that can complete immediately, and
#      admit queued message-queue writers when space becomes available. Delete
#      this section once the pinned ref contains it.
#  10. Windows wall clock: Rtools42 (R 4.2) has no C11 timespec_get(), so read
#      the system time directly where it is missing.
#  11. Windows resolver (nanomsg/nng#2447): give each resolver thread its own
#      slot, as concurrent lookups otherwise overwrite one another's. Delete
#      this section once the pinned ref contains it.

set -e

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
NNG_SRC="${1:-$SCRIPT_DIR/../src/nng/src}"

die() { echo "Error: $*" >&2; exit 1; }

[ -d "$NNG_SRC" ] || die "NNG source dir not found: $NNG_SRC"

# patch_perl REL PROG CHECK
# Apply the perl program PROG (whole-file slurp mode) to REL, a path relative
# to $NNG_SRC, then require the perl expression CHECK to hold on the result.
# On failure the file is restored and the script aborts.
patch_perl() {
  rel=$1; prog=$2; check=$3
  f="$NNG_SRC/$rel"
  [ -f "$f" ] || die "patch target not found: $rel"
  cp "$f" "$f.prepatch"
  perl -0777 -i -pe "$prog" "$f"
  if ! perl -0777 -ne "exit((sub { $check })->() ? 0 : 1)" "$f"; then
    mv "$f.prepatch" "$f"
    die "patch rule no longer matches upstream: $rel"
  fi
  if cmp -s "$f" "$f.prepatch"; then
    echo "  already patched: $rel"
  else
    echo "  patched:         $rel"
  fi
  rm -f "$f.prepatch"
}

# ---------------------------------------------------------------------------
echo "1. Compiler-warning fixes ..."

patch_perl core/defs.h '
  s/\Qv = (((uint16_t) (((uint8_t *) (ptr))[0])) << 8u) + \E\\\n\t    \Q((uint16_t) ((uint8_t *) (ptr))[1])\E\n/v = (uint16_t) ((((uint16_t) (((uint8_t *) (ptr))[0])) << 8u) + \\\n\t    ((uint16_t) ((uint8_t *) (ptr))[1]))\n/;
' '
  /\Q#define NNI_GET16(ptr, v)\E[ \t]*\\\n\t\Qv = (uint16_t) ((((uint16_t) (((uint8_t *) (ptr))[0])) << 8u) + \E\\\n\t    \Q((uint16_t) ((uint8_t *) (ptr))[1]))\E\n/
'
patch_perl core/init.c '
  s/: (NNG_NUM_(?:TASKQ|EXPIRE|POLLER)_THREADS);/: (int16_t) $1;/g;
' '
  (() = /: \(int16_t\) NNG_NUM_(?:TASKQ|EXPIRE|POLLER)_THREADS;/g) == 3
'
patch_perl core/tcp.c '
  s/\bd->port = url->u_port;/d->port = (uint16_t) url->u_port;/;
' '
  /d->port = \(uint16_t\) url->u_port;/ && !/= url->u_port;/
'
patch_perl core/url.c '
  s/out\[dst\+\+\] = toupper\(/out[dst++] = (char) toupper(/g;
  s/(ri\.ri_port[ \t]*= )url->u_port;/$1(uint16_t) url->u_port;/;
' '
  (() = /out\[dst\+\+\] = \(char\) toupper\(/g) == 2 &&
  /ri\.ri_port[ \t]*= \(uint16_t\) url->u_port;/ && !/= (?:toupper\(|url->u_port;)/
'
patch_perl core/strs.c '
  s/(nni_asprintf\(char \*\*sp, const char \*fmt, \.\.\.\)\n\{\n(?:\t[^\n]*\n)+?\n)(\tva_start\(ap, fmt\);)/$1\tif (fmt == NULL) {\n\t\treturn (NNG_EINTERNAL);\n\t}\n$2/
    unless /\tif \(fmt == NULL\) \{\n\t\treturn \(NNG_EINTERNAL\);/;
' '
  /nni_asprintf\(char \*\*sp, const char \*fmt, \.\.\.\)\n\{\n(?:\t[^\n]*\n)+?\n\tif \(fmt == NULL\) \{\n\t\treturn \(NNG_EINTERNAL\);\n\t\}\n\tva_start\(ap, fmt\);\n\tlen = vsnprintf\(NULL, 0, fmt, ap\);/
'
patch_perl platform/posix/posix_clock.c '
  s/\*nsec = ts\.tv_nsec;/*nsec = (uint32_t) ts.tv_nsec;/g;
  s/\*nsec = tv\.tv_usec \* 1000;/*nsec = (uint32_t) (tv.tv_usec * 1000);/;
' '
  (() = /\*nsec = \(uint32_t\) ts\.tv_nsec;/g) == 2 &&
  /\*nsec = \(uint32_t\) \(tv\.tv_usec \* 1000\);/ && !/\*nsec = t/
'
for f in posix_tcpconn.c posix_ipcconn.c; do
  patch_perl "platform/posix/$f" '
    s/\bn = (sendmsg|readv)\(fd\b/n = (int) $1(fd/g;
  ' '
    /n = \(int\) sendmsg\(fd/ && /n = \(int\) readv\(fd/ && !/\bn = (?:sendmsg|readv)\(/
  '
done
patch_perl platform/posix/posix_sockfd.c '
  s/\bn = (writev|readv)\(fd\b/n = (int) $1(fd/g;
' '
  /n = \(int\) writev\(fd/ && /n = \(int\) readv\(fd/ && !/\bn = (?:writev|readv)\(/
'
patch_perl platform/posix/posix_udp.c '
  s/\b(cnt|salen) = (recvmsg|sendmsg|nni_posix_nn2sockaddr)\(/$1 = (int) $2(/g;
  s/\bsz = nni_posix_nn2sockaddr\(&ss, sa\);/sz = (socklen_t) nni_posix_nn2sockaddr(&ss, sa);/;
' '
  (() = /\b(?:cnt|salen) = \(int\) (?:recvmsg|sendmsg|nni_posix_nn2sockaddr)\(/g) == 4 &&
  /sz = \(socklen_t\) nni_posix_nn2sockaddr\(&ss, sa\);/ &&
  !/\b(?:cnt|salen|sz) = (?:recvmsg|sendmsg|nni_posix_nn2sockaddr)\(/
'
patch_perl platform/posix/posix_tcpdial.c '
  s/bind\(fd, \(void \*\) &d->src, d->srclen\)/bind(fd, (void *) &d->src, (socklen_t) d->srclen)/;
  s/connect\(fd, \(void \*\) &ss, sslen\)/connect(fd, (void *) &ss, (socklen_t) sslen)/;
' '
  /bind\(fd, \(void \*\) &d->src, \(socklen_t\) d->srclen\)/ &&
  /connect\(fd, \(void \*\) &ss, \(socklen_t\) sslen\)/
'
patch_perl platform/posix/posix_ipcdial.c '
  s/connect\(fd, \(void \*\) &ss, len\)/connect(fd, (void *) &ss, (socklen_t) len)/g;
  s/(s_abstract\.sa_len[ \t]*= )len;/$1(uint16_t) len;/g;
' '
  (() = /connect\(fd, \(void \*\) &ss, \(socklen_t\) len\)/g) == 2 &&
  (() = /s_abstract\.sa_len[ \t]*= \(uint16_t\) len;/g) == 1
'
patch_perl platform/posix/posix_tcplisten.c '
  s/\(len = nni_posix_nn2sockaddr\(&ss, &l->sa\)\)/(len = (socklen_t) nni_posix_nn2sockaddr(&ss, &l->sa))/;
' '
  /\(len = \(socklen_t\) nni_posix_nn2sockaddr\(&ss, &l->sa\)\)/
'
patch_perl platform/posix/posix_ipclisten.c '
  s/\bl->perms = mode;/l->perms = (mode_t) mode;/;
  s/\(len = nni_posix_nn2sockaddr\(&ss, &l->sa\)\)/(len = (socklen_t) nni_posix_nn2sockaddr(&ss, &l->sa))/;
  s/\blen -= sizeof\(sa_family_t\);/len -= (socklen_t) sizeof(sa_family_t);/;
  s/(s_abstract\.sa_len[ \t]*= )len;/$1(uint16_t) len;/g;
' '
  /l->perms = \(mode_t\) mode;/ &&
  /\(len = \(socklen_t\) nni_posix_nn2sockaddr\(&ss, &l->sa\)\)/ &&
  /len -= \(socklen_t\) sizeof\(sa_family_t\);/ &&
  (() = /s_abstract\.sa_len[ \t]*= \(uint16_t\) len;/g) == 2
'
patch_perl platform/posix/posix_sockaddr.c '
  s/(nsabs->sa_len[ \t]*= )sz - 1;/$1(uint16_t) (sz - 1);/;
' '
  /nsabs->sa_len[ \t]*= \(uint16_t\) \(sz - 1\);/
'
# Under _FORTIFY_SOURCE glibc marks read() and chown() warn_unused_result, which
# a (void) cast does not silence in GCC.
patch_perl platform/posix/posix_pollq_epoll.c '
  s/\(void\) read\(pq->evfd, &clear, sizeof\(clear\)\);/if (read(pq->evfd, &clear, sizeof(clear))) {}/;
' '
  /if \(read\(pq->evfd, &clear, sizeof\(clear\)\)\) \{\}/ && !/\(void\) read\(/
'
patch_perl platform/posix/posix_ipclisten.c '
  s/\(void\) chown\(path, l->owner, l->group\);/if (chown(path, l->owner, l->group)) {}/;
' '
  /if \(chown\(path, l->owner, l->group\)\) \{\}/ && !/\(void\) chown\(/
'
patch_perl platform/posix/posix_resolv_gai.c '
  s/ntohs\(se->s_port\)/ntohs((uint16_t) se->s_port)/;
' '
  /ntohs\(\(uint16_t\) se->s_port\)/
'
patch_perl platform/posix/posix_pollq_poll.c '
  s/(fds\[nfds\]\.events[ \t]*= )\(unsigned\) events;/$1(short) events;/;
' '
  /fds\[nfds\]\.events[ \t]*= \(short\) events;/
'
patch_perl platform/posix/posix_thread.c '
  s/return \(sysconf\(_SC_NPROCESSORS_ONLN\)\);/return ((int) sysconf(_SC_NPROCESSORS_ONLN));/;
' '
  /return \(\(int\) sysconf\(_SC_NPROCESSORS_ONLN\)\);/
'
patch_perl supplemental/http/http_conn.c '
  s/(\tlen \+= snprintf\(buf, sz, "\\r\\n"\);\n\treturn \()len\);/$1(int) len);/;
  s/(http_alloc_data\(nni_http_entity \*entity, size_t size\)\n\{\n\tvoid \*newdata);/$1 = NULL;/;
' '
  /\tlen \+= snprintf\(buf, sz, "\\r\\n"\);\n\treturn \(\(int\) len\);/ &&
  /http_alloc_data\(nni_http_entity \*entity, size_t size\)\n\{\n\tvoid \*newdata = NULL;/
'
patch_perl supplemental/http/http_msg.c '
  s/(http_entity_alloc_data\(nni_http_entity \*entity, size_t size\)\n\{\n\tvoid \*newdata);/$1 = NULL;/;
' '
  /http_entity_alloc_data\(nni_http_entity \*entity, size_t size\)\n\{\n\tvoid \*newdata = NULL;/
'
patch_perl supplemental/tls/tls_common.c '
  s/(\t\trv = nni_lmq_get\(&conn->bio_recv_lmq, &conn->bio_recv_msg\);\n\t\tNNI_ASSERT\(rv == NNG_OK\);\n)(?!\t\t\(void\) rv;)/$1\t\t(void) rv;\n/;
' '
  /\t\trv = nni_lmq_get\(&conn->bio_recv_lmq, &conn->bio_recv_msg\);\n\t\tNNI_ASSERT\(rv == NNG_OK\);\n\t\t\(void\) rv;\n/
'
patch_perl supplemental/tls/openssl/openssl.c '
  s/(tls_log_err\(const char \*msgid, const char \*context, )int errnum\)/$1unsigned long errnum)/;
  s/rv = DTLSv1_handle_timeout/rv = (int) DTLSv1_handle_timeout/;
  s/return \(psk->keylen\);/return ((unsigned int) psk->keylen);/g;
  s/(ossl_get_password\([^{]*\{.*?)return \(len\);/$1return ((int) len);/s;
  s/int ok = SSL_CTX_set1_groups_list\(ctx, list\);/int ok = (int) SSL_CTX_set1_groups_list(ctx, list);/;
  s/BIO_new_mem_buf\(pem, size\)/BIO_new_mem_buf(pem, (int) size)/;
  s/d2i_X509\(NULL, &der, size\)/d2i_X509(NULL, \&der, (long) size)/;
' '
  /rv = \(int\) DTLSv1_handle_timeout/ && /int ok = \(int\) SSL_CTX_set1_groups_list/ &&
  /tls_log_err\(const char \*msgid, const char \*context, unsigned long errnum\)/ &&
  (() = /return \(\(unsigned int\) psk->keylen\);/g) == 2 && !/return \(psk->keylen\);/ &&
  /\tmemcpy\(passwd, cfg->pass, len\);\n\treturn \(\(int\) len\);/ &&
  /BIO_new_mem_buf\(pem, \(int\) size\)/ && /d2i_X509\(NULL, &der, \(long\) size\)/
'
patch_perl supplemental/websocket/websocket.c '
  s/\bframe->head\[0\] = frame->op;/frame->head[0] = (uint8_t) frame->op;/;
  s/\bstatus = nni_http_get_status\(ws->http\);/status = (uint16_t) nni_http_get_status(ws->http);/;
' '
  /frame->head\[0\] = \(uint8_t\) frame->op;/ &&
  /status = \(uint16_t\) nni_http_get_status\(ws->http\);/ && !/= nni_http_get_status\(/
'

# An empty topic has a NULL buffer, which mem*() may not be passed (UBSAN).
patch_perl sp/protocol/pubsub0/sub.c '
  s/\t\tif \(memcmp\(topic->buf, buf, sz\) == 0\) \{/\t\tif ((sz == 0) || (memcmp(topic->buf, buf, sz) == 0)) {/g;
' '
  (() = /\t\tif \(\(sz == 0\) \|\| \(memcmp\(topic->buf, buf, sz\) == 0\)\) \{/g) == 2
'

# ---------------------------------------------------------------------------
echo "2. OpenSSL engine ..."

# E2: present the whole chain supplied with the leaf certificate.
patch_perl supplemental/tls/openssl/openssl.c '
  s/(\tX509        \*cert;\n)(\tEVP_PKEY    \*key;\n)/$1\tSTACK_OF(X509) *chain;\n$2/;
  s/(\tX509_free\(cfg->cert\);\n)(\tEVP_PKEY_free\(cfg->key\);\n\tif \(cfg->server_name)/$1\tsk_X509_pop_free(cfg->chain, X509_free);\n$2/;
  s/(\tcfg->cert = NULL;\n)(\tEVP_PKEY_free\(cfg->key\);\n)/$1\tsk_X509_pop_free(cfg->chain, X509_free);\n\tcfg->chain = NULL;\n$2/;
  s/SSL_CTX_use_cert_and_key\(ctx, cfg->cert, cfg->key, NULL, 1\)/SSL_CTX_use_cert_and_key(\n\t            ctx, cfg->cert, cfg->key, cfg->chain, 1)/;
  s{static int\nossl_config_own_cert\(.*?\n\}\n}{static int
ossl_no_password(char *passwd, int size, int rw, void *ctx)
{
	NNI_ARG_UNUSED(passwd);
	NNI_ARG_UNUSED(size);
	NNI_ARG_UNUSED(rw);
	NNI_ARG_UNUSED(ctx);
	return (-1);
}

static bool
ossl_pem_at_end(void)
{
	unsigned long err = ERR_peek_last_error();
	return (ERR_GET_LIB(err) == ERR_LIB_PEM &&
	    ERR_GET_REASON(err) == PEM_R_NO_START_LINE);
}

static int
ossl_config_own_cert(nng_tls_engine_config *cfg, const char *cert,
    const char *key, const char *pass)
{
	char *dup  = NULL;
	BIO  *crtb = NULL;
	BIO  *keyb = NULL;
	X509 *xc   = NULL;
	X509 *extra;
	STACK_OF(X509) *chain = NULL;
	EVP_PKEY *pkey        = NULL;
	int       rv          = NNG_ENOMEM;

	if (pass != NULL && (dup = nng_strdup(pass)) == NULL) {
		return (NNG_ENOMEM);
	}
	if (cfg->pass != NULL) {
		nng_strfree(cfg->pass);
	}
	cfg->pass = dup;

	ERR_clear_error();
	if ((crtb = BIO_new_mem_buf(cert, -1)) == NULL ||
	    (keyb = BIO_new_mem_buf(key, -1)) == NULL ||
	    (chain = sk_X509_new_null()) == NULL) {
		goto fail;
	}

	rv = NNG_ECRYPTO;
	if ((xc = PEM_read_bio_X509(crtb, NULL, ossl_no_password, NULL)) ==
	    NULL) {
		goto fail;
	}
	while ((extra = PEM_read_bio_X509(
	            crtb, NULL, ossl_no_password, NULL)) != NULL) {
		if (sk_X509_push(chain, extra) <= 0) {
			X509_free(extra);
			rv = NNG_ENOMEM;
			goto fail;
		}
	}
	if (!ossl_pem_at_end()) {
		goto fail;
	}
	ERR_clear_error();

	if ((pkey = PEM_read_bio_PrivateKey(
	         keyb, NULL, ossl_get_password, cfg)) == NULL ||
	    X509_check_private_key(xc, pkey) != 1) {
		goto fail;
	}

	X509_free(cfg->cert);
	sk_X509_pop_free(cfg->chain, X509_free);
	EVP_PKEY_free(cfg->key);
	cfg->cert  = xc;
	cfg->chain = chain;
	cfg->key   = pkey;
	BIO_free(crtb);
	BIO_free(keyb);
	return (NNG_OK);

fail:
	tls_log_err("NNG-TLS-KEY", "Failed to load own certificate or key",
	    ERR_peek_last_error());
	ERR_clear_error();
	BIO_free(crtb);
	BIO_free(keyb);
	X509_free(xc);
	sk_X509_pop_free(chain, X509_free);
	EVP_PKEY_free(pkey);
	return (rv);
}
}s unless /ossl_pem_at_end/;
' '
  /\tSTACK_OF\(X509\) \*chain;\n\tEVP_PKEY    \*key;/ &&
  (() = /sk_X509_pop_free\(cfg->chain, X509_free\);/g) == 3 &&
  /\tsk_X509_pop_free\(cfg->chain, X509_free\);\n\tcfg->chain = NULL;/ &&
  /SSL_CTX_use_cert_and_key\(\n\t            ctx, cfg->cert, cfg->key, cfg->chain, 1\) !=/ &&
  /\tif \(!ossl_pem_at_end\(\)\) \{\n\t\tgoto fail;/ &&
  /\tcfg->chain = chain;/
'

# E3, E4: optional mode completes the handshake and keeps the verification
# result. A CRL is only required of issuers that a supplied CRL names.
patch_perl supplemental/tls/openssl/openssl.c '
  s/(\tnni_aio      timer;\n)(\};\n)/$1\tint          verify_err;\n$2/;
  s/SSL_get_peer_certificate\(ec->ssl\) != NULL/SSL_get0_peer_certificate(ec->ssl) != NULL/;
  s/SSL_CTX_set_verify\(ctx, auth, NULL\);/SSL_CTX_set_verify(ctx, auth, ossl_verify_cb);/;
  s{(static int\nossl_config_prepare\()}{static bool
ossl_crl_uncovered(X509_STORE_CTX *sctx)
{
	X509 *cert = X509_STORE_CTX_get_current_cert(sctx);
	STACK_OF(X509_CRL) *crls;
	bool uncovered;

	if (cert == NULL) {
		return (false);
	}
	crls = X509_STORE_CTX_get1_crls(sctx, X509_get_issuer_name(cert));
	uncovered = sk_X509_CRL_num(crls) <= 0;
	sk_X509_CRL_pop_free(crls, X509_CRL_free);
	return (uncovered);
}

static int
ossl_verify_cb(int ok, X509_STORE_CTX *sctx)
{
	SSL *ssl = X509_STORE_CTX_get_ex_data(
	    sctx, SSL_get_ex_data_X509_STORE_CTX_idx());
	nng_tls_engine_conn *ec = SSL_get_app_data(ssl);

	if (ok) {
		return (1);
	}
	if (X509_STORE_CTX_get_error(sctx) == X509_V_ERR_UNABLE_TO_GET_CRL &&
	    ossl_crl_uncovered(sctx)) {
		X509_STORE_CTX_set_error(sctx, ec->verify_err);
		return (1);
	}
	if (ec->auth_mode == NNG_TLS_AUTH_MODE_OPTIONAL) {
		ec->verify_err = X509_STORE_CTX_get_error(sctx);
		return (1);
	}
	return (0);
}

$1} unless /ossl_verify_cb\(int ok/;
' '
  /\tint          verify_err;\n\};/ &&
  /SSL_get_verify_result\(ec->ssl\) == X509_V_OK &&\n\t\t    SSL_get0_peer_certificate\(ec->ssl\) != NULL/ &&
  /SSL_CTX_set_verify\(ctx, auth, ossl_verify_cb\);/ &&
  /== X509_V_ERR_UNABLE_TO_GET_CRL &&\n\t    ossl_crl_uncovered\(sctx\)\) \{\n\t\tX509_STORE_CTX_set_error\(sctx, ec->verify_err\);\n\t\treturn \(1\);/ &&
  /== NNG_TLS_AUTH_MODE_OPTIONAL\) \{\n\t\tec->verify_err = X509_STORE_CTX_get_error\(sctx\);\n\t\treturn \(1\);\n\t\}\n\treturn \(0\);/
'

# E4, E5, E6: load every CRL and check revocation, reject malformed input, and
# accept a trust anchor that is not self-signed.
patch_perl supplemental/tls/openssl/openssl.c '
  s{static int\nossl_config_ca_chain\(.*?\n\}\n(.*?)(static int\nossl_config_own_cert\(.*?\n\}\n)}{$1static int
ossl_load_certs(X509_STORE *store, const char *pem)
{
	BIO  *bio;
	X509 *cert;
	int   count = 0;
	int   ok    = 1;

	if ((bio = BIO_new_mem_buf(pem, -1)) == NULL) {
		return (NNG_ENOMEM);
	}
	ERR_clear_error();
	while (ok &&
	    (cert = PEM_read_bio_X509(bio, NULL, ossl_no_password, NULL)) !=
	        NULL) {
		ok = X509_STORE_add_cert(store, cert);
		X509_free(cert);
		count++;
	}
	ok = ok && count > 0 && ossl_pem_at_end();
	BIO_free(bio);
	return (ok ? NNG_OK : NNG_ECRYPTO);
}

static int
ossl_load_crls(X509_STORE *store, const char *pem)
{
	BIO      *bio;
	X509_CRL *crl;
	int       count = 0;
	int       ok    = 1;

	if ((bio = BIO_new_mem_buf(pem, -1)) == NULL) {
		return (NNG_ENOMEM);
	}
	ERR_clear_error();
	while (ok &&
	    (crl = PEM_read_bio_X509_CRL(
	         bio, NULL, ossl_no_password, NULL)) != NULL) {
		ok = X509_STORE_add_crl(store, crl);
		X509_CRL_free(crl);
		count++;
	}
	ok = ok && count > 0 && ossl_pem_at_end() &&
	    X509_STORE_set_flags(
	        store, X509_V_FLAG_CRL_CHECK | X509_V_FLAG_CRL_CHECK_ALL);
	BIO_free(bio);
	return (ok ? NNG_OK : NNG_ECRYPTO);
}

static int
ossl_config_ca_chain(
    nng_tls_engine_config *cfg, const char *certs, const char *crl)
{
	X509_STORE *store;
	int         rv;

	if ((store = X509_STORE_new()) == NULL) {
		return (NNG_ENOMEM);
	}
	if (!X509_STORE_set_flags(store, X509_V_FLAG_PARTIAL_CHAIN)) {
		X509_STORE_free(store);
		return (NNG_ENOMEM);
	}
	if ((rv = ossl_load_certs(store, certs)) != NNG_OK ||
	    (crl != NULL && (rv = ossl_load_crls(store, crl)) != NNG_OK)) {
		tls_log_err("NNG-TLS-CA-FAIL",
		    "Failed to load CA certificates or CRLs",
		    ERR_peek_last_error());
		ERR_clear_error();
		X509_STORE_free(store);
		return (rv);
	}
	ERR_clear_error();
	X509_STORE_free(cfg->ca);
	cfg->ca = store;
	return (NNG_OK);
}

$2}s unless /ossl_load_certs/;
' '
  /X509_STORE_set_flags\(\n\t        store, X509_V_FLAG_CRL_CHECK \| X509_V_FLAG_CRL_CHECK_ALL\);/ &&
  (() = /ok = ok && count > 0 && ossl_pem_at_end\(\)/g) == 2 &&
  /X509_STORE_set_flags\(store, X509_V_FLAG_PARTIAL_CHAIN\)/ &&
  /ossl_load_certs\(store, certs\)\) != NNG_OK \|\|\n\t    \(crl != NULL && \(rv = ossl_load_crls\(store, crl\)\) != NNG_OK\)/ &&
  (() = /\nossl_config_ca_chain\(/g) == 1
'

# SSL_set1_host() is deprecated in OpenSSL 4.0, ASN1_STRING_length() in 4.1.
patch_perl supplemental/tls/openssl/openssl.c '
  s/\(!SSL_set1_host\(ec->ssl, cfg->server_name\)\)/(!ossl_set_peer_name(ec->ssl, cfg->server_name))/;
  s{(static int\nossl_conn_init\()}{static int
ossl_set_peer_name(SSL *ssl, const char *name)
{
#if OPENSSL_VERSION_MAJOR >= 4
	return (SSL_set1_ipaddr(ssl, name) || SSL_set1_dnsname(ssl, name));
#else
	return (SSL_set1_host(ssl, name));
#endif
}

$1} unless /ossl_set_peer_name\(SSL/;
  s/\bASN1_STRING_length\(san->/ossl_asn1_length(san->/g;
  s{(static nng_err\nossl_cert_next_alt\()}{static int
ossl_asn1_length(const ASN1_STRING *as)
{
#if OPENSSL_VERSION_NUMBER >= 0x40100000L
	return ((int) ASN1_STRING_get_length(as));
#else
	return (ASN1_STRING_length(as));
#endif
}

$1} unless /ossl_asn1_length\(const/;
' '
  /\(!ossl_set_peer_name\(ec->ssl, cfg->server_name\)\)/ &&
  /#if OPENSSL_VERSION_MAJOR >= 4\n\treturn \(SSL_set1_ipaddr\(ssl, name\) \|\| SSL_set1_dnsname\(ssl, name\)\);\n#else\n\treturn \(SSL_set1_host\(ssl, name\)\);\n#endif/ &&
  (() = /ossl_asn1_length\(san->/g) == 3 && (() = /\bASN1_STRING_length\(/g) == 1
'

# ---------------------------------------------------------------------------
echo "3. Removing compiler diagnostic pragmas ..."

pragma_files=$(grep -rlE '#[[:space:]]*pragma[[:space:]]+(GCC|clang)[[:space:]]+diagnostic' "$NNG_SRC" || true)
for f in $pragma_files; do
  perl -ni -e 'print unless /^\s*#\s*pragma\s+(GCC|clang)\s+diagnostic\b/' "$f"
  echo "  stripped pragmas: ${f#"$NNG_SRC"/}"
done
if grep -rqE '#[[:space:]]*pragma[[:space:]]+(GCC|clang)[[:space:]]+diagnostic' "$NNG_SRC"; then
  die "diagnostic pragmas remain after stripping"
fi
# Upstream wrapped this write() in a -Wunused-result pragma.
patch_perl platform/posix/posix_pipe.c '
  s/\(void\) write\(wfd, &c, 1\);/if (write(wfd, &c, 1)) {}/;
' '
  /\tif \(write\(wfd, &c, 1\)\) \{\}\n/
'

# ---------------------------------------------------------------------------
echo "4. Neutering NNG debug diagnostics ..."

for f in platform/posix/posix_debug.c platform/windows/win_debug.c; do
  patch_perl "$f" '
    s/(\nnni_plat_abort\(void\)\n\{\n)\tabort\(\);\n/$1\t__builtin_trap();\n/;
    s/(\nnni_plat_printf\(const char \*fmt, \.\.\.\)\n\{\n)\tva_list ap;\n\tva_start\(ap, fmt\);\n\t\(void\) vprintf\(fmt, ap\);\n\tva_end\(ap\);\n/$1\t(void) fmt;\n/;
  ' '
    /\nnni_plat_abort\(void\)\n\{\n\t__builtin_trap\(\);\n\}/ &&
    /\nnni_plat_printf\(const char \*fmt, \.\.\.\)\n\{\n\t\(void\) fmt;\n\}/ &&
    !/\b(?:abort|vprintf)\(/
  '
done

patch_perl ../include/nng/nng.h '
  s/NNG_DECL nng_log_level nng_log_get_level\(void\);/static inline nng_log_level nng_log_get_level(void) { return NNG_LOG_NONE; }/;
  s/NNG_DECL void (nng_log_(?:err|warn|notice|info|debug))\(const char \*msgid, const char \*msg, \.\.\.\);/static inline void $1(const char *msgid, const char *msg, ...) { (void) msgid; (void) msg; }/g;
  s/NNG_DECL void nng_log_auth\(\n    nng_log_level level, const char \*msgid, const char \*msg, \.\.\.\);/static inline void nng_log_auth(nng_log_level level, const char *msgid, const char *msg, ...) { (void) level; (void) msgid; (void) msg; }/;
' '
  (() = /^static inline \w+ nng_log_(?:get_level|err|warn|notice|info|debug|auth)\(/mg) == 7 &&
  !/NNG_DECL \w+ nng_log_(?:get_level|err|warn|notice|info|debug|auth)\(/
'

# ---------------------------------------------------------------------------
echo "5. Windows AF_UNIX capability ..."

# core/defs.h precedes every use of NNG_HAVE_UNIX_SOCKETS, including the
# stream driver table in core/stream.c.
patch_perl core/defs.h '
  s/(#include "\.\.\/include\/nng\/nng\.h"\n)(?!\n#if defined\(NNG_PLATFORM_WINDOWS\))/$1\n#if defined(NNG_PLATFORM_WINDOWS) && !defined(NNG_HAVE_UNIX_SOCKETS) && \\\n    defined(__has_include)\n#if __has_include(<afunix.h>)\n#define NNG_HAVE_UNIX_SOCKETS\n#endif\n#endif\n/;
' '
  /#include "\.\.\/include\/nng\/nng\.h"\n\n#if defined\(NNG_PLATFORM_WINDOWS\) && !defined\(NNG_HAVE_UNIX_SOCKETS\) && \\\n    defined\(__has_include\)\n#if __has_include\(<afunix\.h>\)\n#define NNG_HAVE_UNIX_SOCKETS\n#endif\n#endif\n/
'

# ---------------------------------------------------------------------------
echo "6. AIO and HTTP/TCP cancellation ..."

# Imported from nanomsg/nng#2460 (d1620666), superseding #2457.
patch_perl core/aio.h '
  s/\tbool         a_abort;/\tnng_err      a_abort;/;
  s/^\tbool         a_done;\n//mg;
' '
  /\tnng_err      a_abort;/ && !/\ta_done\b/
'
patch_perl core/aio.c '
  s/^\t+aio->a_done[^\n]*\n//mg;
  s/\taio->a_abort            = false;/\taio->a_abort            = NNG_OK;/;
  s/\tif \(aio->a_abort\) \{/\tif (aio->a_abort != NNG_OK) {\n\t\taio->a_result    = aio->a_abort;/;
  s/\taio->a_abort     = false;/\taio->a_abort     = NNG_OK;/;
  s/^\t\tNNI_ASSERT\(aio->a_result != NNG_OK\);\n//mg;
  s/(\taio->a_cancel_arg = NULL;\n)\t\tif \(fn == NULL.*?\n\t\t\taio->a_abort  = true;\n\t\t\taio->a_result = rv;/$1\t\tif (fn == NULL) {\n\t\t\taio->a_abort = rv;/s;
' '
  /\taio->a_abort            = NNG_OK;/ &&
  /\tif \(aio->a_abort != NNG_OK\) \{\n\t\taio->a_result    = aio->a_abort;\n\t\taio->a_sleep     = false;\n\t\taio->a_abort     = NNG_OK;/ &&
  /\t\tif \(fn == NULL\) \{\n\t\t\taio->a_abort = rv;\n\t\t\}/ &&
  !/a_done/ &&
  !/aio->a_abort\s*=\s*(?:false|true)\b/
'

patch_perl core/tcp.c '
  s/(#include "url.h"\n\n)(?!typedef enum)/$1typedef enum {\n\tTCP_AIO_IDLE,\n\tTCP_AIO_PENDING,\n\tTCP_AIO_CANCELED\n} tcp_aio_state;\n\n/;
  s/typedef struct \{.*?\n\} tcp_dialer;/typedef struct {\n\tnng_stream_dialer ops;\n\tchar              host[256];\n\tuint16_t          port;\n\tint               af;\n\tbool              closed;\n\tnng_sockaddr      sa;\n\tnni_tcp_dialer   *d;\n\tnni_aio           resaio;\n\tnni_aio           conaio;\n\tnni_list          conaios;\n\ttcp_aio_state     res_state;\n\ttcp_aio_state     con_state;\n\tnni_mtx           mtx;\n\tnni_resolv_item   resolv;\n} tcp_dialer;/s;
  s/static void\ntcp_dial_cancel\([^\n]*\)\n\{.*?\n\}/static void\ntcp_dial_cancel(nni_aio *aio, void *arg, nng_err rv)\n{\n\ttcp_dialer *d = arg;\n\n\tnni_mtx_lock(&d->mtx);\n\tif (nni_aio_list_active(aio)) {\n\t\tnni_aio_list_remove(aio);\n\t\tnni_aio_finish_error(aio, rv);\n\n\t\tif (nni_list_empty(&d->conaios)) {\n\t\t\tif (d->res_state == TCP_AIO_PENDING) {\n\t\t\t\td->res_state = TCP_AIO_CANCELED;\n\t\t\t}\n\t\t\tif (d->con_state == TCP_AIO_PENDING) {\n\t\t\t\td->con_state = TCP_AIO_CANCELED;\n\t\t\t}\n\t\t\tnni_aio_abort(&d->conaio, NNG_ECANCELED);\n\t\t\tnni_aio_abort(&d->resaio, NNG_ECANCELED);\n\t\t}\n\t}\n\tnni_mtx_unlock(&d->mtx);\n}/s;
  s/static void\ntcp_dial_start_next\([^\n]*\)\n\{.*?\n\}/static void\ntcp_dial_start_next(tcp_dialer *d)\n{\n\tif (nni_list_empty(&d->conaios) ||\n\t    d->res_state == TCP_AIO_CANCELED ||\n\t    d->con_state == TCP_AIO_CANCELED) {\n\t\treturn;\n\t}\n\tmemset(&d->resolv, 0, sizeof(d->resolv));\n\td->resolv.ri_family  = d->af;\n\td->resolv.ri_passive = false;\n\td->resolv.ri_host    = d->host;\n\td->resolv.ri_port    = d->port;\n\td->resolv.ri_sa      = &d->sa;\n\n\td->res_state = TCP_AIO_PENDING;\n\tnni_resolv(&d->resolv, &d->resaio);\n}/s;
  s/static void\ntcp_dial_res_cb\([^\n]*\)\n\{.*?\n\}/static void\ntcp_dial_res_cb(void *arg)\n{\n\ttcp_dialer *d = arg;\n\tnni_aio    *aio;\n\tnng_err     rv;\n\tbool        canceled;\n\n\tnni_mtx_lock(&d->mtx);\n\tcanceled     = d->res_state == TCP_AIO_CANCELED;\n\td->res_state = TCP_AIO_IDLE;\n\tif (d->closed || canceled ||\n\t    ((aio = nni_list_first(&d->conaios)) == NULL)) {\n\t\tif (d->closed) {\n\t\t\twhile ((aio = nni_list_first(&d->conaios)) != NULL) {\n\t\t\t\tnni_list_remove(&d->conaios, aio);\n\t\t\t\tnni_aio_finish_error(aio, NNG_ECLOSED);\n\t\t\t}\n\t\t} else if (canceled) {\n\t\t\ttcp_dial_start_next(d);\n\t\t}\n\t\tnni_mtx_unlock(&d->mtx);\n\t\treturn;\n\t}\n\n\tif ((rv = nni_aio_result(&d->resaio)) != NNG_OK) {\n\t\tnni_list_remove(&d->conaios, aio);\n\t\tnni_aio_finish_error(aio, rv);\n\n\t\ttcp_dial_start_next(d);\n\n\t} else {\n\t\td->con_state = TCP_AIO_PENDING;\n\t\tnni_tcp_dial(d->d, &d->sa, &d->conaio);\n\t}\n\n\tnni_mtx_unlock(&d->mtx);\n}/s;
  s/static void\ntcp_dial_con_cb\([^\n]*\)\n\{.*?\n\}/static void\ntcp_dial_con_cb(void *arg)\n{\n\ttcp_dialer *d = arg;\n\tnng_aio    *aio;\n\tnng_err     rv;\n\tbool        canceled;\n\n\tnni_mtx_lock(&d->mtx);\n\trv           = nni_aio_result(&d->conaio);\n\tcanceled     = d->con_state == TCP_AIO_CANCELED;\n\td->con_state = TCP_AIO_IDLE;\n\tif ((d->closed) || canceled ||\n\t    ((aio = nni_list_first(&d->conaios)) == NULL)) {\n\t\tif (rv == NNG_OK) {\n\t\t\tnng_stream_close(nni_aio_get_output(&d->conaio, 0));\n\t\t\tnng_stream_stop(nni_aio_get_output(&d->conaio, 0));\n\t\t\tnng_stream_free(nni_aio_get_output(&d->conaio, 0));\n\t\t\tnni_aio_set_output(&d->conaio, 0, NULL);\n\t\t}\n\t\tif (canceled && !d->closed) {\n\t\t\ttcp_dial_start_next(d);\n\t\t}\n\t\tnni_mtx_unlock(&d->mtx);\n\t\treturn;\n\t}\n\tnni_list_remove(&d->conaios, aio);\n\tif (rv != NNG_OK) {\n\t\tnni_aio_finish_error(aio, rv);\n\t} else {\n\t\tnni_aio_set_output(aio, 0, nni_aio_get_output(&d->conaio, 0));\n\t\tnni_aio_finish(aio, 0, 0);\n\t}\n\n\ttcp_dial_start_next(d);\n\tnni_mtx_unlock(&d->mtx);\n}/s;
' '
  /typedef enum \{\n\tTCP_AIO_IDLE,\n\tTCP_AIO_PENDING,\n\tTCP_AIO_CANCELED\n\} tcp_aio_state;/ &&
  /\ttcp_aio_state     res_state;\n\ttcp_aio_state     con_state;/ &&
  /\td->res_state = TCP_AIO_PENDING;\n\tnni_resolv/ &&
  /\t\td->con_state = TCP_AIO_PENDING;\n\t\tnni_tcp_dial/ &&
  /\tcanceled     = d->res_state == TCP_AIO_CANCELED;\n\td->res_state = TCP_AIO_IDLE;/ &&
  /\tcanceled     = d->con_state == TCP_AIO_CANCELED;\n\td->con_state = TCP_AIO_IDLE;/ &&
  /if \(nni_list_empty\(&d->conaios\) \|\|\n\t    d->res_state == TCP_AIO_CANCELED \|\|\n\t    d->con_state == TCP_AIO_CANCELED\)/ &&
  /\t\tif \(canceled && !d->closed\) \{\n\t\t\ttcp_dial_start_next\(d\);/
'

patch_perl supplemental/http/http_client.c '
  s/(\thttp_txn_state   state;\n)(?!\tnng_err)/$1\tnng_err          err;\n/;
  s/(\tif \(\(rv = nni_aio_result\(&txn->aio\)\)) != NNG_OK\) \{/$1 == NNG_OK) {\n\t\trv = txn->err;\n\t}\n\tif (rv != NNG_OK) {/;
  s/(\tif \(nni_aio_list_active\(aio\)\) \{\n)(\t\tnni_aio_abort\(&txn->aio, rv\);)/$1\t\ttxn->err = rv;\n$2/;
' '
  /\thttp_txn_state   state;\n\tnng_err          err;\n/ &&
  /\tif \(\(rv = nni_aio_result\(&txn->aio\)\) == NNG_OK\) \{\n\t\trv = txn->err;\n\t\}\n\tif \(rv != NNG_OK\) \{\n\t\thttp_txn_finish_aios\(txn, rv\);/ &&
  /\tif \(nni_aio_list_active\(aio\)\) \{\n\t\ttxn->err = rv;\n\t\tnni_aio_abort\(&txn->aio, rv\);/
'

# ---------------------------------------------------------------------------
echo "7. TLS cancellation ..."

# Cancelling the head-of-queue aio is connection-fatal upstream, but only takes
# effect once an abort of the transport aio does. That abort is lost when the
# transport aio is idle (a send during the handshake waits on the receive), or
# has completed with its callback still to run. If the callback then finds no
# application data, e.g. a TLS 1.3 session ticket, the cancelled aio never
# completes. Fail the connection and its queued aios directly instead.
patch_perl supplemental/tls/tls_common.c '
  s~(\ntls_cancel\(nni_aio \*aio, void \*arg, nng_err rv\)\n)\{.*?\n\}\n~$1\{
	nni_tls_conn *conn = arg;
	nni_mtx_lock(&conn->lock);
	if (aio == nni_list_first(&conn->recv_queue) ||
	    aio == nni_list_first(&conn->send_queue)) {
		nni_mtx_lock(&conn->bio_lock);
		tls_bio_error(conn, rv);
		nni_mtx_unlock(&conn->bio_lock);
		while (((aio = nni_list_first(&conn->send_queue)) != NULL) ||
		    ((aio = nni_list_first(&conn->recv_queue)) != NULL)) {
			nni_aio_list_remove(aio);
			nni_aio_finish_error(aio, rv);
		}
	} else if (nni_aio_list_active(aio)) {
		nni_aio_list_remove(aio);
		nni_aio_finish_error(aio, rv);
	}
	nni_mtx_unlock(&conn->lock);
\}
~s;
' '
  /\ntls_cancel\(nni_aio \*aio, void \*arg, nng_err rv\)\n\{[^}]*tls_bio_error\(conn, rv\);\n\t\tnni_mtx_unlock\(&conn->bio_lock\);\n\t\twhile/ &&
  (() = /\btls_cancel\(/g) == 1 && /\ntls_bio_error\(nni_tls_conn \*conn, nng_err rv\)\n\{\n\tif \(!conn->bio_closed\) \{\n\t\tconn->bio_closed = true;/
'

# Likewise, an operation started after the transport has failed (e.g. reading the
# next request once the peer has gone) would wait for an event that never comes,
# leaking the connection. Report the transport error instead of waiting.
patch_perl supplemental/tls/tls_common.c '
  s~(\nstatic void\ntls_do_recv\(nni_tls_conn \*conn\)\n\{\n)~\nstatic nng_err\ntls_would_block(nni_tls_conn *conn)\n{\n\tnng_err rv;\n\tnni_mtx_lock(&conn->bio_lock);\n\trv = conn->bio_closed ? conn->bio_err : NNG_EAGAIN;\n\tnni_mtx_unlock(&conn->bio_lock);\n\treturn (rv);\n}\n$1~ unless /\ntls_would_block\(/;
  s~(rv = nni_tls_conn_ops->(?:recv|send)\(\(void \*\) \(conn \+ 1\), buf, &len\);\n\t\tif \(rv == NNG_EAGAIN)\) \{~$1 &&\n\t\t    (rv = tls_would_block(conn)) == NNG_EAGAIN) {~g;
' '
  /\ntls_would_block\(nni_tls_conn \*conn\)\n\{/ &&
  (() = /if \(rv == NNG_EAGAIN &&\n\t\t    \(rv = tls_would_block\(conn\)\) == NNG_EAGAIN\) \{\n\t\t\treturn;/g) == 2
'

# ---------------------------------------------------------------------------
echo "8. Windows ipc:// named-pipe shim (transitional) ..."

patch_perl core/stream.c '
  s/(#elif defined\(NNG_HAVE_UNIX_SOCKETS\)\n)\t\{\n\t\s*\.scheme\s*= "ipc",\n\t\s*\.dialer_alloc\s*= nni_unix_dialer_alloc,\n\t\s*\.listener_alloc\s*= nni_unix_listener_alloc,\n\t\},\n/$1/;
  s/(\t\{\n\t\s*\.scheme\s*= "winpipe",\n\t\s*\.dialer_alloc\s*= nni_ipc_dialer_alloc,\n\t\s*\.listener_alloc\s*= nni_ipc_listener_alloc,\n\t\},\n)(?!\t\{\n\t\s*\.scheme\s*= "ipc")/$1\t{\n\t    .scheme         = "ipc",\n\t    .dialer_alloc   = nni_ipc_dialer_alloc,\n\t    .listener_alloc = nni_ipc_listener_alloc,\n\t},\n/;
' '
  /#elif defined\(NNG_HAVE_UNIX_SOCKETS\)\n\t\{\n\t\s*\.scheme\s*= "unix",\n\t\s*\.dialer_alloc\s*= nni_unix_dialer_alloc,\n\t\s*\.listener_alloc\s*= nni_unix_listener_alloc,\n\t\},\n#endif\n/ &&
  /#ifdef NNG_PLATFORM_WINDOWS\n\t\{\n\t\s*\.scheme\s*= "winpipe",\n\t\s*\.dialer_alloc\s*= nni_ipc_dialer_alloc,\n\t\s*\.listener_alloc\s*= nni_ipc_listener_alloc,\n\t\},\n\t\{\n\t\s*\.scheme\s*= "ipc",\n\t\s*\.dialer_alloc\s*= nni_ipc_dialer_alloc,\n\t\s*\.listener_alloc\s*= nni_ipc_listener_alloc,\n\t\},\n#endif\n/ &&
  (() = /\.scheme\s*= "ipc",/g) == 2 && !/= "ipc",\n\t\s*\.dialer_alloc\s*= nni_unix_dialer_alloc/
'
for f in platform/windows/win_ipcdial.c platform/windows/win_ipclisten.c; do
  patch_perl "$f" '
    s/\(strcmp\(url->u_scheme, "winpipe"\) != 0\) \|\|/((strcmp(url->u_scheme, "winpipe") != 0) \&\&\n\t        (strcmp(url->u_scheme, "ipc") != 0)) ||/;
  ' '
    /if \(\(\(strcmp\(url->u_scheme, "winpipe"\) != 0\) &&\n\t        \(strcmp\(url->u_scheme, "ipc"\) != 0\)\) \|\|/ &&
    (() = /strcmp\(url->u_scheme, "winpipe"\)/g) == 1
  '
done

# ---------------------------------------------------------------------------
echo "9. Non-blocking operations ..."

# Imported from nanomsg/nng#2454 (46146094), superseding #2453.
patch_perl core/aio.h '
  s/(extern bool nni_aio_start\(nni_aio \*, nni_aio_cancel_fn, void \*\);\n)(?!\nextern bool nni_aio_start_immediate)/$1\nextern bool nni_aio_start_immediate(nni_aio *, nni_aio_cancel_fn, void *);\n/;
' '
  /extern bool nni_aio_start\(nni_aio \*, nni_aio_cancel_fn, void \*\);\n\nextern bool nni_aio_start_immediate\(nni_aio \*, nni_aio_cancel_fn, void \*\);\n/
'
patch_perl core/aio.c '
  s/\nbool\nnni_aio_start\(nni_aio \*aio, nni_aio_cancel_fn cancel, void \*data\)\n/\nstatic bool\nnni_aio_start_impl(\n    nni_aio *aio, nni_aio_cancel_fn cancel, void *data, bool allow_zero)\n/ unless /nni_aio_start_impl/;
  s/(\t\tcase NNG_DURATION_ZERO:\n)\t\t\ttimeout = true;/$1\t\t\tif (allow_zero) {\n\t\t\t\taio->a_expire = NNI_TIME_NEVER;\n\t\t\t} else {\n\t\t\t\ttimeout = true;\n\t\t\t}/;
  s/\nvoid\nnni_aio_abort\(nni_aio \*aio, nng_err rv\)\n/\nbool\nnni_aio_start(nni_aio *aio, nni_aio_cancel_fn cancel, void *data)\n{\n\treturn (nni_aio_start_impl(aio, cancel, data, false));\n}\n\nbool\nnni_aio_start_immediate(nni_aio *aio, nni_aio_cancel_fn cancel, void *data)\n{\n\treturn (nni_aio_start_impl(aio, cancel, data, true));\n}\n\nvoid\nnni_aio_abort(nni_aio *aio, nng_err rv)\n/ unless /nni_aio_start_immediate/;
' '
  /static bool\nnni_aio_start_impl\(\n    nni_aio \*aio, nni_aio_cancel_fn cancel, void \*data, bool allow_zero\)/ &&
  /case NNG_DURATION_ZERO:\n\t\t\tif \(allow_zero\) \{\n\t\t\t\taio->a_expire = NNI_TIME_NEVER;\n\t\t\t\} else \{\n\t\t\t\ttimeout = true;\n\t\t\t\}/ &&
  (() = /nni_aio_start_impl\(aio, cancel, data, (?:false|true)\)/g) == 2 &&
  /bool\nnni_aio_start_immediate\(nni_aio \*aio, nni_aio_cancel_fn cancel, void \*data\)\n\{\n\treturn \(nni_aio_start_impl\(aio, cancel, data, true\)\);\n\}/
'
patch_perl core/msgqueue.c '
  s/\nvoid\nnni_msgq_aio_put\(nni_msgq \*mq, nni_aio \*aio\)\n\{.*?\n\}\n\nvoid\nnni_msgq_aio_get\(nni_msgq \*mq, nni_aio \*aio\)\n\{.*?\n\}\n/\nstatic bool\nnni_msgq_aio_start(nni_msgq *mq, nni_aio *aio, bool ready)\n{\n\tif (!((ready || mq->mq_closed)\n\t            ? nni_aio_start_immediate(aio, nni_msgq_cancel, mq)\n\t            : nni_aio_start(aio, nni_msgq_cancel, mq))) {\n\t\treturn (false);\n\t}\n\tif (mq->mq_closed) {\n\t\tnni_aio_finish_error(aio, NNG_ECLOSED);\n\t\treturn (false);\n\t}\n\treturn (true);\n}\n\nvoid\nnni_msgq_aio_put(nni_msgq *mq, nni_aio *aio)\n{\n\tnni_mtx_lock(&mq->mq_lock);\n\tif (nni_msgq_aio_start(mq, aio,\n\t        (mq->mq_len < mq->mq_cap) ||\n\t            !nni_list_empty(&mq->mq_aio_getq))) {\n\t\tnni_aio_list_append(&mq->mq_aio_putq, aio);\n\t\tnni_msgq_run_putq(mq);\n\t\tnni_msgq_run_notify(mq);\n\t}\n\tnni_mtx_unlock(&mq->mq_lock);\n}\n\nvoid\nnni_msgq_aio_get(nni_msgq *mq, nni_aio *aio)\n{\n\tnni_mtx_lock(&mq->mq_lock);\n\tif (nni_msgq_aio_start(mq, aio,\n\t        (mq->mq_len != 0) || !nni_list_empty(&mq->mq_aio_putq))) {\n\t\tnni_aio_list_append(&mq->mq_aio_getq, aio);\n\t\tnni_msgq_run_getq(mq);\n\t\tnni_msgq_run_putq(mq);\n\t\tnni_msgq_run_notify(mq);\n\t}\n\tnni_mtx_unlock(&mq->mq_lock);\n}\n/s unless /nni_msgq_aio_start/;
  s/\nout:\n\tnni_mtx_unlock\(&mq->mq_lock\);/\nout:\n\tnni_msgq_run_putq(mq);\n\tnni_msgq_run_notify(mq);\n\tnni_mtx_unlock(&mq->mq_lock);/;
' '
  /static bool\nnni_msgq_aio_start\(nni_msgq \*mq, nni_aio \*aio, bool ready\)/ &&
  /\? nni_aio_start_immediate\(aio, nni_msgq_cancel, mq\)\n\t            : nni_aio_start\(aio, nni_msgq_cancel, mq\)/ &&
  /if \(mq->mq_closed\) \{\n\t\tnni_aio_finish_error\(aio, NNG_ECLOSED\);/ &&
  /nni_msgq_run_getq\(mq\);\n\t\tnni_msgq_run_putq\(mq\);/ &&
  /out:\n\tnni_msgq_run_putq\(mq\);\n\tnni_msgq_run_notify\(mq\);/ &&
  !/\tif \(!nni_aio_start\(aio, nni_msgq_cancel, mq\)\)/
'
patch_perl sp/protocol/bus0/bus.c '
  s/\tmsg = nni_aio_get_msg\(aio\);\n\tlen = nni_msg_len\(msg\);\n\tnni_aio_set_msg\(aio, NULL\);\n/\tif (!nni_aio_start_immediate(aio, NULL, NULL)) {\n\t\treturn;\n\t}\n\n\tmsg = nni_aio_get_msg(aio);\n\tlen = nni_msg_len(msg);\n\tnni_aio_set_msg(aio, NULL);\n/ unless /nni_aio_start_immediate/;
  s/\n\tif \(!nni_aio_start\(aio, NULL, NULL\)\) \{\n\t\tnni_mtx_unlock\(&s->mtx\);\n\t\treturn;\n\t\}\n//;
' '
  /\tsize_t     len;\n\n\tif \(!nni_aio_start_immediate\(aio, NULL, NULL\)\) \{\n\t\treturn;\n\t}\n\n\tmsg = nni_aio_get_msg\(aio\);\n\tlen = nni_msg_len\(msg\);\n\tnni_aio_set_msg\(aio, NULL\);/ &&
  !/\tif \(!nni_aio_start\(aio, NULL, NULL\)\)/
'
patch_perl sp/protocol/survey0/respond.c '
  s/\tuint32_t    pid;/\tbool        started;/;
  s/\tnni_mtx_lock\(&s->mtx\);\n\tif \(!nni_aio_start\(aio, resp0_ctx_cancel_send, ctx\)\) \{/\tnni_mtx_lock(&s->mtx);\n\tp       = nni_id_get(&s->pipes, ctx->pipe_id);\n\tstarted = ((p != NULL) && p->busy)\n\t    ? nni_aio_start(aio, resp0_ctx_cancel_send, ctx)\n\t    : nni_aio_start_immediate(aio, resp0_ctx_cancel_send, ctx);\n\tif (!started) {/;
  s/\n\tpid             = ctx->pipe_id;//;
  s/\n\tif \(\(p = nni_id_get\(&s->pipes, pid\)\) == NULL\) \{/\n\tif (p == NULL) {/;
' '
  /\tbool        started;/ &&
  /\tp       = nni_id_get\(&s->pipes, ctx->pipe_id\);\n\tstarted = \(\(p != NULL\) && p->busy\)\n\t    \? nni_aio_start\(aio, resp0_ctx_cancel_send, ctx\)\n\t    : nni_aio_start_immediate\(aio, resp0_ctx_cancel_send, ctx\);\n\tif \(!started\)/ &&
  /nni_sock_bump_tx\(s->nsock, nni_msg_len\(msg\)\);\n\n\tif \(p == NULL\)/ &&
  !/\bpid\b/
'

# ---------------------------------------------------------------------------
echo "10. Windows wall clock ..."

# FILETIME counts 100ns ticks since 1601-01-01.
patch_perl platform/windows/win_clock.c '
  s/(\nnni_time_get\([^\n]*\n\{\n)(\tstruct timespec ts;\n.*?\treturn \(nni_win_error\(GetLastError\(\)\)\);\n)\}/$1#if defined(TIME_UTC)\n$2#else\n\tFILETIME       ft;\n\tULARGE_INTEGER ticks;\n\tGetSystemTimeAsFileTime(&ft);\n\tticks.LowPart  = ft.dwLowDateTime;\n\tticks.HighPart = ft.dwHighDateTime;\n\tticks.QuadPart -= 116444736000000000ULL;\n\t*seconds     = ticks.QuadPart \/ 10000000;\n\t*nanoseconds = (uint32_t) (ticks.QuadPart % 10000000) * 100;\n\treturn (0);\n#endif\n}/s;
' '
  /\nnni_time_get\([^\n]*\n\{\n#if defined\(TIME_UTC\)\n\tstruct timespec ts;\n\tif \(timespec_get\(&ts, TIME_UTC\) == TIME_UTC\) \{\n/ &&
  /#else\n\tFILETIME       ft;\n.*?\tGetSystemTimeAsFileTime\(&ft\);\n.*?\treturn \(0\);\n#endif\n\}\n/s &&
  (() = /timespec_get\(/g) == 1
'

# ---------------------------------------------------------------------------
echo "11. Windows resolver ..."

patch_perl platform/windows/win_resolv.c '
  s/nni_thr_init\(&resolv_thrs\[i\], resolv_worker, NULL\);/nni_thr_init(\n\t\t    &resolv_thrs[i], resolv_worker, (void *) (intptr_t) i);/;
' '
  /nni_thr_init\(\n\t\t    &resolv_thrs\[i\], resolv_worker, \(void \*\) \(intptr_t\) i\);/ &&
  /\tint              tid = \(int\) \(intptr_t\) index;/
'

echo "=== patch_nng.sh complete ==="
