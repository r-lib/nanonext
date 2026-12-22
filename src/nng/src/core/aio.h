//
// Copyright 2026 Staysail Systems, Inc. <info@staysail.tech>
// Copyright 2018 Capitar IT Group BV <info@capitar.com>
//
// This software is supplied under the terms of the MIT License, a
// copy of which should be located in the distribution where this
// file was obtained (LICENSE.txt).  A copy of the license may also be
// found online at https://opensource.org/licenses/MIT.
//

#ifndef CORE_AIO_H
#define CORE_AIO_H

#include "defs.h"
#include "list.h"
#include "reap.h"
#include "taskq.h"
#include "thread.h"

typedef void (*nni_aio_cancel_fn)(nni_aio *, void *, nng_err);

extern void nni_aio_init(nni_aio *, nni_cb, void *arg);

extern void nni_aio_fini(nni_aio *);

extern void nni_aio_reap(nni_aio *);

extern nng_err nni_aio_alloc(nni_aio **, nni_cb, void *arg);

extern void nni_aio_free(nni_aio *aio);
extern void nni_aio_free_cb(void *aio);

extern void nni_aio_stop(nni_aio *);

extern void nni_aio_close(nni_aio *);

extern void nni_aio_set_input(nni_aio *, unsigned, void *);

extern void *nni_aio_get_input(nni_aio *, unsigned);

extern void nni_aio_set_output(nni_aio *, unsigned, void *);

extern void *nni_aio_get_output(nni_aio *, unsigned);

extern void     nni_aio_set_msg(nni_aio *, nni_msg *);
extern nni_msg *nni_aio_get_msg(nni_aio *);

extern nng_err nni_aio_result(nni_aio *);

extern size_t nni_aio_count(nni_aio *);

extern bool nni_aio_busy(nni_aio *);

extern void nni_aio_wait(nni_aio *);

extern void nni_aio_list_init(nni_list *);
extern void nni_aio_list_append(nni_list *, nni_aio *);
extern void nni_aio_list_remove(nni_aio *);
extern int  nni_aio_list_active(nni_aio *);

extern void nni_aio_finish(nni_aio *, nng_err, size_t);
extern void nni_aio_finish_sync(nni_aio *, nng_err, size_t);
extern void nni_aio_finish_error(nni_aio *, nng_err);

extern void nni_aio_finish_msg(nni_aio *, nni_msg *);
extern void nni_aio_finish_msg_sync(nni_aio *, nni_msg *);

extern void nni_aio_abort(nni_aio *, nng_err);

extern void *nni_aio_get_prov_data(nni_aio *);
extern void  nni_aio_set_prov_data(nni_aio *, void *);
extern size_t nni_aio_iov_advance(nni_aio *, size_t);
extern size_t nni_aio_iov_count(nni_aio *);

extern bool nni_aio_iov_clamp_len(size_t *len, size_t *count);

extern nng_err nni_aio_set_iov(nni_aio *, unsigned, const nni_iov *);

extern void         nni_aio_set_timeout(nni_aio *, nng_duration);
extern void         nni_aio_set_expire(nni_aio *, nni_time);
extern nng_duration nni_aio_get_timeout(nni_aio *);
extern void         nni_aio_get_iov(nni_aio *, unsigned *, nni_iov **);
extern void         nni_aio_normalize_timeout(nni_aio *, nng_duration);
extern void         nni_aio_bump_count(nni_aio *, size_t);

extern void nni_aio_reset(nni_aio *);

extern bool nni_aio_start(nni_aio *, nni_aio_cancel_fn, void *);

extern bool nni_aio_start_immediate(nni_aio *, nni_aio_cancel_fn, void *);

extern void nni_sleep_aio(nni_duration, nni_aio *);

extern void nni_aio_skip_callback(nni_aio *, bool *);

typedef void *nni_aio_completions;

extern void nni_aio_completions_init(nni_aio_completions *);

extern void nni_aio_completions_run(nni_aio_completions *);

extern void nni_aio_completions_add(
    nni_aio_completions *, nni_aio *, nng_err, size_t);

extern void nni_aio_completions_add_msg(
    nni_aio_completions *, nni_aio *, nni_msg *);

extern nng_err nni_aio_sys_init(nng_init_params *);
extern bool    nni_aio_sys_drain(void);
extern void    nni_aio_sys_fini(void);

typedef struct nni_aio_expire_q nni_aio_expire_q;

#define NNI_AIO_MAX_IOV 8

struct nng_aio {
	size_t       a_count;
	nni_time     a_expire;
	nni_duration a_timeout;
	nng_err      a_result;
	bool         a_stop;
	bool         a_sleep;
	bool         a_expire_ok;
	bool         a_expiring;
	bool         a_use_expire;
	bool         a_abort;
	bool         a_init;
	bool         a_stopped;
	bool         a_started;
	bool         a_finishing;
	bool         a_done;
	nni_task     a_task;

	nni_iov  a_iov[NNI_AIO_MAX_IOV];
	unsigned a_nio;

	nni_msg *a_msg;
	nni_msg *a_completion_msg;

	void *a_inputs[4];
	void *a_outputs[4];

	bool *a_skipped_callback;

	nni_aio_cancel_fn a_cancel_fn;
	void             *a_cancel_arg;
	void             *a_prov_data;
	nni_list_node     a_prov_node;
	nni_aio_expire_q *a_expire_q;
	nni_list_node     a_expire_node;
	nni_reap_node     a_reap_node;
};

#endif
