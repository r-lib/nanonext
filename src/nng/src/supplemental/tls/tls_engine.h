//
// Copyright 2026 Staysail Systems, Inc. <info@staysail.tech>
//
// This software is supplied under the terms of the MIT License, a
// copy of which should be located in the distribution where this
// file was obtained (LICENSE.txt).  A copy of the license may also be
// found online at https://opensource.org/licenses/MIT.
//

#ifndef NNG_SUPPLEMENTAL_TLS_TLS_ENGINE_H
#define NNG_SUPPLEMENTAL_TLS_TLS_ENGINE_H

#include <time.h>

#include "../../core/defs.h"

typedef struct nng_tls_engine_conn nng_tls_engine_conn;

typedef struct nng_tls_engine_config nng_tls_engine_config;

typedef struct nng_tls_engine_cert nng_tls_engine_cert;

typedef struct nng_tls_engine_conn_ops_s {
	size_t size;

	int (*init)(nng_tls_engine_conn *, void *, nng_tls_engine_config *,
	    const nng_sockaddr *);

	void (*fini)(nng_tls_engine_conn *);

	void (*close)(nng_tls_engine_conn *);

	int (*handshake)(nng_tls_engine_conn *);

	int (*recv)(nng_tls_engine_conn *, uint8_t *, size_t *);

	int (*send)(nng_tls_engine_conn *, const uint8_t *, size_t *);

	bool (*verified)(nng_tls_engine_conn *);

	nng_err (*peer_cert)(nng_tls_engine_conn *, nng_tls_engine_cert **);

	char *(*peer_cn)(nng_tls_engine_conn *);
} nng_tls_engine_conn_ops;

typedef struct nng_tls_engine_config_ops_s {
	size_t size;

	int (*init)(nng_tls_engine_config *, nng_tls_mode);

	int (*prepare)(nng_tls_engine_config *, bool);

	void (*fini)(nng_tls_engine_config *);

	int (*server)(nng_tls_engine_config *, const char *);

	int (*auth)(nng_tls_engine_config *, nng_tls_auth_mode);

	int (*ca_chain)(nng_tls_engine_config *, const char *, const char *);

	int (*own_cert)(
	    nng_tls_engine_config *, const char *, const char *, const char *);

	int (*psk)(
	    nng_tls_engine_config *, const char *, const uint8_t *, size_t);

	int (*version)(
	    nng_tls_engine_config *, nng_tls_version, nng_tls_version);

	nng_err (*groups)(
	    nng_tls_engine_config *, const nng_tls_group *, size_t);
} nng_tls_engine_config_ops;

typedef struct nng_tls_engine_cert_ops_s {
	void (*fini)(nng_tls_engine_cert *);

	nng_err (*parse_pem)(
	    nng_tls_engine_cert **certp, const char *pem, size_t pem_size);

	nng_err (*parse_der)(
	    nng_tls_engine_cert **certp, const uint8_t *der, size_t der_size);

	nng_err (*get_der)(
	    nng_tls_engine_cert *cert, uint8_t *dr, size_t *sizep);

	nng_err (*subject)(nng_tls_engine_cert *cert, char **name);

	nng_err (*issuer)(nng_tls_engine_cert *cert, char **name);

	nng_err (*serial_number)(nng_tls_engine_cert *cert, char **serial);

	nng_err (*subject_cn)(nng_tls_engine_cert *cert, char **name);

	nng_err (*next_alt_name)(nng_tls_engine_cert *cert, char **name);

	nng_err (*not_before)(nng_tls_engine_cert *cert, struct tm *);

	nng_err (*not_after)(nng_tls_engine_cert *cert, struct tm *);

} nng_tls_engine_cert_ops;

typedef enum nng_tls_engine_version_e {
	NNG_TLS_ENGINE_V0      = 0,
	NNG_TLS_ENGINE_V1      = 1,
	NNG_TLS_ENGINE_V2      = 2,
	NNG_TLS_ENGINE_V3      = 3,
	NNG_TLS_ENGINE_V4      = 4,
	NNG_TLS_ENGINE_V5      = 5,
	NNG_TLS_ENGINE_V6      = 6,
	NNG_TLS_ENGINE_VERSION = NNG_TLS_ENGINE_V6,
} nng_tls_engine_version;

typedef struct nng_tls_engine_s {
	nng_tls_engine_version version;

	const nng_tls_engine_config_ops *config_ops;

	const nng_tls_engine_conn_ops *conn_ops;

	const nng_tls_engine_cert_ops *cert_ops;

	const char *name;

	const char *description;

	bool (*fips_mode)(void);

	nng_err (*init)(void);

	void (*fini)(void);

} nng_tls_engine;

extern nng_tls_engine nng_tls_engine_ops;

#define NNI_TLS_MAX_GROUPS 13
extern const char *nni_tls_group_name(nng_tls_group);

extern nng_err nng_tls_engine_send(void *, const uint8_t *, size_t *);

extern nng_err nng_tls_engine_recv(void *, uint8_t *, size_t *);

#endif
