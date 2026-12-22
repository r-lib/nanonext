//
// Copyright 2026 Staysail Systems, Inc. <info@staysail.tech>
//
// This software is supplied under the terms of the MIT License, a
// copy of which should be located in the distribution where this
// file was obtained (LICENSE.txt).  A copy of the license may also be
// found online at https://opensource.org/licenses/MIT.
//

#include "../../core/nng_impl.h"

#ifdef NNG_PLATFORM_POSIX

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void
nni_plat_abort(void)
{
	__builtin_trap();
}

void
nni_plat_printf(const char *fmt, ...)
{
	(void) fmt;
}

char *
nni_plat_strerror(int errnum)
{
	char   buf[256];
	char  *tmp = buf;
	char  *msg = NULL;
	size_t len = sizeof(buf);

	for (;;) {
#ifdef NNG_HAVE_GNU_STRERROR_R
		char *text = strerror_r(errnum, tmp, len);
		if ((text != tmp) || (strlen(text) < len - 1)) {
			(void) nni_asprintf(&msg, "%s (%d)", text, errnum);
			break;
		}
#else
		int rv = strerror_r(errnum, tmp, len);
		if (rv == 0) {
			(void) nni_asprintf(&msg, "%s (%d)", tmp, errnum);
			break;
		}
		if (rv != ERANGE) {
			(void) nni_asprintf(&msg, "System error #%d", errnum);
			break;
		}
#endif
		if (tmp != buf) {
			nni_free(tmp, len);
		}
		if (len > SIZE_MAX / 2) {
			return (NULL);
		}
		len *= 2;
		if ((tmp = nni_alloc(len)) == NULL) {
			return (NULL);
		}
	}
	if (tmp != buf) {
		nni_free(tmp, len);
	}
	return (msg);
}

static struct {
	int posix_err;
	int nng_err;
} nni_plat_errnos[] = {
	{ EINTR,	   NNG_EINTR	    },
	{ EINVAL,	   NNG_EINVAL	    },
	{ ENOMEM,	   NNG_ENOMEM	    },
	{ EACCES,	   NNG_EPERM	    },
	{ EADDRINUSE,	   NNG_EADDRINUSE   },
	{ EADDRNOTAVAIL,   NNG_EADDRINVAL   },
	{ EAFNOSUPPORT,	   NNG_ENOTSUP	    },
	{ EAGAIN,	   NNG_EAGAIN	    },
	{ EBADF,	   NNG_ECLOSED	    },
	{ EBUSY,	   NNG_EBUSY	    },
	{ ECONNABORTED,	   NNG_ECONNABORTED },
	{ ECONNREFUSED,	   NNG_ECONNREFUSED },
	{ ECONNRESET,	   NNG_ECONNRESET   },
#ifdef ENOTCONN
	{ ENOTCONN,	   NNG_ECLOSED      },
#endif
#ifdef EISCONN
	{ EISCONN,	   NNG_EBUSY        },
#endif
	{ EHOSTUNREACH,	   NNG_EUNREACHABLE },
	{ ENETUNREACH,	   NNG_EUNREACHABLE },
	{ ENAMETOOLONG,	   NNG_EINVAL	    },
	{ ENOENT,	   NNG_ENOENT	    },
	{ ENOBUFS,	   NNG_ENOMEM	    },
	{ ENOPROTOOPT,	   NNG_ENOTSUP	    },
	{ ENOSYS,	   NNG_ENOTSUP	    },
	{ ENOTSUP,	   NNG_ENOTSUP	    },
	{ EPERM,	   NNG_EPERM	    },
	{ EPIPE,	   NNG_ECLOSED	    },
	{ EPROTO,	   NNG_EPROTO	    },
	{ EPROTONOSUPPORT, NNG_ENOTSUP	    },
#ifdef  ETIME
	{ ETIME,	   NNG_ETIMEDOUT    },
#endif
	{ ETIMEDOUT,	   NNG_ETIMEDOUT    },
	{ EWOULDBLOCK,	   NNG_EAGAIN	    },
	{ ENOSPC,	   NNG_ENOSPC	    },
	{ EFBIG,	   NNG_ENOSPC	    },
	{ EDQUOT,	   NNG_ENOSPC	    },
	{ ENFILE,	   NNG_ENOFILES	    },
	{ EMFILE,	   NNG_ENOFILES	    },
	{ EEXIST,	   NNG_EEXIST	    },
#ifdef ENOTSOCK
	{ ENOTSOCK,	   NNG_EINVAL	    },
#endif
	{		0,		  0 },
};

int
nni_plat_errno(int errnum)
{
	int i;

	if (errnum == 0) {
		return (0);
	}
	if (errnum == EFAULT) {
		nni_panic("System EFAULT encountered!");
	}
	for (i = 0; nni_plat_errnos[i].nng_err != 0; i++) {
		if (errnum == nni_plat_errnos[i].posix_err) {
			return (nni_plat_errnos[i].nng_err);
		}
	}
	return (NNG_ESYSERR + errnum);
}

#endif
