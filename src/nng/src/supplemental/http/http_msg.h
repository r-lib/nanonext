//
// Copyright 2025 Staysail Systems, Inc. <info@staysail.tech>
// Copyright 2018 Capitar IT Group BV <info@capitar.com>
//
// This software is supplied under the terms of the MIT License, a
// copy of which should be located in the distribution where this
// file was obtained (LICENSE.txt).  A copy of the license may also be
// found online at https://opensource.org/licenses/MIT.
//

#ifndef NNG_SUPPLEMENTAL_HTTP_HTTP_MSG
#define NNG_SUPPLEMENTAL_HTTP_HTTP_MSG

#include "../../core/defs.h"
#include "../../core/list.h"

typedef struct http_header {
	char         *name;
	char         *value;
	nni_list_node node;
	bool          static_name : 1;
	bool          static_value : 1;
	bool          alloc_header : 1;
} http_header;
typedef struct http_header nni_http_header;

typedef struct nni_http_entity {
	char       *data;
	size_t      size;
	char        clen[24];
	char        ctype[128];
	http_header content_type;
	http_header content_length;
	nni_list    hdrs;
	char       *buf;
	size_t      bufsz;
	bool        parsed;
	bool        own;
} nni_http_entity;

struct nng_http_req {
	nni_http_entity data;
};

struct nng_http_res {
	nni_http_entity data;
};

extern void nni_http_free_header(http_header *);

#endif
