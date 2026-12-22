//
// Copyright 2026 Staysail Systems, Inc. <info@staysail.tech>
// Copyright 2018 Capitar IT Group BV <info@capitar.com>
// Copyright 2019 Devolutions <info@devolutions.net>
//
// This software is supplied under the terms of the MIT License, a
// copy of which should be located in the distribution where this
// file was obtained (LICENSE.txt).  A copy of the license may also be
// found online at https://opensource.org/licenses/MIT.
//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../core/nng_impl.h"

#include "core/lmq.h"
#include "tls_engine.h"

#ifndef NNG_TLS_TLS_COMMON_H
#define NNG_TLS_TLS_COMMON_H

#ifndef NNG_TLS_MAX_SEND_SIZE
#define NNG_TLS_MAX_SEND_SIZE 16384
#endif

#ifndef NNG_TLS_MAX_RECV_SIZE
#define NNG_TLS_MAX_RECV_SIZE 16384
#endif

#ifndef NNG_TLS_MAX_SEND_MSG_QUEUE
#define NNG_TLS_MAX_SEND_MSG_QUEUE 32
#endif

#ifndef NNG_TLS_MAX_RECV_MSG_QUEUE
#define NNG_TLS_MAX_RECV_MSG_QUEUE 32
#endif

struct nng_tls_config {
	nni_mtx      lock;
	int          ref;
	bool         busy;
	bool         prepared;
	bool         datagram;
	bool         key_is_set;
	nng_tls_mode mode;
	size_t       size;

};

struct nng_tls_cert_s;

typedef struct nni_tls_bio_ops_s {
	void (*bio_send)(void *, nng_aio *);
	void (*bio_recv)(void *, nng_aio *);
	void (*bio_stop)(void *);
	void (*bio_close)(void *);
	void (*bio_free)(void *);
} nni_tls_bio_ops;

typedef struct {
	nng_stream      stream;
	nng_tls_config *cfg;
	size_t          size;
	nni_mtx         lock;
	nni_atomic_flag did_close;
	bool            hs_done;
	bool            closed;
	bool            msg_oriented;
	nni_list        send_queue;
	nni_list        recv_queue;

	void           *bio;
	nni_tls_bio_ops bio_ops;
	nni_aio         bio_send;
	nni_aio         bio_recv;
	nni_mtx         bio_lock;
	uint8_t        *bio_send_buf;
	uint8_t        *bio_recv_buf;
	size_t          bio_recv_len;
	size_t          bio_recv_off;
	bool            bio_recv_pend;
	bool            bio_send_active;
	bool            bio_closed;
	nng_err         bio_err;
	size_t          bio_send_len;
	size_t          bio_send_head;
	size_t          bio_send_tail;
	nni_lmq         bio_send_lmq;
	nni_lmq         bio_recv_lmq;
	nni_msg        *bio_recv_msg;
	nni_reap_node   reap;

} nni_tls_conn;

extern void nni_tls_fini(nni_tls_conn *conn);
extern int  nni_tls_init(
    nni_tls_conn *conn, nng_tls_config *cfg, bool msg_oriented);
extern int  nni_tls_start(nni_tls_conn *conn, const nni_tls_bio_ops *biops,
    void *bio, const nng_sockaddr *sa);
extern void nni_tls_stop(nni_tls_conn *conn);
extern void nni_tls_close(nni_tls_conn *conn);
extern void nni_tls_recv(nni_tls_conn *conn, nni_aio *aio);
extern void nni_tls_send(nni_tls_conn *conn, nni_aio *aio);
extern bool        nni_tls_send_pending(nni_tls_conn *conn);
extern bool        nni_tls_verified(nni_tls_conn *conn);
extern const char *nni_tls_peer_cn(nni_tls_conn *conn);
extern nng_err     nni_tls_peer_cert(nni_tls_conn *conn, nng_tls_cert **certp);
extern nng_err     nni_tls_run(nni_tls_conn *conn);
extern size_t      nni_tls_engine_conn_size(void);

#endif
