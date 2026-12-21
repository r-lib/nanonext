//
// Copyright 2026 Staysail Systems, Inc. <info@staysail.tech>
// Copyright 2018 Capitar IT Group BV <info@capitar.com>
//
// This software is supplied under the terms of the MIT License, a
// copy of which should be located in the distribution where this
// file was obtained (LICENSE.txt).  A copy of the license may also be
// found online at https://opensource.org/licenses/MIT.
//

#ifndef NNG_NNG_H
#define NNG_NNG_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#ifndef NNG_DECL
#if defined(_WIN32) && !defined(NNG_STATIC_LIB)
#if defined(NNG_SHARED_LIB)
#define NNG_DECL __declspec(dllexport)
#else
#define NNG_DECL __declspec(dllimport)
#endif
#else
#if defined(NNG_SHARED_LIB) && defined(NNG_HIDDEN_VISIBILITY)
#define NNG_DECL __attribute__((visibility("default")))
#else
#define NNG_DECL extern
#endif
#endif
#endif

#ifndef NNG_DEPRECATED
#if defined(__GNUC__) || defined(__clang__)
#define NNG_DEPRECATED __attribute__((deprecated))
#else
#define NNG_DEPRECATED
#endif
#endif

#define NNG_MAJOR_VERSION 2
#define NNG_MINOR_VERSION 2
#define NNG_PATCH_VERSION 0

#define NNG_RELEASE_SUFFIX "dev"

#define NNG_MAXADDRLEN (128)

#define NNG_PROTOCOL_NUMBER(maj, min) (((maj) * 16) + (min))

typedef struct nng_ctx_s {
	uint32_t id;
} nng_ctx;

typedef struct nng_dialer_s {
	uint32_t id;
} nng_dialer;

typedef struct nng_listener_s {
	uint32_t id;
} nng_listener;

typedef struct nng_pipe_s {
	uint32_t id;
} nng_pipe;

typedef struct nng_socket_s {
	uint32_t id;
} nng_socket;

typedef int32_t nng_duration;

typedef uint64_t nng_time;

typedef enum {
	NNG_OK           = 0,
	NNG_EINTR        = 1,
	NNG_ENOMEM       = 2,
	NNG_EINVAL       = 3,
	NNG_EBUSY        = 4,
	NNG_ETIMEDOUT    = 5,
	NNG_ECONNREFUSED = 6,
	NNG_ECLOSED      = 7,
	NNG_EAGAIN       = 8,
	NNG_ENOTSUP      = 9,
	NNG_EADDRINUSE   = 10,
	NNG_ESTATE       = 11,
	NNG_ENOENT       = 12,
	NNG_EPROTO       = 13,
	NNG_EUNREACHABLE = 14,
	NNG_EADDRINVAL   = 15,
	NNG_EPERM        = 16,
	NNG_EMSGSIZE     = 17,
	NNG_ECONNABORTED = 18,
	NNG_ECONNRESET   = 19,
	NNG_ECANCELED    = 20,
	NNG_ENOFILES     = 21,
	NNG_ENOSPC       = 22,
	NNG_EEXIST       = 23,
	NNG_EREADONLY    = 24,
	NNG_EWRITEONLY   = 25,
	NNG_ECRYPTO      = 26,
	NNG_EPEERAUTH    = 27,
	NNG_EBADTYPE     = 30,
	NNG_ECONNSHUT    = 31,
	NNG_ESTOPPED     = 999,
	NNG_EINTERNAL    = 1000,
	NNG_ESYSERR      = 0x10000000,
	NNG_ETRANERR     = 0x20000000
} nng_err;

typedef struct nng_msg  nng_msg;
typedef struct nng_stat nng_stat;
typedef struct nng_aio  nng_aio;

typedef struct nng_url nng_url;

typedef struct nng_tls_config nng_tls_config;

typedef struct nng_tls_cert_s nng_tls_cert;

#define NNG_PIPE_INITIALIZER { 0 }
#define NNG_SOCKET_INITIALIZER { 0 }
#define NNG_DIALER_INITIALIZER { 0 }
#define NNG_LISTENER_INITIALIZER { 0 }
#define NNG_CTX_INITIALIZER { 0 }

struct nng_sockaddr_inproc {
	uint16_t sa_family;
	char     sa_name[NNG_MAXADDRLEN];
};

struct nng_sockaddr_path {
	uint16_t sa_family;
	char     sa_path[NNG_MAXADDRLEN];
};

struct nng_sockaddr_in6 {
	uint16_t sa_family;
	uint16_t sa_port;
	uint32_t sa_scope;
	uint8_t  sa_addr[16];
};

struct nng_sockaddr_in {
	uint16_t sa_family;
	uint16_t sa_port;
	uint32_t sa_addr;
};

struct nng_sockaddr_abstract {
	uint16_t sa_family;
	uint16_t sa_len;
	uint8_t  sa_name[107];
};

struct nng_sockaddr_storage {
	uint16_t sa_family;
	uint64_t sa_pad[16];
};

typedef struct nng_sockaddr_inproc   nng_sockaddr_inproc;
typedef struct nng_sockaddr_path     nng_sockaddr_path;
typedef struct nng_sockaddr_path     nng_sockaddr_ipc;
typedef struct nng_sockaddr_in       nng_sockaddr_in;
typedef struct nng_sockaddr_in6      nng_sockaddr_in6;
typedef struct nng_sockaddr_abstract nng_sockaddr_abstract;
typedef struct nng_sockaddr_storage  nng_sockaddr_storage;

typedef union nng_sockaddr {
	uint16_t              s_family;
	nng_sockaddr_ipc      s_ipc;
	nng_sockaddr_inproc   s_inproc;
	nng_sockaddr_in6      s_in6;
	nng_sockaddr_in       s_in;
	nng_sockaddr_abstract s_abstract;
	nng_sockaddr_storage  s_storage;
} nng_sockaddr;

enum nng_sockaddr_family {
	NNG_AF_UNSPEC   = 0,
	NNG_AF_INPROC   = 1,
	NNG_AF_IPC      = 2,
	NNG_AF_INET     = 3,
	NNG_AF_INET6    = 4,
	NNG_AF_ABSTRACT = 5
};

