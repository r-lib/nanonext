//
// Copyright 2025 Staysail Systems, Inc. <info@staysail.tech>
// Copyright 2018 Capitar IT Group BV <info@capitar.com>
//
// This software is supplied under the terms of the MIT License, a
// copy of which should be located in the distribution where this
// file was obtained (LICENSE.txt).  A copy of the license may also be
// found online at https://opensource.org/licenses/MIT.
//

#ifndef CORE_IDHASH_H
#define CORE_IDHASH_H

#include "defs.h"

typedef struct nni_id_map   nni_id_map;
typedef struct nni_id_entry nni_id_entry;

struct nni_id_map {
	uint32_t      id_cap;
	uint32_t      id_count;
	uint32_t      id_load;
	uint32_t      id_min_load;
	uint32_t      id_max_load;
	bool          id_static;
	bool          id_registered;
	bool          id_random;
	uint64_t      id_min_val;
	uint64_t      id_max_val;
	uint64_t      id_dyn_val;
	nni_id_entry *id_entries;
};

#define NNI_ID_FLAG_STATIC 1
#define NNI_ID_FLAG_RANDOM 2
#define NNI_ID_FLAG_REGISTER 4

extern void     nni_id_map_init(nni_id_map *, uint64_t, uint64_t, bool);
extern void     nni_id_map_fini(nni_id_map *);
extern void    *nni_id_get(nni_id_map *, uint64_t);
extern int      nni_id_set(nni_id_map *, uint64_t, void *);
extern int      nni_id_alloc(nni_id_map *, uint64_t *, void *);
extern int      nni_id_alloc32(nni_id_map *, uint32_t *, void *);
extern int      nni_id_remove(nni_id_map *, uint64_t);
extern void     nni_id_map_sys_fini(void);
extern bool     nni_id_visit(nni_id_map *, uint64_t *, void **, uint32_t *);
extern uint32_t nni_id_count(const nni_id_map *);

#define NNI_ID_MAP_INITIALIZER(min, max, random) \
	{                                        \
		.id_min_val    = (min),          \
		.id_max_val    = (max),          \
		.id_static     = true,           \
		.id_registered = false,          \
		.id_random     = random,         \
	}

#endif
