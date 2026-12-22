//
// Copyright 2025 Staysail Systems, Inc. <info@staysail.tech>
// Copyright 2018 Capitar IT Group BV <info@capitar.com>
//
// This software is supplied under the terms of the MIT License, a
// copy of which should be located in the distribution where this
// file was obtained (LICENSE.txt).  A copy of the license may also be
// found online at https://opensource.org/licenses/MIT.
//

#include <ctype.h>
#include <stdbool.h>
#include <string.h>

#include "../../core/defs.h"

#include "http_api.h"

enum chunk_state {
	CS_INIT,
	CS_LEN,
	CS_EXT,
	CS_CR,
	CS_DATA,
	CS_TRLR,
	CS_TRLRCR,
	CS_DONE,
};

struct nng_http_chunks {
	nni_list         cl_chunks;
	size_t           cl_maxsz;
	size_t           cl_total;
	size_t           cl_size;
	size_t           cl_line;
	enum chunk_state cl_state;
};

struct nng_http_chunk {
	nni_list_node c_node;
	size_t        c_size;
	size_t        c_alloc;
	size_t        c_resid;
	char         *c_data;
};

nng_err
nni_http_chunks_init(nni_http_chunks **clp, size_t maxsz)
{
	nni_http_chunks *cl;

	if ((cl = NNI_ALLOC_STRUCT(cl)) == NULL) {
		return (NNG_ENOMEM);
	}
	NNI_LIST_INIT(&cl->cl_chunks, nni_http_chunk, c_node);
	cl->cl_maxsz = maxsz;
	*clp         = cl;
	return (NNG_OK);
}

void
nni_http_chunks_free(nni_http_chunks *cl)
{
	nni_http_chunk *ch;
	if (cl == NULL) {
		return;
	}
	while ((ch = nni_list_first(&cl->cl_chunks)) != NULL) {
		nni_list_remove(&cl->cl_chunks, ch);
		if (ch->c_data != NULL) {
			nni_free(ch->c_data, ch->c_alloc);
		}
		NNI_FREE_STRUCT(ch);
	}
	NNI_FREE_STRUCT(cl);
}

nni_http_chunk *
nni_http_chunks_iter(nni_http_chunks *cl, nni_http_chunk *last)
{
	if (last == NULL) {
		return (nni_list_first(&cl->cl_chunks));
	}
	return (nni_list_next(&cl->cl_chunks, last));
}

size_t
nni_http_chunks_size(nni_http_chunks *cl)
{
	return (cl->cl_total);
}

size_t
nni_http_chunk_size(nni_http_chunk *ch)
{
	return (ch->c_size);
}

void *
nni_http_chunk_data(nni_http_chunk *ch)
{
	return (ch->c_data);
}

static nng_err
chunk_ingest_len(nni_http_chunks *cl, char c)
{
	size_t digit;

	if (isdigit((unsigned char) c)) {
		digit = (size_t) (c - '0');
	} else if ((c >= 'A') && (c <= 'F')) {
		digit = (size_t) ((c - 'A') + 10);
	} else if ((c >= 'a') && (c <= 'f')) {
		digit = (size_t) ((c - 'a') + 10);
	} else if (c == ';') {
		cl->cl_state = CS_EXT;
		return (NNG_OK);
	} else if (c == '\r') {
		cl->cl_state = CS_CR;
		return (NNG_OK);
	} else {
		return (NNG_EPROTO);
	}

	if (cl->cl_size > ((SIZE_MAX - digit) / 16)) {
		return (NNG_EMSGSIZE);
	}
	cl->cl_size *= 16;
	cl->cl_size += digit;
	return (NNG_OK);
}

static nng_err
chunk_ingest_ext(nni_http_chunks *cl, char c)
{
	if (c == '\r') {
		cl->cl_state = CS_CR;
	} else if (!isprint((unsigned char) c)) {
		return (NNG_EPROTO);
	}
	return (NNG_OK);
}

