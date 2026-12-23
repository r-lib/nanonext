// nanonext - C level - Socket and Stream Constructors -------------------------

#include "nanonext.h"

// finalizers ------------------------------------------------------------------

static void stream_finalizer(SEXP xptr) {

  if (NANO_PTR(xptr) == NULL || nano_forked) return;
  if (NANO_FINALIZED) { R_ClearExternalPtr(xptr); return; }
  nano_stream *xp = (nano_stream *) NANO_PTR(xptr);
  nng_stream_close(xp->stream);
  nng_stream_free(xp->stream);
  if (xp->mode == NANO_STREAM_LISTENER) {
    nng_stream_listener_close(xp->endpoint.list);
    nng_stream_listener_free(xp->endpoint.list);
  } else {
    nng_stream_dialer_close(xp->endpoint.dial);
    nng_stream_dialer_free(xp->endpoint.dial);
  }
  if (xp->tls != NULL)
    nng_tls_config_free(xp->tls);
  free(xp);

}

// sockets ---------------------------------------------------------------------

SEXP rnng_protocol_open(SEXP protocol, SEXP dial, SEXP listen, SEXP tls, SEXP autostart, SEXP raw) {

  nano_tls_guard(dial, tls);
  nano_tls_guard(listen, tls);

  const char *pro = CHAR(STRING_ELT(protocol, 0));
  const int rw = NANO_INTEGER(raw);
  size_t slen = strlen(pro);

  const char *pname;
  int (*opener)(nng_socket *);
  int xc;
  SEXP socket;
  nano_socket *sock = NULL;

  switch (slen) {
  case 1:
  case 2:
  case 3:
    if (!memcmp(pro, "bus", slen)) {
      pname = "bus";
      opener = rw ? nng_bus0_open_raw : nng_bus0_open;
      break;
    }
    if (slen > 2) {
      if (!memcmp(pro, "pub", slen)) {
        pname = "pub";
        opener = rw ? nng_pub0_open_raw : nng_pub0_open;
        break;
      }
      if (!memcmp(pro, "sub", slen)) {
        pname = "sub";
        opener = rw ? nng_sub0_open_raw : nng_sub0_open;
        break;
      }
      if (!memcmp(pro, "req", slen)) {
        pname = "req";
        opener = rw ? nng_req0_open_raw : nng_req0_open;
        break;
      }
      if (!memcmp(pro, "rep", slen)) {
        pname = "rep";
        opener = rw ? nng_rep0_open_raw : nng_rep0_open;
        break;
      }
    }
  case 4:
    if (slen > 1) {
      if (!memcmp(pro, "pair", slen)) {
        pname = "pair";
        opener = rw ? nng_pair0_open_raw : nng_pair0_open;
        break;
      }
      if (!memcmp(pro, "poly", slen)) {
        pname = "poly";
        opener = rw ? nng_pair1_open_raw : nng_pair1_open_poly;
        break;
      }
      if (slen > 2) {
        if (!memcmp(pro, "push", slen)) {
          pname = "push";
          opener = rw ? nng_push0_open_raw : nng_push0_open;
          break;
        }
        if (!memcmp(pro, "pull", slen)) {
          pname = "pull";
          opener = rw ? nng_pull0_open_raw : nng_pull0_open;
          break;
        }
      }
    }
  case 5:
  case 6:
  case 7:
  case 8:
    if (slen > 2 && !memcmp(pro, "surveyor", slen)) {
      pname = "surveyor";
      opener = rw ? nng_surveyor0_open_raw : nng_surveyor0_open;
      break;
    }
  case 9:
  case 10:
    if (slen > 2 && !memcmp(pro, "respondent", slen)) {
      pname = "respondent";
      opener = rw ? nng_respondent0_open_raw : nng_respondent0_open;
      break;
    }
  default:
    Rf_error("`protocol` should be one of: bus, pair, poly, push, pull, pub, sub, req, rep, surveyor, respondent");
  }

  if ((xc = nano_socket_open(&sock, opener)))
    ERROR_OUT(xc);

  PROTECT(socket = R_MakeExternalPtr(sock, nano_SocketSymbol, R_NilValue));
  R_RegisterCFinalizerEx(socket, socket_finalizer, TRUE);

  NANO_CLASS2(socket, "nanoSocket", "nano");
  Rf_setAttrib(socket, nano_IdSymbol, Rf_ScalarInteger(nng_socket_id(sock->sock)));
  Rf_setAttrib(socket, nano_ProtocolSymbol, Rf_mkString(pname));
  Rf_setAttrib(socket, nano_StateSymbol, Rf_mkString("opened"));

  if (dial != R_NilValue) {
    SEXP intd;
    PROTECT(intd = Rf_ScalarInteger(2));
    rnng_dial(socket, dial, tls, autostart, intd);
    UNPROTECT(1);
  }

  if (listen != R_NilValue) {
    SEXP intl;
    PROTECT(intl = Rf_ScalarInteger(2));
    rnng_listen(socket, listen, tls, autostart, intl);
    UNPROTECT(1);
  }

  UNPROTECT(1);
  return socket;

}