typedef struct nng_iov {
	void  *iov_buf;
	size_t iov_len;
} nng_iov;

#define NNG_DURATION_INFINITE (-1)
#define NNG_DURATION_DEFAULT (-2)
#define NNG_DURATION_ZERO (0)

NNG_DECL int nng_socket_close(nng_socket);

NNG_DECL int nng_socket_id(nng_socket);

NNG_DECL int nng_socket_set_bool(nng_socket, const char *, bool);
NNG_DECL int nng_socket_set_int(nng_socket, const char *, int);
NNG_DECL int nng_socket_set_size(nng_socket, const char *, size_t);
NNG_DECL int nng_socket_set_ms(nng_socket, const char *, nng_duration);

NNG_DECL int nng_socket_get_bool(nng_socket, const char *, bool *);
NNG_DECL int nng_socket_get_int(nng_socket, const char *, int *);
NNG_DECL int nng_socket_get_size(nng_socket, const char *, size_t *);
NNG_DECL int nng_socket_get_ms(nng_socket, const char *, nng_duration *);

NNG_DECL int nng_socket_get_recv_poll_fd(nng_socket id, int *fdp);
NNG_DECL int nng_socket_get_send_poll_fd(nng_socket id, int *fdp);

NNG_DECL int nng_socket_proto_id(nng_socket id, uint16_t *idp);
NNG_DECL int nng_socket_peer_id(nng_socket id, uint16_t *idp);
NNG_DECL int nng_socket_proto_name(nng_socket id, const char **namep);
NNG_DECL int nng_socket_peer_name(nng_socket id, const char **namep);
NNG_DECL int nng_socket_raw(nng_socket id, bool *rawp);

#define NNG_MAXADDRSTRLEN (NNG_MAXADDRLEN + 16)
NNG_DECL const char *nng_str_sockaddr(
    const nng_sockaddr *sa, char *buf, size_t bufsz);

NNG_DECL uint32_t nng_sockaddr_port(const nng_sockaddr *sa);

NNG_DECL bool nng_sockaddr_equal(
    const nng_sockaddr *sa1, const nng_sockaddr *sa2);

NNG_DECL uint64_t nng_sockaddr_hash(const nng_sockaddr *sa);

typedef enum {
	NNG_PIPE_EV_NONE,
	NNG_PIPE_EV_ADD_PRE,
	NNG_PIPE_EV_ADD_POST,
	NNG_PIPE_EV_REM_POST,
	NNG_PIPE_EV_NUM,
} nng_pipe_ev;

typedef void (*nng_pipe_cb)(nng_pipe, nng_pipe_ev, void *);

NNG_DECL nng_err nng_pipe_notify(nng_socket, nng_pipe_ev, nng_pipe_cb, void *);

NNG_DECL int nng_listen(nng_socket, const char *, nng_listener *, int);
NNG_DECL int nng_listen_url(nng_socket, const nng_url *, nng_listener *, int);

NNG_DECL int nng_dial(nng_socket, const char *, nng_dialer *, int);
NNG_DECL int nng_dial_url(nng_socket, const nng_url *url, nng_dialer *, int);

NNG_DECL int nng_dialer_create(nng_dialer *, nng_socket, const char *);
NNG_DECL int nng_dialer_create_url(nng_dialer *, nng_socket, const nng_url *);

NNG_DECL int nng_listener_create(nng_listener *, nng_socket, const char *);
NNG_DECL int nng_listener_create_url(
    nng_listener *, nng_socket, const nng_url *);

NNG_DECL int nng_dialer_start(nng_dialer, int);

NNG_DECL int nng_dialer_bind(nng_dialer, const nng_sockaddr *);

NNG_DECL void nng_dialer_start_aio(nng_dialer, int, nng_aio *);

NNG_DECL int nng_listener_start(nng_listener, int);

NNG_DECL int nng_dialer_close(nng_dialer);

NNG_DECL int nng_listener_close(nng_listener);

NNG_DECL int nng_dialer_id(nng_dialer);

NNG_DECL int nng_listener_id(nng_listener);

NNG_DECL int nng_dialer_set_bool(nng_dialer, const char *, bool);
NNG_DECL int nng_dialer_set_int(nng_dialer, const char *, int);
NNG_DECL int nng_dialer_set_size(nng_dialer, const char *, size_t);
NNG_DECL int nng_dialer_set_uint64(nng_dialer, const char *, uint64_t);
NNG_DECL int nng_dialer_set_string(nng_dialer, const char *, const char *);
NNG_DECL int nng_dialer_set_ms(nng_dialer, const char *, nng_duration);
NNG_DECL int nng_dialer_set_tls(nng_dialer, nng_tls_config *);

NNG_DECL int nng_dialer_get_bool(nng_dialer, const char *, bool *);
NNG_DECL int nng_dialer_get_int(nng_dialer, const char *, int *);
NNG_DECL int nng_dialer_get_size(nng_dialer, const char *, size_t *);
NNG_DECL int nng_dialer_get_uint64(nng_dialer, const char *, uint64_t *);
NNG_DECL int nng_dialer_get_string(nng_dialer, const char *, const char **);
NNG_DECL int nng_dialer_get_ms(nng_dialer, const char *, nng_duration *);
NNG_DECL int nng_dialer_get_tls(nng_dialer, nng_tls_config **);
NNG_DECL int nng_dialer_get_url(nng_dialer id, const nng_url **urlp);

NNG_DECL int nng_listener_set_bool(nng_listener, const char *, bool);
NNG_DECL int nng_listener_set_int(nng_listener, const char *, int);
NNG_DECL int nng_listener_set_size(nng_listener, const char *, size_t);
NNG_DECL int nng_listener_set_uint64(nng_listener, const char *, uint64_t);
NNG_DECL int nng_listener_set_string(nng_listener, const char *, const char *);
NNG_DECL int nng_listener_set_ms(nng_listener, const char *, nng_duration);
NNG_DECL int nng_listener_set_tls(nng_listener, nng_tls_config *);
NNG_DECL int nng_listener_set_security_descriptor(nng_listener, void *);
NNG_DECL int nng_listener_get_url(nng_listener id, const nng_url **urlp);