static nng_err
chunk_ingest_newline(nni_http_chunks *cl, char c)
{
	nni_http_chunk *chunk;

	if (c != '\n') {
		return (NNG_EPROTO);
	}
	if (cl->cl_size == 0) {
		cl->cl_line  = 0;
		cl->cl_state = CS_TRLR;
		return (NNG_OK);
	}
	if ((cl->cl_size > (SIZE_MAX - 2)) ||
	    (cl->cl_size > (SIZE_MAX - cl->cl_total)) ||
	    ((cl->cl_maxsz > 0) &&
	        ((cl->cl_total > cl->cl_maxsz) ||
	            (cl->cl_size > (cl->cl_maxsz - cl->cl_total))))) {
		return (NNG_EMSGSIZE);
	}
	if ((chunk = NNI_ALLOC_STRUCT(chunk)) == NULL) {
		return (NNG_ENOMEM);
	}
	if ((chunk->c_data = nni_alloc(cl->cl_size + 2)) == NULL) {
		NNI_FREE_STRUCT(chunk);
		return (NNG_ENOMEM);
	}

	cl->cl_state   = CS_DATA;
	chunk->c_size  = cl->cl_size;
	chunk->c_alloc = cl->cl_size + 2;
	chunk->c_resid = chunk->c_alloc;
	cl->cl_total += cl->cl_size;
	nni_list_append(&cl->cl_chunks, chunk);

	return (NNG_OK);
}

static nng_err
chunk_ingest_trailer(nni_http_chunks *cl, char c)
{
	if (c == '\r') {
		cl->cl_state = CS_TRLRCR;
		return (NNG_OK);
	}
	if (!isprint((unsigned char) c)) {
		return (NNG_EPROTO);
	}
	cl->cl_line++;
	return (NNG_OK);
}

static nng_err
chunk_ingest_trailercr(nni_http_chunks *cl, char c)
{
	if (c != '\n') {
		return (NNG_EPROTO);
	}
	if (cl->cl_line == 0) {
		cl->cl_state = CS_DONE;
		return (0);
	}
	cl->cl_line  = 0;
	cl->cl_state = CS_TRLR;
	return (NNG_OK);
}

static nng_err
chunk_ingest_char(nni_http_chunks *cl, char c)
{
	nng_err rv;
	switch (cl->cl_state) {
	case CS_INIT:
		if (!isalnum((unsigned char) c)) {
			rv = NNG_EPROTO;
			break;
		}
		cl->cl_state = CS_LEN;
	case CS_LEN:
		rv = chunk_ingest_len(cl, c);
		break;
	case CS_EXT:
		rv = chunk_ingest_ext(cl, c);
		break;
	case CS_CR:
		rv = chunk_ingest_newline(cl, c);
		break;
	case CS_TRLR:
		rv = chunk_ingest_trailer(cl, c);
		break;
	case CS_TRLRCR:
		rv = chunk_ingest_trailercr(cl, c);
		break;
	default:
		rv = NNG_EPROTO;
		break;
	}

	return (rv);
}

static nng_err
chunk_ingest_data(nni_http_chunks *cl, char *buf, size_t n, size_t *lenp)
{
	nni_http_chunk *chunk;
	size_t          offset;
	char           *dest;

	chunk = nni_list_last(&cl->cl_chunks);

	NNI_ASSERT(chunk != NULL);
	NNI_ASSERT(cl->cl_state == CS_DATA);
	NNI_ASSERT(chunk->c_resid <= chunk->c_alloc);
	NNI_ASSERT(chunk->c_alloc > 2);

	dest   = chunk->c_data;
	offset = chunk->c_alloc - chunk->c_resid;
	dest += offset;

	if (n >= chunk->c_resid) {
		n = chunk->c_resid;
		memcpy(dest, buf, n);

		if ((chunk->c_data[chunk->c_size] != '\r') ||
		    (chunk->c_data[chunk->c_size + 1] != '\n')) {
			*lenp = n;
			return (NNG_EPROTO);
		}
		chunk->c_resid = 0;
		cl->cl_state   = CS_INIT;
		cl->cl_size    = 0;
		cl->cl_line    = 0;
		*lenp          = n;
		return (NNG_OK);
	}

	memcpy(dest, buf, n);
	chunk->c_resid -= n;
	*lenp = n;
	return (NNG_OK);
}

nng_err
nni_http_chunks_parse(nni_http_chunks *cl, void *buf, size_t n, size_t *lenp)
{
	size_t i   = 0;
	char  *src = buf;

	while ((cl->cl_state != CS_DONE) && (i < n)) {
		int    rv;
		size_t cnt;
		switch (cl->cl_state) {
		case CS_DONE:
			break;

		case CS_DATA:
			cnt = 0;
			if ((rv = chunk_ingest_data(
			         cl, src + i, n - i, &cnt)) != 0) {
				*lenp = i + cnt;
				return (rv);
			}
			i += cnt;
			break;

		default:
			if ((rv = chunk_ingest_char(cl, src[i])) != 0) {
				*lenp = i;
				return (rv);
			}
			i++;
			break;
		}
	}

	*lenp = i;
	if (cl->cl_state != CS_DONE) {
		return (NNG_EAGAIN);
	}
	return (NNG_OK);
}