// a socket is closed by its owner only: the caller unless a device holds it,
// in which case the device closes it on stopping
static int nano_socket_close(nano_socket *ns) {

  nng_mtx_lock(nano_dev_mtx);
  const nano_sock_state state = ns->state;
  if (state == NANO_SOCK_CALLER)
    ns->state = NANO_SOCK_STOPPED;
  nng_mtx_unlock(nano_dev_mtx);

  switch (state) {
  case NANO_SOCK_CALLER:
    return nng_socket_close(ns->sock);
  case NANO_SOCK_STOPPED:
    return NNG_ECLOSED;
  default:
    return NNG_EBUSY;
  }

}

SEXP rnng_close(SEXP socket) {

  if (NANO_PTR_CHECK(socket, nano_SocketSymbol))
    Rf_error("`socket` is not a valid Socket");

  const int xc = nano_socket_close((nano_socket *) NANO_PTR(socket));
  if (xc)
    ERROR_RET(xc);

  Rf_setAttrib(socket, nano_StateSymbol, Rf_mkString("closed"));
  return nano_success;

}

SEXP rnng_reap(SEXP con) {

  int xc;

  if (!NANO_PTR_CHECK(con, nano_ContextSymbol)) {
    xc = nng_ctx_close(*(nng_ctx *) NANO_PTR(con));

  } else if (!NANO_PTR_CHECK(con, nano_SocketSymbol)) {
    xc = nano_socket_close((nano_socket *) NANO_PTR(con));

  } else if (!NANO_PTR_CHECK(con, nano_ListenerSymbol)) {
    xc = nng_listener_close(*(nng_listener *) NANO_PTR(con));

  } else if (!NANO_PTR_CHECK(con, nano_DialerSymbol)) {
    xc = nng_dialer_close(*(nng_dialer *) NANO_PTR(con));

  } else {
    xc = 3;
  }

  if (xc)
    return mk_error(xc);

  return nano_success;

}

// streams ---------------------------------------------------------------------