NNG_DECL int nng_listener_get_bool(nng_listener, const char *, bool *);
NNG_DECL int nng_listener_get_int(nng_listener, const char *, int *);
NNG_DECL int nng_listener_get_size(nng_listener, const char *, size_t *);
NNG_DECL int nng_listener_get_uint64(nng_listener, const char *, uint64_t *);
NNG_DECL int nng_listener_get_string(
    nng_listener, const char *, const char **);
NNG_DECL int nng_listener_get_ms(nng_listener, const char *, nng_duration *);
NNG_DECL int nng_listener_get_tls(nng_listener, nng_tls_config **);

NNG_DECL const char *nng_strerror(nng_err);

NNG_DECL int nng_send(nng_socket, const void *, size_t, int);

NNG_DECL int nng_recv(nng_socket, void *, size_t *, int);

NNG_DECL int nng_sendmsg(nng_socket, nng_msg *, int);

NNG_DECL int nng_recvmsg(nng_socket, nng_msg **, int);

NNG_DECL void nng_socket_send(nng_socket, nng_aio *);

NNG_DECL void nng_socket_recv(nng_socket, nng_aio *);

NNG_DECL int nng_ctx_open(nng_ctx *, nng_socket);

NNG_DECL int nng_ctx_close(nng_ctx);

NNG_DECL int nng_ctx_id(nng_ctx);

NNG_DECL void nng_ctx_recv(nng_ctx, nng_aio *);

NNG_DECL int nng_ctx_recvmsg(nng_ctx, nng_msg **, int);

NNG_DECL void nng_ctx_send(nng_ctx, nng_aio *);

NNG_DECL int nng_ctx_sendmsg(nng_ctx, nng_msg *, int);

NNG_DECL int nng_ctx_get_bool(nng_ctx, const char *, bool *);
NNG_DECL int nng_ctx_get_int(nng_ctx, const char *, int *);
NNG_DECL int nng_ctx_get_size(nng_ctx, const char *, size_t *);
NNG_DECL int nng_ctx_get_ms(nng_ctx, const char *, nng_duration *);

NNG_DECL int nng_ctx_set(nng_ctx, const char *, const void *, size_t);
NNG_DECL int nng_ctx_set_bool(nng_ctx, const char *, bool);
NNG_DECL int nng_ctx_set_int(nng_ctx, const char *, int);
NNG_DECL int nng_ctx_set_size(nng_ctx, const char *, size_t);
NNG_DECL int nng_ctx_set_ms(nng_ctx, const char *, nng_duration);

NNG_DECL void *nng_alloc(size_t);

NNG_DECL void nng_free(void *, size_t);

NNG_DECL char *nng_strdup(const char *);

NNG_DECL void nng_strfree(char *);

NNG_DECL nng_err nng_aio_alloc(nng_aio **, void (*)(void *), void *);

NNG_DECL void nng_aio_free(nng_aio *);

NNG_DECL void nng_aio_reap(nng_aio *);

NNG_DECL void nng_aio_stop(nng_aio *);

NNG_DECL nng_err nng_aio_result(nng_aio *);

NNG_DECL size_t nng_aio_count(nng_aio *);

NNG_DECL void nng_aio_cancel(nng_aio *);

NNG_DECL void nng_aio_abort(nng_aio *, nng_err);

NNG_DECL void nng_aio_wait(nng_aio *);

NNG_DECL bool nng_aio_busy(nng_aio *);

NNG_DECL void nng_aio_set_msg(nng_aio *, nng_msg *);

NNG_DECL nng_msg *nng_aio_get_msg(nng_aio *);

NNG_DECL nng_err nng_aio_set_input(nng_aio *, unsigned, void *);

NNG_DECL void *nng_aio_get_input(nng_aio *, unsigned);

NNG_DECL nng_err nng_aio_set_output(nng_aio *, unsigned, void *);

NNG_DECL void *nng_aio_get_output(nng_aio *, unsigned);

NNG_DECL void nng_aio_set_timeout(nng_aio *, nng_duration);

NNG_DECL void nng_aio_set_expire(nng_aio *, nng_time);

NNG_DECL nng_err nng_aio_set_iov(nng_aio *, unsigned, const nng_iov *);

NNG_DECL void nng_aio_reset(nng_aio *);

NNG_DECL void nng_aio_finish(nng_aio *, nng_err);

typedef void (*nng_aio_cancelfn)(nng_aio *, void *, nng_err);
NNG_DECL bool nng_aio_start(nng_aio *, nng_aio_cancelfn, void *);

NNG_DECL void nng_aio_skip_callback(nng_aio *, bool *);

NNG_DECL void nng_sleep_aio(nng_duration, nng_aio *);

