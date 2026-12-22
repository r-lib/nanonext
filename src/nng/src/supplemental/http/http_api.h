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

#ifndef NNG_SUPPLEMENTAL_HTTP_HTTP_API_H
#define NNG_SUPPLEMENTAL_HTTP_HTTP_API_H

#include "../../core/defs.h"
#include "http_msg.h"
#include "nng/http.h"

#include <stdbool.h>

typedef struct nng_http_req     nni_http_req;
typedef struct nng_http_res     nni_http_res;
typedef struct nng_http_conn    nni_http_conn;
typedef struct nng_http_handler nni_http_handler;
typedef struct nng_http_server  nni_http_server;
typedef struct nng_http_client  nni_http_client;
typedef struct nng_http_chunk   nni_http_chunk;
typedef struct nng_http_chunks  nni_http_chunks;

extern void    nni_http_req_init(nni_http_req *);
extern void    nni_http_req_reset(nni_http_req *);
extern nng_err nni_http_req_parse(nng_http *, void *, size_t, size_t *);

extern void    nni_http_res_init(nni_http_res *);
extern void    nni_http_res_reset(nni_http_res *);
extern nng_err nni_http_res_parse(nng_http *, void *, size_t, size_t *);

extern nng_err nni_http_chunks_init(nni_http_chunks **, size_t);

extern void nni_http_chunks_free(nni_http_chunks *);

extern nni_http_chunk *nni_http_chunks_iter(
    nni_http_chunks *, nni_http_chunk *);

extern size_t nni_http_chunks_size(nni_http_chunks *);

extern size_t nni_http_chunk_size(nni_http_chunk *);
extern void *nni_http_chunk_data(nni_http_chunk *);

extern nng_err nni_http_chunks_parse(
    nni_http_chunks *, void *, size_t, size_t *);

extern void nni_http_read_chunks(
    nni_http_conn *, nni_http_chunks *, nng_aio *);

extern nni_http_req *nni_http_conn_req(nni_http_conn *);
extern nni_http_res *nni_http_conn_res(nni_http_conn *);

extern const nng_sockaddr *nni_http_peer_addr(nni_http_conn *);
extern const nng_sockaddr *nni_http_self_addr(nni_http_conn *);

extern void  nni_http_conn_set_ctx(nni_http_conn *, void *);
extern void *nni_http_conn_get_ctx(nni_http_conn *);

extern nng_err nni_http_init(nng_http **, nng_stream *, bool);

extern void nni_http_conn_close(nng_http *);
extern void nni_http_conn_stop(nng_http *);
extern void nni_http_conn_fini(nni_http_conn *);
extern int  nni_http_conn_getopt(
    nng_http *, const char *, void *, size_t *, nni_type);
extern nng_err nni_http_conn_peer_cert(nng_http *, nng_tls_cert **);

extern void nni_http_write_req(nni_http_conn *, nng_aio *);
extern void nni_http_read_res(nni_http_conn *, nng_aio *);
extern void nni_http_read_req(nni_http_conn *, nng_aio *);
extern void nni_http_write_res(nni_http_conn *, nng_aio *);
extern void nni_http_read_discard(nni_http_conn *, size_t, nng_aio *);

extern nng_err nni_http_req_alloc_data(nni_http_req *, size_t);
extern nng_err nni_http_res_alloc_data(nni_http_res *, size_t);

extern bool nni_http_is_error(nng_http *);

extern void nni_http_read(nni_http_conn *, nng_aio *);
extern void nni_http_read_full(nni_http_conn *, nng_aio *);
extern void nni_http_write(nni_http_conn *, nng_aio *);
extern void nni_http_write_full(nni_http_conn *, nng_aio *);

extern nng_err     nni_http_add_header(nng_http *, const char *, const char *);
extern nng_err     nni_http_set_header(nng_http *, const char *, const char *);
extern void        nni_http_del_header(nng_http *, const char *);
extern const char *nni_http_get_header(nng_http *, const char *);
extern bool        nni_http_next_header(
    nng_http *, const char **, const char **, void **);

extern void    nni_http_get_body(nng_http *, void **, size_t *);
extern void    nni_http_set_body(nng_http *, void *, size_t);
extern nng_err nni_http_copy_body(nng_http *, const void *, size_t);

extern void nni_http_prune_body(nng_http *);

extern nng_err nni_http_server_init(nni_http_server **, const nng_url *);

extern void nni_http_server_fini(nni_http_server *);

extern nng_err nni_http_server_add_handler(
    nni_http_server *, nni_http_handler *);