static SEXP nano_stream_dial(SEXP url, SEXP textframes, SEXP headers, SEXP tls, SEXP buffer) {

  const char *add = CHAR(STRING_ELT(url, 0));
  const size_t bufsize = (size_t) nano_integer(buffer);
  if (tls != R_NilValue && NANO_PTR_CHECK(tls, nano_TlsSymbol))
    Rf_error("`tls` is not a valid TLS Configuration");

  nng_url *up = NULL;
  nng_aio *aiop = NULL;
  int xc;
  SEXP sd;

  nano_stream *nst = calloc(1, sizeof(nano_stream));
  NANO_ENSURE_ALLOC(nst);
  nst->mode = NANO_STREAM_DIALER;
  nst->bufsize = bufsize;
  nst->textframes = NANO_INTEGER(textframes) != 0;

  if ((xc = nng_url_parse(&up, add)) ||
      (xc = nng_stream_dialer_alloc_url(&nst->endpoint.dial, up)) ||
      (xc = nng_aio_alloc(&aiop, NULL, NULL)))
    goto fail;

  const char *scheme = nng_url_scheme(up);
  if (!strcmp(scheme, "ws") || !strcmp(scheme, "wss")) {
    nst->msgmode = 1;
    if ((xc = nng_stream_dialer_set_bool(nst->endpoint.dial, "ws:msgmode", 1)))
      goto fail;
    if (nst->textframes &&
        ((xc = nng_stream_dialer_set_bool(nst->endpoint.dial, "ws:recv-text", 1)) ||
        (xc = nng_stream_dialer_set_bool(nst->endpoint.dial, "ws:send-text", 1))))
      goto fail;
    if (headers != R_NilValue && TYPEOF(headers) == STRSXP) {
      const R_xlen_t hlen = XLENGTH(headers);
      SEXP hnames = Rf_getAttrib(headers, R_NamesSymbol);
      if (TYPEOF(hnames) == STRSXP && XLENGTH(hnames) == hlen) {
        const SEXP *hnames_p = STRING_PTR_RO(hnames);
        const SEXP *headers_p = STRING_PTR_RO(headers);
        for (R_xlen_t i = 0; i < hlen; i++) {
          const char *name = CHAR(hnames_p[i]);
          char optname[256];
          snprintf(optname, sizeof(optname), "%s%s", NNG_OPT_WS_HEADER, name);
          if ((xc = nng_stream_dialer_set_string(nst->endpoint.dial, optname, CHAR(headers_p[i]))))
            goto fail;
        }
      }
    }
  }

  if (!strcmp(scheme, "wss")) {

    if (tls == R_NilValue) {
      if ((xc = nng_tls_config_alloc(&nst->tls, NNG_TLS_MODE_CLIENT)) ||
          (xc = nng_tls_config_server_name(nst->tls, nng_url_hostname(up))) ||
          (xc = nng_tls_config_auth_mode(nst->tls, NNG_TLS_AUTH_MODE_NONE)) ||
          (xc = nng_stream_dialer_set_tls(nst->endpoint.dial, nst->tls)))
        goto fail;
    } else {

      nst->tls = (nng_tls_config *) NANO_PTR(tls);
      nng_tls_config_hold(nst->tls);

      // tolerate NNG_EBUSY when re-applying server name (SNI) on a reused config
      xc = nng_tls_config_server_name(nst->tls, nng_url_hostname(up));
      if (xc == NNG_EBUSY) xc = 0;
      if (xc || (xc = nng_stream_dialer_set_tls(nst->endpoint.dial, nst->tls)))
        goto fail;
    }

  }

  nng_stream_dialer_dial(nst->endpoint.dial, aiop);
  nng_aio_wait(aiop);
  if ((xc = nng_aio_result(aiop)))
    goto fail;

  nst->stream = nng_aio_get_output(aiop, 0);

  nng_aio_free(aiop);
  nng_url_free(up);

  PROTECT(sd = R_MakeExternalPtr(nst, nano_StreamSymbol, R_NilValue));
  R_RegisterCFinalizerEx(sd, stream_finalizer, TRUE);

  NANO_CLASS2(sd, "nanoStream", "nano");
  Rf_setAttrib(sd, R_ModeSymbol, Rf_mkString(nst->textframes ? "dialer text frames" : "dialer"));
  Rf_setAttrib(sd, nano_StateSymbol, Rf_mkString("opened"));
  Rf_setAttrib(sd, nano_UrlSymbol, url);

  UNPROTECT(1);
  return sd;

  fail:
  if (nst->tls != NULL)
    nng_tls_config_free(nst->tls);
  nng_aio_free(aiop);
  nng_stream_dialer_free(nst->endpoint.dial);
  nng_url_free(up);
  free(nst);
  failmem:
  ERROR_OUT(xc);

}