NNG_DECL int      nng_msg_alloc(nng_msg **, size_t);
NNG_DECL void     nng_msg_free(nng_msg *);
NNG_DECL int      nng_msg_realloc(nng_msg *, size_t);
NNG_DECL int      nng_msg_reserve(nng_msg *, size_t);
NNG_DECL size_t   nng_msg_capacity(nng_msg *);
NNG_DECL void    *nng_msg_header(nng_msg *);
NNG_DECL size_t   nng_msg_header_len(const nng_msg *);
NNG_DECL void    *nng_msg_body(nng_msg *);
NNG_DECL size_t   nng_msg_len(const nng_msg *);
NNG_DECL int      nng_msg_append(nng_msg *, const void *, size_t);
NNG_DECL int      nng_msg_insert(nng_msg *, const void *, size_t);
NNG_DECL int      nng_msg_trim(nng_msg *, size_t);
NNG_DECL int      nng_msg_chop(nng_msg *, size_t);
NNG_DECL int      nng_msg_header_append(nng_msg *, const void *, size_t);
NNG_DECL int      nng_msg_header_insert(nng_msg *, const void *, size_t);
NNG_DECL int      nng_msg_header_trim(nng_msg *, size_t);
NNG_DECL int      nng_msg_header_chop(nng_msg *, size_t);
NNG_DECL int      nng_msg_header_append_u16(nng_msg *, uint16_t);
NNG_DECL int      nng_msg_header_append_u32(nng_msg *, uint32_t);
NNG_DECL int      nng_msg_header_append_u64(nng_msg *, uint64_t);
NNG_DECL int      nng_msg_header_insert_u16(nng_msg *, uint16_t);
NNG_DECL int      nng_msg_header_insert_u32(nng_msg *, uint32_t);
NNG_DECL int      nng_msg_header_insert_u64(nng_msg *, uint64_t);
NNG_DECL int      nng_msg_header_chop_u16(nng_msg *, uint16_t *);
NNG_DECL int      nng_msg_header_chop_u32(nng_msg *, uint32_t *);
NNG_DECL int      nng_msg_header_chop_u64(nng_msg *, uint64_t *);
NNG_DECL int      nng_msg_header_trim_u16(nng_msg *, uint16_t *);
NNG_DECL int      nng_msg_header_trim_u32(nng_msg *, uint32_t *);
NNG_DECL int      nng_msg_header_trim_u64(nng_msg *, uint64_t *);
NNG_DECL int      nng_msg_append_u16(nng_msg *, uint16_t);
NNG_DECL int      nng_msg_append_u32(nng_msg *, uint32_t);
NNG_DECL int      nng_msg_append_u64(nng_msg *, uint64_t);
NNG_DECL int      nng_msg_insert_u16(nng_msg *, uint16_t);
NNG_DECL int      nng_msg_insert_u32(nng_msg *, uint32_t);
NNG_DECL int      nng_msg_insert_u64(nng_msg *, uint64_t);
NNG_DECL int      nng_msg_chop_u16(nng_msg *, uint16_t *);
NNG_DECL int      nng_msg_chop_u32(nng_msg *, uint32_t *);
NNG_DECL int      nng_msg_chop_u64(nng_msg *, uint64_t *);
NNG_DECL int      nng_msg_trim_u16(nng_msg *, uint16_t *);
NNG_DECL int      nng_msg_trim_u32(nng_msg *, uint32_t *);
NNG_DECL int      nng_msg_trim_u64(nng_msg *, uint64_t *);
NNG_DECL int      nng_msg_dup(nng_msg **, const nng_msg *);
NNG_DECL void     nng_msg_clear(nng_msg *);
NNG_DECL void     nng_msg_header_clear(nng_msg *);
NNG_DECL void     nng_msg_set_pipe(nng_msg *, nng_pipe);
NNG_DECL nng_pipe nng_msg_get_pipe(const nng_msg *);

NNG_DECL nng_err nng_pipe_get_bool(nng_pipe, const char *, bool *);
NNG_DECL nng_err nng_pipe_get_int(nng_pipe, const char *, int *);
NNG_DECL nng_err nng_pipe_get_ms(nng_pipe, const char *, nng_duration *);
NNG_DECL nng_err nng_pipe_get_size(nng_pipe, const char *, size_t *);
NNG_DECL nng_err nng_pipe_get_string(nng_pipe, const char *, const char **);
NNG_DECL nng_err nng_pipe_get_strdup(nng_pipe, const char *, char **);
NNG_DECL nng_err nng_pipe_get_strcpy(nng_pipe, const char *, char *, size_t);
NNG_DECL nng_err nng_pipe_get_strlen(nng_pipe, const char *, size_t *);
NNG_DECL nng_err nng_pipe_get_scheme(nng_pipe, const char **);
NNG_DECL nng_err nng_pipe_peer_addr(nng_pipe, nng_sockaddr *);
NNG_DECL nng_err nng_pipe_self_addr(nng_pipe, nng_sockaddr *);
NNG_DECL nng_err nng_pipe_peer_cert(nng_pipe, nng_tls_cert **);

NNG_DECL nng_err      nng_pipe_close(nng_pipe);
NNG_DECL int          nng_pipe_id(nng_pipe);
NNG_DECL nng_socket   nng_pipe_socket(nng_pipe);
NNG_DECL nng_dialer   nng_pipe_dialer(nng_pipe);
NNG_DECL nng_listener nng_pipe_listener(nng_pipe);

#define NNG_FLAG_NONBLOCK 2u

#define NNG_OPT_RECVBUF "recv-buffer"
#define NNG_OPT_SENDBUF "send-buffer"
#define NNG_OPT_RECVTIMEO "recv-timeout"
#define NNG_OPT_SENDTIMEO "send-timeout"
#define NNG_OPT_MAXTTL "ttl-max"
#define NNG_OPT_RECVMAXSZ "recv-size-max"
#define NNG_OPT_RECONNMINT "reconnect-time-min"
#define NNG_OPT_RECONNMAXT "reconnect-time-max"

#define NNG_OPT_TLS_VERIFIED "tls-verified"

#define NNG_OPT_TLS_PEER_CN "tls-peer-cn"

#define NNG_OPT_TCP_NODELAY "tcp-nodelay"

#define NNG_OPT_TCP_KEEPALIVE "tcp-keepalive"

#define NNG_OPT_BOUND_PORT "bound-port"

#define NNG_OPT_UDP_COPY_MAX "udp:copy-max"

#define NNG_OPT_UDP_CONN_RETRY "udp:conn-retry"

#define NNG_OPT_UDP_CONN_EXPIRE "udp:conn-expire"

#define NNG_OPT_UDP_MAX_PEERS "udp:max-peers"

#define NNG_OPT_DTLS_CONN_RATE "dtls:conn-rate"

#define NNG_OPT_IPC_PERMISSIONS "ipc:permissions"

#define NNG_OPT_IPC_OWNER "ipc:owner"
#define NNG_OPT_IPC_GROUP "ipc:group"

#define NNG_OPT_PEER_UID "ipc:peer-uid"
#define NNG_OPT_IPC_PEER_UID NNG_OPT_PEER_UID

#define NNG_OPT_PEER_GID "ipc:peer-gid"
#define NNG_OPT_IPC_PEER_GID NNG_OPT_PEER_GID

