//
// Copyright 2025 Staysail Systems, Inc. <info@staysail.tech>
// Copyright 2018 Capitar IT Group BV <info@capitar.com>
// Copyright 2018 Devolutions <info@devolutions.net>
//
// This software is supplied under the terms of the MIT License, a
// copy of which should be located in the distribution where this
// file was obtained (LICENSE.txt).  A copy of the license may also be
// found online at https://opensource.org/licenses/MIT.
//

#ifndef PROTOCOL_SP_TRANSPORT_H
#define PROTOCOL_SP_TRANSPORT_H

#include "../core/defs.h"
#include "../core/list.h"
#include "../core/options.h"

struct nni_sp_dialer_ops {
	size_t d_size;

	nng_err (*d_init)(void *, nng_url *, nni_dialer *);

	void (*d_fini)(void *);

	void (*d_connect)(void *, nni_aio *);

	nng_err (*d_bind)(void *, const nng_sockaddr *);

	void (*d_close)(void *);

	void (*d_stop)(void *);

	nng_err (*d_getopt)(void *, const char *, void *, size_t *, nni_type);

	nng_err (*d_setopt)(
	    void *, const char *, const void *, size_t, nni_type);

	nng_err (*d_get_tls)(void *, nng_tls_config **);

	nng_err (*d_set_tls)(void *, nng_tls_config *);

	nni_option *d_options;
};

struct nni_sp_listener_ops {
	size_t l_size;

	nng_err (*l_init)(void *, nng_url *, nni_listener *);

	void (*l_fini)(void *);

	nng_err (*l_bind)(void *, nng_url *);

	void (*l_accept)(void *, nni_aio *);

	void (*l_close)(void *);

	void (*l_stop)(void *);

	nng_err (*l_getopt)(void *, const char *, void *, size_t *, nni_type);

	nng_err (*l_setopt)(
	    void *, const char *, const void *, size_t, nni_type);

	nng_err (*l_get_tls)(void *, nng_tls_config **);

	nng_err (*l_set_tls)(void *, nng_tls_config *);

	nng_err (*l_set_security_descriptor)(void *, void *);

	nni_option *l_options;
};

struct nni_sp_pipe_ops {

	size_t (*p_size)(void);

	int (*p_init)(void *, nni_pipe *);

	void (*p_fini)(void *);

	void (*p_stop)(void *);

	void (*p_send)(void *, nni_aio *);

	void (*p_recv)(void *, nni_aio *);

	void (*p_close)(void *);

	uint16_t (*p_peer)(void *);

	nng_err (*p_getopt)(void *, const char *, void *, size_t *, nni_type);

	const nng_sockaddr *(*p_self_addr)(void *);

	const nng_sockaddr *(*p_peer_addr)(void *);

	nng_err (*p_peer_cert)(void *, nng_tls_cert **);
};

struct nni_sp_tran {
	nni_list_node tran_link;

	const char *tran_scheme;

	const nni_sp_dialer_ops *tran_dialer;

	const nni_sp_listener_ops *tran_listener;

	const nni_sp_pipe_ops *tran_pipe;

	void (*tran_init)(void);

	void (*tran_fini)(void);
};

extern nni_sp_tran *nni_sp_tran_find(const char *);
extern void         nni_sp_tran_sys_init(void);
extern void         nni_sp_tran_sys_fini(void);
extern void         nni_sp_tran_register(nni_sp_tran *);

#endif