static SEXP nano_stream_listen(SEXP url, SEXP textframes, SEXP tls, SEXP buffer) {

  const char *add = CHAR(STRING_ELT(url, 0));
  const size_t bufsize = (size_t) nano_integer(buffer);
  if (tls != R_NilValue && NANO_PTR_CHECK(tls, nano_TlsSymbol))
    Rf_error("`tls` is not a valid TLS Configuration");

  nng_url *up = NULL;
  nng_aio *aiop = NULL;
  int xc;
  SEXP sl;

  nano_stream *nst = calloc(1, sizeof(nano_stream));
  NANO_ENSURE_ALLOC(nst);
  nst->mode = NANO_STREAM_LISTENER;
  nst->bufsize = bufsize;
  nst->textframes = NANO_INTEGER(textframes) != 0;

  if ((xc = nng_url_parse(&up, add)) ||
      (xc = nng_stream_listener_alloc_url(&nst->endpoint.list, up)) ||
      (xc = nng_aio_alloc(&aiop, NULL, NULL)))
    goto fail;

  const char *scheme = nng_url_scheme(up);
  if (!strcmp(scheme, "ws") || !strcmp(scheme, "wss")) {
    nst->msgmode = 1;
    if ((xc = nng_stream_listener_set_bool(nst->endpoint.list, "ws:msgmode", 1)))
      goto fail;
    if (nst->textframes &&
        ((xc = nng_stream_listener_set_bool(nst->endpoint.list, "ws:recv-text", 1)) ||
        (xc = nng_stream_listener_set_bool(nst->endpoint.list, "ws:send-text", 1))))
      goto fail;
  }

  if (!strcmp(scheme, "wss")) {

    if (tls == R_NilValue) {
      if ((xc = nng_tls_config_alloc(&nst->tls, NNG_TLS_MODE_SERVER)) ||
          (xc = nng_tls_config_auth_mode(nst->tls, NNG_TLS_AUTH_MODE_NONE)) ||
          (xc = nng_stream_listener_set_tls(nst->endpoint.list, nst->tls)))
        goto fail;
    } else {

      nst->tls = (nng_tls_config *) NANO_PTR(tls);
      nng_tls_config_hold(nst->tls);

      // tolerate NNG_EBUSY when re-applying server name (SNI) on a reused config
      xc = nng_tls_config_server_name(nst->tls, nng_url_hostname(up));
      if (xc == NNG_EBUSY) xc = 0;
      if (xc || (xc = nng_stream_listener_set_tls(nst->endpoint.list, nst->tls)))
        goto fail;
    }

  }

  if ((xc = nng_stream_listener_listen(nst->endpoint.list)))
    goto fail;

  nng_stream_listener_accept(nst->endpoint.list, aiop);
  nng_aio_wait(aiop);
  if ((xc = nng_aio_result(aiop)))
    goto fail;

  nst->stream = nng_aio_get_output(aiop, 0);
  
  nng_aio_free(aiop);
  nng_url_free(up);

  PROTECT(sl = R_MakeExternalPtr(nst, nano_StreamSymbol, R_NilValue));
  R_RegisterCFinalizerEx(sl, stream_finalizer, TRUE);

  NANO_CLASS2(sl, "nanoStream", "nano");
  Rf_setAttrib(sl, R_ModeSymbol, Rf_mkString(nst->textframes ? "listener text frames" : "listener"));
  Rf_setAttrib(sl, nano_StateSymbol, Rf_mkString("opened"));
  Rf_setAttrib(sl, nano_UrlSymbol, url);

  UNPROTECT(1);
  return sl;

  fail:
  if (nst->tls != NULL)
    nng_tls_config_free(nst->tls);
  nng_aio_free(aiop);
  nng_stream_listener_free(nst->endpoint.list);
  nng_url_free(up);
  free(nst);
  failmem:
  ERROR_OUT(xc);

}

SEXP rnng_stream_open(SEXP dial, SEXP listen, SEXP textframes, SEXP headers, SEXP tls, SEXP buffer) {

  nano_tls_guard(dial != R_NilValue ? dial : listen, tls);

  if (dial != R_NilValue) {
    return nano_stream_dial(dial, textframes, headers, tls, buffer);
  } else if (listen != R_NilValue) {
    return nano_stream_listen(listen, textframes, tls, buffer);
  }
  Rf_error("specify a URL for either `dial` or `listen`");

}

SEXP rnng_stream_close(SEXP stream) {

  if (NANO_PTR_CHECK(stream, nano_StreamSymbol))
    return mk_error(NNG_ECLOSED);

  stream_finalizer(stream);
  R_ClearExternalPtr(stream);
  Rf_setAttrib(stream, nano_StateSymbol, Rf_mkString("closed"));

  return nano_success;

}