#define NNG_OPT_PEER_PID "ipc:peer-pid"
#define NNG_OPT_IPC_PEER_PID NNG_OPT_PEER_PID

#define NNG_OPT_PEER_ZONEID "ipc:peer-zoneid"
#define NNG_OPT_IPC_PEER_ZONEID NNG_OPT_PEER_ZONEID

#define NNG_OPT_WS_HEADER "ws:header:"

#define NNG_OPT_WS_HEADER_NEXT "ws:hdr-next"
#define NNG_OPT_WS_HEADER_RESET "ws:hdr-reset"
#define NNG_OPT_WS_HEADER_KEY "ws:hdr-key"
#define NNG_OPT_WS_HEADER_VALUE "ws:hdr-val"

#define NNG_OPT_WS_REQUEST_URI "ws:request-uri"

#define NNG_OPT_WS_TREE "ws:tree"

#define NNG_OPT_WS_SENDMAXFRAME "ws:txframe-max"

#define NNG_OPT_WS_RECVMAXFRAME "ws:rxframe-max"

#define NNG_OPT_WS_PROTOCOL "ws:protocol"

#define NNG_OPT_WS_FOLLOW_REDIRECTS "ws:follow-redirects"

#define NNG_OPT_WS_SEND_TEXT "ws:send-text"

#define NNG_OPT_WS_RECV_TEXT "ws:recv-text"

#define NNG_OPT_SOCKET_FD "socket:fd"

#define NNG_OPT_LISTEN_FD "listen-fd"

NNG_DECL int nng_stats_get(nng_stat **);

NNG_DECL void nng_stats_free(nng_stat *);

NNG_DECL void nng_stats_dump(const nng_stat *);

NNG_DECL const nng_stat *nng_stat_next(const nng_stat *);

NNG_DECL const nng_stat *nng_stat_child(const nng_stat *);

NNG_DECL const char *nng_stat_name(const nng_stat *);

NNG_DECL int nng_stat_type(const nng_stat *);

NNG_DECL const nng_stat *nng_stat_find(const nng_stat *, const char *);

NNG_DECL const nng_stat *nng_stat_find_socket(const nng_stat *, nng_socket);

NNG_DECL const nng_stat *nng_stat_find_dialer(const nng_stat *, nng_dialer);

NNG_DECL const nng_stat *nng_stat_find_listener(
    const nng_stat *, nng_listener);

enum nng_stat_type_enum {
	NNG_STAT_SCOPE   = 0,
	NNG_STAT_LEVEL   = 1,
	NNG_STAT_COUNTER = 2,
	NNG_STAT_STRING  = 3,
	NNG_STAT_BOOLEAN = 4,
	NNG_STAT_ID      = 5,
};

NNG_DECL int nng_stat_unit(const nng_stat *);

enum nng_unit_enum {
	NNG_UNIT_NONE     = 0,
	NNG_UNIT_BYTES    = 1,
	NNG_UNIT_MESSAGES = 2,
	NNG_UNIT_MILLIS   = 3,
	NNG_UNIT_EVENTS   = 4
};

NNG_DECL uint64_t nng_stat_value(const nng_stat *);

NNG_DECL bool nng_stat_bool(const nng_stat *);

NNG_DECL const char *nng_stat_string(const nng_stat *);

NNG_DECL const char *nng_stat_desc(const nng_stat *);

NNG_DECL uint64_t nng_stat_timestamp(const nng_stat *);

NNG_DECL nng_err nng_device(nng_socket, nng_socket);

NNG_DECL void nng_device_aio(nng_aio *, nng_socket, nng_socket);

NNG_DECL nng_err nng_url_parse(nng_url **, const char *);

NNG_DECL void nng_url_free(nng_url *);

NNG_DECL nng_err nng_url_clone(nng_url **, const nng_url *);

NNG_DECL int nng_url_sprintf(char *, size_t, const nng_url *);

NNG_DECL const char *nng_url_scheme(const nng_url *);

NNG_DECL uint32_t nng_url_port(const nng_url *);

NNG_DECL void nng_url_resolve_port(nng_url *url, uint32_t port);

NNG_DECL const char *nng_url_hostname(const nng_url *);

NNG_DECL const char *nng_url_userinfo(const nng_url *);

NNG_DECL const char *nng_url_path(const nng_url *);

NNG_DECL const char *nng_url_query(const nng_url *);

NNG_DECL const char *nng_url_fragment(const nng_url *);

NNG_DECL const char *nng_version(void);

typedef struct nng_stream          nng_stream;
typedef struct nng_stream_dialer   nng_stream_dialer;
typedef struct nng_stream_listener nng_stream_listener;

NNG_DECL void    nng_stream_free(nng_stream *);
NNG_DECL void    nng_stream_close(nng_stream *);
NNG_DECL void    nng_stream_stop(nng_stream *);
NNG_DECL void    nng_stream_send(nng_stream *, nng_aio *);
NNG_DECL void    nng_stream_recv(nng_stream *, nng_aio *);
NNG_DECL nng_err nng_stream_get_bool(nng_stream *, const char *, bool *);
NNG_DECL nng_err nng_stream_get_int(nng_stream *, const char *, int *);
NNG_DECL nng_err nng_stream_get_ms(nng_stream *, const char *, nng_duration *);
NNG_DECL nng_err nng_stream_get_size(nng_stream *, const char *, size_t *);
NNG_DECL nng_err nng_stream_get_uint64(nng_stream *, const char *, uint64_t *);
NNG_DECL nng_err nng_stream_get_string(
    nng_stream *, const char *, const char **);
NNG_DECL const nng_sockaddr *nng_stream_peer_addr(nng_stream *);
NNG_DECL const nng_sockaddr *nng_stream_self_addr(nng_stream *);
NNG_DECL nng_err nng_stream_peer_cert(nng_stream *, nng_tls_cert **);

NNG_DECL nng_err nng_stream_dialer_alloc(nng_stream_dialer **, const char *);
NNG_DECL nng_err nng_stream_dialer_alloc_url(
    nng_stream_dialer **, const nng_url *);