extern nng_err nni_http_server_del_handler(
    nni_http_server *, nni_http_handler *);

extern nng_err nni_http_server_set_tls(
    nni_http_server *, struct nng_tls_config *);

extern nng_err nni_http_server_get_tls(
    nni_http_server *, struct nng_tls_config **);

extern int nni_http_server_set(
    nni_http_server *, const char *, const void *, size_t, nni_type);
extern int nni_http_server_get(
    nni_http_server *, const char *, void *, size_t *, nni_type);

extern nng_err nni_http_server_start(nni_http_server *);

extern void nni_http_server_stop(nni_http_server *);

extern void nni_http_server_close(nni_http_server *);

extern nng_err nni_http_server_set_error_page(
    nni_http_server *, nng_http_status, const char *);

extern nng_err nni_http_server_error(nni_http_server *, nng_http *);

extern void    nni_http_detach(nni_http_conn *);
extern nng_err nni_http_hijack_stream(nni_http_conn *, nng_stream **);

extern nng_err nni_http_handler_init(
    nni_http_handler **, const char *, nng_http_handler_func);

extern nng_err nni_http_handler_init_file(
    nni_http_handler **, const char *, const char *);

extern nng_err nni_http_handler_init_file_ctype(
    nni_http_handler **, const char *, const char *, const char *);

extern nng_err nni_http_handler_init_directory(
    nni_http_handler **, const char *, const char *);

extern nng_err nni_http_handler_init_static(
    nni_http_handler **, const char *, const void *, size_t, const char *);

extern nng_err nni_http_handler_init_redirect(
    nni_http_handler **, const char *, nng_http_status, const char *);

extern void nni_http_handler_fini(nni_http_handler *);

extern void nni_http_handler_collect_body(nni_http_handler *, bool, size_t);

extern void nni_http_handler_set_tree(nni_http_handler *);

extern void nni_http_handler_set_host(nni_http_handler *, const char *);

extern void nni_http_handler_set_method(nni_http_handler *, const char *);

extern void nni_http_handler_set_data(nni_http_handler *, void *, nni_cb);

extern const char *nni_http_handler_get_uri(nni_http_handler *);

extern nng_err nni_http_client_init(nni_http_client **, const nng_url *);
extern void    nni_http_client_fini(nni_http_client *);

extern nng_err nni_http_client_set_tls(
    nni_http_client *, struct nng_tls_config *);

extern nng_err nni_http_client_get_tls(
    nni_http_client *, struct nng_tls_config **);

extern nng_err nni_http_client_bind(nni_http_client *, const nng_sockaddr *);

extern int nni_http_client_set(
    nni_http_client *, const char *, const void *buf, size_t, nni_type);
extern int nni_http_client_get(
    nni_http_client *, const char *, void *, size_t *, nni_type);

extern void nni_http_client_connect(nni_http_client *, nng_aio *);

extern void nni_http_transact_conn(nni_http_conn *, nng_aio *);

extern void nni_http_transact(
    nni_http_client *, nni_http_req *, nni_http_res *, nng_aio *);

extern const char *nni_http_stream_scheme(const char *);

extern nng_err nni_http_stream_url(nng_url *, const nng_url *, char *, size_t);

extern bool nni_http_res_sent(nni_http_conn *conn);

extern const char *nni_http_get_version(nng_http *conn);
extern int         nni_http_set_version(nng_http *conn, const char *vers);

extern void        nni_http_set_method(nng_http *conn, const char *method);
extern const char *nni_http_get_method(nng_http *conn);

extern void nni_http_set_status(
    nng_http *conn, nng_http_status status, const char *reason);

extern nng_http_status nni_http_get_status(nng_http *);
extern const char     *nni_http_get_reason(nng_http *);

extern nng_err nni_http_set_error(nng_http *conn, nng_http_status status,
    const char *reason, const char *body);

extern nng_err nni_http_set_redirect(nng_http *conn, nng_http_status status,
    const char *reason, const char *dest);

extern nng_err nni_http_set_uri(
    nng_http *conn, const char *uri, const char *query);
extern const char *nni_http_get_uri(nng_http *conn);

extern void nni_http_set_host(nng_http *conn, const char *);
extern void nni_http_set_content_type(nng_http *conn, const char *);
extern void nni_http_conn_reset(nng_http *conn);

extern void nni_http_set_static_header(
    nng_http *conn, nni_http_header *header, const char *key, const char *val);

extern bool nni_http_parsed(nng_http *conn);

#endif