NNG_DECL void    nng_stream_dialer_free(nng_stream_dialer *);
NNG_DECL void    nng_stream_dialer_close(nng_stream_dialer *);
NNG_DECL void    nng_stream_dialer_stop(nng_stream_dialer *);
NNG_DECL void    nng_stream_dialer_dial(nng_stream_dialer *, nng_aio *);
NNG_DECL nng_err nng_stream_dialer_bind(
    nng_stream_dialer *, const nng_sockaddr *);
NNG_DECL nng_err nng_stream_dialer_get_bool(
    nng_stream_dialer *, const char *, bool *);
NNG_DECL nng_err nng_stream_dialer_get_int(
    nng_stream_dialer *, const char *, int *);
NNG_DECL nng_err nng_stream_dialer_get_ms(
    nng_stream_dialer *, const char *, nng_duration *);
NNG_DECL nng_err nng_stream_dialer_get_size(
    nng_stream_dialer *, const char *, size_t *);
NNG_DECL nng_err nng_stream_dialer_get_uint64(
    nng_stream_dialer *, const char *, uint64_t *);
NNG_DECL nng_err nng_stream_dialer_get_string(
    nng_stream_dialer *, const char *, const char **);
NNG_DECL nng_err nng_stream_dialer_set_bool(
    nng_stream_dialer *, const char *, bool);
NNG_DECL nng_err nng_stream_dialer_set_int(
    nng_stream_dialer *, const char *, int);
NNG_DECL nng_err nng_stream_dialer_set_ms(
    nng_stream_dialer *, const char *, nng_duration);
NNG_DECL nng_err nng_stream_dialer_set_size(
    nng_stream_dialer *, const char *, size_t);
NNG_DECL nng_err nng_stream_dialer_set_uint64(
    nng_stream_dialer *, const char *, uint64_t);
NNG_DECL nng_err nng_stream_dialer_set_string(
    nng_stream_dialer *, const char *, const char *);

NNG_DECL nng_err nng_stream_dialer_get_tls(
    nng_stream_dialer *, nng_tls_config **);
NNG_DECL nng_err nng_stream_dialer_set_tls(
    nng_stream_dialer *, nng_tls_config *);

NNG_DECL nng_err nng_stream_listener_alloc(
    nng_stream_listener **, const char *);
NNG_DECL nng_err nng_stream_listener_alloc_url(
    nng_stream_listener **, const nng_url *);
NNG_DECL void    nng_stream_listener_free(nng_stream_listener *);
NNG_DECL void    nng_stream_listener_close(nng_stream_listener *);
NNG_DECL void    nng_stream_listener_stop(nng_stream_listener *);
NNG_DECL nng_err nng_stream_listener_listen(nng_stream_listener *);
NNG_DECL void    nng_stream_listener_accept(nng_stream_listener *, nng_aio *);
NNG_DECL nng_err nng_stream_listener_get_bool(
    nng_stream_listener *, const char *, bool *);
NNG_DECL nng_err nng_stream_listener_get_int(
    nng_stream_listener *, const char *, int *);
NNG_DECL nng_err nng_stream_listener_get_ms(
    nng_stream_listener *, const char *, nng_duration *);
NNG_DECL nng_err nng_stream_listener_get_size(
    nng_stream_listener *, const char *, size_t *);
NNG_DECL nng_err nng_stream_listener_get_uint64(
    nng_stream_listener *, const char *, uint64_t *);
NNG_DECL nng_err nng_stream_listener_get_string(
    nng_stream_listener *, const char *, const char **);
NNG_DECL nng_err nng_stream_listener_set_bool(
    nng_stream_listener *, const char *, bool);
NNG_DECL nng_err nng_stream_listener_set_int(
    nng_stream_listener *, const char *, int);
NNG_DECL nng_err nng_stream_listener_set_ms(
    nng_stream_listener *, const char *, nng_duration);
NNG_DECL nng_err nng_stream_listener_set_size(
    nng_stream_listener *, const char *, size_t);
NNG_DECL nng_err nng_stream_listener_set_uint64(
    nng_stream_listener *, const char *, uint64_t);
NNG_DECL nng_err nng_stream_listener_set_string(
    nng_stream_listener *, const char *, const char *);

NNG_DECL nng_err nng_stream_listener_get_tls(
    nng_stream_listener *, nng_tls_config **);
NNG_DECL nng_err nng_stream_listener_set_tls(
    nng_stream_listener *, nng_tls_config *);

NNG_DECL nng_err nng_stream_listener_set_security_descriptor(
    nng_stream_listener *, void *);

typedef struct nng_udp nng_udp;

NNG_DECL int nng_udp_open(nng_udp **udpp, nng_sockaddr *sa);

NNG_DECL void nng_udp_stop(nng_udp *udp);

NNG_DECL void nng_udp_close(nng_udp *udp);

NNG_DECL int nng_udp_sockname(nng_udp *udp, nng_sockaddr *sa);

NNG_DECL void nng_udp_send(nng_udp *udp, nng_aio *aio);

NNG_DECL void nng_udp_recv(nng_udp *udp, nng_aio *aio);

NNG_DECL int nng_udp_multicast_membership(
    nng_udp *udp, nng_sockaddr *sa, bool join);

typedef struct {
	int16_t num_task_threads;

	int16_t max_task_threads;

	int16_t num_expire_threads;

	int16_t max_expire_threads;

	int16_t num_poller_threads;

	int16_t max_poller_threads;

	int16_t num_resolver_threads;

	void *(*malloc_fn)(size_t);
	void *(*calloc_fn)(size_t, size_t);
	void (*free_fn)(void *, size_t);
} nng_init_params;

NNG_DECL nng_err nng_init(const nng_init_params *params);

NNG_DECL void nng_fini(void);

typedef enum nng_log_level {
	NNG_LOG_NONE   = 0,
	NNG_LOG_ERR    = 3,
	NNG_LOG_WARN   = 4,
	NNG_LOG_NOTICE = 5,
	NNG_LOG_INFO   = 6,
	NNG_LOG_DEBUG  = 7
} nng_log_level;

typedef enum nng_log_facility {
	NNG_LOG_USER   = 1,
	NNG_LOG_DAEMON = 3,
	NNG_LOG_AUTH   = 10,
	NNG_LOG_LOCAL0 = 16,
	NNG_LOG_LOCAL1 = 17,
	NNG_LOG_LOCAL2 = 18,
	NNG_LOG_LOCAL3 = 19,
	NNG_LOG_LOCAL4 = 20,
	NNG_LOG_LOCAL5 = 21,
	NNG_LOG_LOCAL6 = 22,
	NNG_LOG_LOCAL7 = 23,
} nng_log_facility;

typedef void (*nng_logger)(nng_log_level level, nng_log_facility facility,
    const char *msgid, const char *msg);

NNG_DECL void nng_null_logger(
    nng_log_level, nng_log_facility, const char *, const char *);

NNG_DECL void nng_stderr_logger(
    nng_log_level, nng_log_facility, const char *, const char *);

NNG_DECL void nng_system_logger(
    nng_log_level, nng_log_facility, const char *, const char *);

NNG_DECL void nng_log_set_facility(nng_log_facility facility);

NNG_DECL void nng_log_set_level(nng_log_level level);

static inline nng_log_level nng_log_get_level(void) { return NNG_LOG_NONE; }

NNG_DECL void nng_log_set_logger(nng_logger logger);

static inline void nng_log_err(const char *msgid, const char *msg, ...) { (void) msgid; (void) msg; }
static inline void nng_log_warn(const char *msgid, const char *msg, ...) { (void) msgid; (void) msg; }
static inline void nng_log_notice(const char *msgid, const char *msg, ...) { (void) msgid; (void) msg; }
static inline void nng_log_info(const char *msgid, const char *msg, ...) { (void) msgid; (void) msg; }
static inline void nng_log_debug(const char *msgid, const char *msg, ...) { (void) msgid; (void) msg; }

static inline void nng_log_auth(nng_log_level level, const char *msgid, const char *msg, ...) { (void) level; (void) msgid; (void) msg; }

NNG_DECL nng_time nng_clock(void);

NNG_DECL void nng_msleep(nng_duration);

NNG_DECL uint32_t nng_random(void);

NNG_DECL nng_err nng_socket_pair(int[2]);

typedef struct nng_thread nng_thread;

NNG_DECL int nng_thread_create(nng_thread **, void (*)(void *), void *);

NNG_DECL void nng_thread_set_name(nng_thread *, const char *);

NNG_DECL void nng_thread_destroy(nng_thread *);

typedef struct nng_mtx nng_mtx;

NNG_DECL int nng_mtx_alloc(nng_mtx **);

NNG_DECL void nng_mtx_free(nng_mtx *);

NNG_DECL void nng_mtx_lock(nng_mtx *);

NNG_DECL void nng_mtx_unlock(nng_mtx *);

typedef struct nng_cv nng_cv;

NNG_DECL int nng_cv_alloc(nng_cv **, nng_mtx *);

NNG_DECL void nng_cv_free(nng_cv *);

NNG_DECL void nng_cv_wait(nng_cv *);

NNG_DECL int nng_cv_until(nng_cv *, nng_time);

NNG_DECL void nng_cv_wake(nng_cv *);

NNG_DECL void nng_cv_wake1(nng_cv *);

typedef enum nng_tls_mode {
	NNG_TLS_MODE_CLIENT = 0,
	NNG_TLS_MODE_SERVER = 1,
} nng_tls_mode;

typedef enum nng_tls_auth_mode {
	NNG_TLS_AUTH_MODE_NONE     = 0,
	NNG_TLS_AUTH_MODE_OPTIONAL = 1,
	NNG_TLS_AUTH_MODE_REQUIRED = 2,
} nng_tls_auth_mode;

typedef enum nng_tls_version {
	NNG_TLS_1_2 = 0x303,
	NNG_TLS_1_3 = 0x304
} nng_tls_version;

typedef enum nng_tls_group {
	NNG_TLS_GRP_SECP256R1          = 23,
	NNG_TLS_GRP_SECP384R1          = 24,
	NNG_TLS_GRP_SECP521R1          = 25,
	NNG_TLS_GRP_X25519             = 29,
	NNG_TLS_GRP_X448               = 30,
	NNG_TLS_GRP_FFDHE2048          = 256,
	NNG_TLS_GRP_FFDHE3072          = 257,
	NNG_TLS_GRP_FFDHE4096          = 258,
	NNG_TLS_GRP_FFDHE6144          = 259,
	NNG_TLS_GRP_FFDHE8192          = 260,
	NNG_TLS_GRP_SECP256R1MLKEM768  = 4587,
	NNG_TLS_GRP_X25519MLKEM768     = 4588,
	NNG_TLS_GRP_SECP384R1MLKEM1024 = 4589,
} nng_tls_group;

NNG_DECL int nng_tls_config_alloc(nng_tls_config **, nng_tls_mode);

NNG_DECL void nng_tls_config_hold(nng_tls_config *);

NNG_DECL void nng_tls_config_free(nng_tls_config *);

NNG_DECL int nng_tls_config_server_name(nng_tls_config *, const char *);

NNG_DECL int nng_tls_config_ca_chain(
    nng_tls_config *, const char *, const char *);

NNG_DECL int nng_tls_config_own_cert(
    nng_tls_config *, const char *, const char *, const char *);

NNG_DECL int nng_tls_config_key(nng_tls_config *, const uint8_t *, size_t);

NNG_DECL int nng_tls_config_pass(nng_tls_config *, const char *);

NNG_DECL int nng_tls_config_auth_mode(nng_tls_config *, nng_tls_auth_mode);

NNG_DECL int nng_tls_config_ca_file(nng_tls_config *, const char *);

NNG_DECL int nng_tls_config_cert_key_file(
    nng_tls_config *, const char *, const char *);

NNG_DECL int nng_tls_config_psk(
    nng_tls_config *, const char *, const uint8_t *, size_t);

NNG_DECL int nng_tls_config_version(
    nng_tls_config *, nng_tls_version, nng_tls_version);

NNG_DECL nng_err nng_tls_config_groups(
    nng_tls_config *, const nng_tls_group *, size_t);

NNG_DECL const char *nng_tls_engine_name(void);

NNG_DECL const char *nng_tls_engine_description(void);

NNG_DECL bool nng_tls_engine_fips_mode(void);

NNG_DECL nng_err nng_tls_cert_parse_pem(nng_tls_cert **, const char *, size_t);

NNG_DECL nng_err nng_tls_cert_parse_der(
    nng_tls_cert **, const uint8_t *, size_t);

NNG_DECL void nng_tls_cert_der(nng_tls_cert *cert, uint8_t *, size_t *);

NNG_DECL void nng_tls_cert_free(nng_tls_cert *);

NNG_DECL nng_err nng_tls_cert_subject(nng_tls_cert *, char **);
NNG_DECL nng_err nng_tls_cert_issuer(nng_tls_cert *, char **);
NNG_DECL nng_err nng_tls_cert_serial_number(nng_tls_cert *, char **);
NNG_DECL nng_err nng_tls_cert_subject_cn(nng_tls_cert *, char **);
NNG_DECL nng_err nng_tls_cert_next_alt(nng_tls_cert *, char **);
NNG_DECL nng_err nng_tls_cert_not_before(nng_tls_cert *, struct tm *);
NNG_DECL nng_err nng_tls_cert_not_after(nng_tls_cert *, struct tm *);

typedef struct nng_id_map_s nng_id_map;

#define NNG_MAP_RANDOM 1

NNG_DECL int nng_id_map_alloc(
    nng_id_map **map, uint64_t lo, uint64_t hi, int flags);
NNG_DECL void  nng_id_map_free(nng_id_map *map);
NNG_DECL void *nng_id_get(nng_id_map *, uint64_t);
NNG_DECL int   nng_id_set(nng_id_map *, uint64_t, void *);
NNG_DECL int   nng_id_alloc(nng_id_map *, uint64_t *, void *);
NNG_DECL int   nng_id_remove(nng_id_map *, uint64_t);
NNG_DECL bool  nng_id_visit(nng_id_map *, uint64_t *, void **, uint32_t *);

NNG_DECL int nng_bus0_open(nng_socket *);
NNG_DECL int nng_bus0_open_raw(nng_socket *);

NNG_DECL int nng_pair0_open(nng_socket *);
NNG_DECL int nng_pair0_open_raw(nng_socket *);

NNG_DECL int nng_pair1_open(nng_socket *);
NNG_DECL int nng_pair1_open_raw(nng_socket *);
NNG_DECL int nng_pair1_open_poly(nng_socket *);
#define NNG_OPT_PAIR1_POLY "pair1:polyamorous"

NNG_DECL int nng_pull0_open(nng_socket *);
NNG_DECL int nng_pull0_open_raw(nng_socket *);
NNG_DECL int nng_push0_open(nng_socket *);
NNG_DECL int nng_push0_open_raw(nng_socket *);

NNG_DECL int nng_pub0_open(nng_socket *);
NNG_DECL int nng_pub0_open_raw(nng_socket *);
NNG_DECL int nng_sub0_open(nng_socket *);
NNG_DECL int nng_sub0_open_raw(nng_socket *);
NNG_DECL int nng_sub0_socket_subscribe(
    nng_socket id, const void *buf, size_t sz);
NNG_DECL int nng_sub0_socket_unsubscribe(
    nng_socket id, const void *buf, size_t sz);
NNG_DECL int nng_sub0_ctx_subscribe(nng_ctx id, const void *buf, size_t sz);
NNG_DECL int nng_sub0_ctx_unsubscribe(nng_ctx id, const void *buf, size_t sz);
#define NNG_OPT_SUB_PREFNEW "sub:prefnew"

NNG_DECL int nng_rep0_open(nng_socket *);
NNG_DECL int nng_rep0_open_raw(nng_socket *);
NNG_DECL int nng_req0_open(nng_socket *);
NNG_DECL int nng_req0_open_raw(nng_socket *);
#define NNG_OPT_REQ_RESENDTIME "req:resend-time"
#define NNG_OPT_REQ_RESENDTICK "req:resend-tick"

NNG_DECL int nng_respondent0_open(nng_socket *);
NNG_DECL int nng_respondent0_open_raw(nng_socket *);
NNG_DECL int nng_surveyor0_open(nng_socket *);
NNG_DECL int nng_surveyor0_open_raw(nng_socket *);
#define NNG_OPT_SURVEYOR_SURVEYTIME "surveyor:survey-time"

#ifdef NNG1_TRANSITION
#define nng_nop() \
	do {      \
	} while (0)
#define nng_close(s) nng_socket_close(s)
#define nng_send_aio(s, a) nng_socket_send(s, a)
#define nng_recv_aio(s, a) nng_socket_recv(s, a)
#define nng_inproc_register() nng_nop()
#define nng_ipc_register() nng_nop()
#define nng_tls_register() nng_nop()
#define nng_ws_register() nng_nop()
#define nng_wss_register() nng_nop()
#define nng_zt_register() nng_nop()

#define nng_bus_open nng_bus0_open
#define nng_bus_open_raw nng_bus0_open_raw
#define nng_pair_open nng_pair1_open
#define nng_pair_open_raw nng_pair1_open_raw
#define nng_pull_open nng_pull0_open
#define nng_pull_open_raw nng_pull0_open_raw
#define nng_push_open nng_push0_open
#define nng_push_open_raw nng_push0_open_raw
#define nng_pub_open nng_pub0_open
#define nng_pub_open_raw nng_pub0_open_raw
#define nng_sub_open nng_sub0_open
#define nng_sub_open_raw nng_sub0_open_raw
#define nng_rep_open nng_rep0_open
#define nng_rep_open_raw nng_rep0_open_raw
#define nng_req_open nng_req0_open
#define nng_req_open_raw nng_req0_open_raw
#define nng_respondent_open nng_respondent0_open
#define nng_respondent_open_raw nng_respondent0_open_raw
#define nng_surveyor_open nng_surveyor0_open
#define nng_surveyor_open_raw nng_surveyor0_open_raw

#endif

#ifdef __cplusplus
}
#endif

#endif
