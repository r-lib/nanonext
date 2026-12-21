// nanonext - C level - Utilities ----------------------------------------------

#include "nanonext.h"

// utils -----------------------------------------------------------------------

SEXP rnng_strerror(SEXP error) {

  const int xc = nano_integer(error);
  char nano_errbuf[NANONEXT_STR_SIZE];
  snprintf(nano_errbuf, NANONEXT_STR_SIZE, "%d | %s", xc, nng_strerror(xc));

  return Rf_mkString(nano_errbuf);

}

SEXP rnng_clock(void) {

  const double time = (double) nng_clock();
  return Rf_ScalarReal(time);

}

SEXP rnng_sleep(SEXP msec) {

  int time;
  switch (TYPEOF(msec)) {
  case INTSXP:
    time = NANO_INTEGER(msec);
    if (time > 0) nng_msleep((nng_duration) time);
    break;
  case REALSXP:
    time = Rf_asInteger(msec);
    if (time > 0) nng_msleep((nng_duration) time);
    break;
  }

  return R_NilValue;

}

// NNG resolves the port to a number, so an absent port and an explicit zero
// are both 0: the original input distinguishes them
static int nano_url_port_given(const char *raw) {

  const char *p = strstr(raw, "://");
  if (p == NULL)
    return 0;
  p += 3;
  const char *end = p + strcspn(p, "/?#");
  const char *at = memchr(p, '@', (size_t) (end - p));
  if (at != NULL)
    p = at + 1;
  if (*p == '[') {
    const char *cb = memchr(p, ']', (size_t) (end - p));
    return cb != NULL && cb + 1 < end && cb[1] == ':';
  }
  return memchr(p, ':', (size_t) (end - p)) != NULL;

}

SEXP rnng_url_parse(SEXP url) {

  const char *up = CHAR(STRING_ELT(url, 0));
  nng_url *urlp;

  const int xc = nng_url_parse(&urlp, up);
  if (xc)
    ERROR_OUT(xc);

  const char *s;
  char port[12] = "";
  const uint32_t pnum = nng_url_port(urlp);
  if (pnum || nano_url_port_given(up))
    snprintf(port, sizeof(port), "%u", (unsigned) pnum);

  SEXP out;
  const char *names[] = {"scheme", "userinfo", "hostname", "port", "path",
                         "query", "fragment", ""};
  PROTECT(out = Rf_mkNamed(STRSXP, names));
  SET_STRING_ELT(out, 0, Rf_mkChar((s = nng_url_scheme(urlp)) == NULL ? "" : s));
  SET_STRING_ELT(out, 1, Rf_mkChar((s = nng_url_userinfo(urlp)) == NULL ? "" : s));
  SET_STRING_ELT(out, 2, Rf_mkChar((s = nng_url_hostname(urlp)) == NULL ? "" : s));
  SET_STRING_ELT(out, 3, Rf_mkChar(port));
  SET_STRING_ELT(out, 4, Rf_mkChar((s = nng_url_path(urlp)) == NULL ? "" : s));
  SET_STRING_ELT(out, 5, Rf_mkChar((s = nng_url_query(urlp)) == NULL ? "" : s));
  SET_STRING_ELT(out, 6, Rf_mkChar((s = nng_url_fragment(urlp)) == NULL ? "" : s));
  nng_url_free(urlp);

  UNPROTECT(1);
  return out;

}

const char *nano_http_reason(const int status) {

  const char *code;
  switch (status) {
  case 100: code = "Continue"; break;
  case 101: code = "Switching Protocols"; break;
  case 102: code = "Processing"; break;
  case 103: code = "Early Hints"; break;
  case 200: code = "OK"; break;
  case 201: code = "Created"; break;
  case 202: code = "Accepted"; break;
  case 203: code = "Non-Authoritative Information"; break;
  case 204: code = "No Content"; break;
  case 205: code = "Reset Content"; break;
  case 206: code = "Partial Content"; break;
  case 207: code = "Multi-Status"; break;
  case 208: code = "Already Reported"; break;
  case 226: code = "IM Used"; break;
  case 300: code = "Multiple Choices"; break;
  case 301: code = "Moved Permanently"; break;
  case 302: code = "Found"; break;
  case 303: code = "See Other"; break;
  case 304: code = "Not Modified"; break;
  case 305: code = "Use Proxy"; break;
  case 306: code = "Switch Proxy"; break;
  case 307: code = "Temporary Redirect"; break;
  case 308: code = "Permanent Redirect"; break;
  case 400: code = "Bad Request"; break;
  case 401: code = "Unauthorized"; break;
  case 402: code = "Payment Required"; break;
  case 403: code = "Forbidden"; break;
  case 404: code = "Not Found"; break;
  case 405: code = "Method Not Allowed"; break;
  case 406: code = "Not Acceptable"; break;
  case 407: code = "Proxy Authentication Required"; break;
  case 408: code = "Request Timeout"; break;
  case 409: code = "Conflict"; break;
  case 410: code = "Gone"; break;
  case 411: code = "Length Required"; break;
  case 412: code = "Precondition Failed"; break;
  case 413: code = "Payload Too Large"; break;
  case 414: code = "URI Too Long"; break;
  case 415: code = "Unsupported Media Type"; break;
  case 416: code = "Range Not Satisfiable"; break;
  case 417: code = "Expectation Failed"; break;
  case 418: code = "I'm a teapot"; break;
  case 421: code = "Misdirected Request"; break;
  case 422: code = "Unprocessable Entity"; break;
  case 423: code = "Locked"; break;
  case 424: code = "Failed Dependency"; break;
  case 425: code = "Too Early"; break;
  case 426: code = "Upgrade Required"; break;
  case 428: code = "Precondition Required"; break;
  case 429: code = "Too Many Requests"; break;
  case 431: code = "Request Header Fields Too Large"; break;
  case 451: code = "Unavailable For Legal Reasons"; break;
  case 500: code = "Internal Server Error"; break;
  case 501: code = "Not Implemented"; break;
  case 502: code = "Bad Gateway"; break;
  case 503: code = "Service Unavailable"; break;
  case 504: code = "Gateway Timeout"; break;
  case 505: code = "HTTP Version Not Supported"; break;
  case 506: code = "Variant Also Negotiates"; break;
  case 507: code = "Insufficient Storage"; break;
  case 508: code = "Loop Detected"; break;
  case 510: code = "Not Extended"; break;
  case 511: code = "Network Authentication Required"; break;
  default: code = "Unknown HTTP Status"; break;
  }
  return code;

}

SEXP rnng_status_code(SEXP x) {

  const int status = nano_integer(x);
  const char *code = nano_http_reason(status);
  char out[strlen(code) + 7];
  snprintf(out, sizeof(out), "%d | %s", status, code);

  return Rf_mkString(out);

}

SEXP rnng_is_nul_byte(SEXP x) {

  return Rf_ScalarLogical(TYPEOF(x) == RAWSXP && XLENGTH(x) == 1 && RAW(x)[0] == 0);

}

SEXP rnng_is_error_value(SEXP x) {

  return Rf_ScalarLogical(Rf_inherits(x, "errorValue"));

}

// options ---------------------------------------------------------------------

// NNG 2 replaced several option families with typed accessors or removed
// untyped access: this layer keeps the existing R option names and error codes

static int nano_sub_op(const char *op) {

  if (!strcmp(op, "sub:subscribe")) return 1;
  if (!strcmp(op, "sub:unsubscribe")) return 2;
  return 0;

}

static int nano_subscribe(nng_socket *sock, nng_ctx *ctx, const int sub,
                          const void *buf, const size_t sz) {

  if (sock != NULL)
    return sub == 1 ? nng_sub0_socket_subscribe(*sock, buf, sz) :
                      nng_sub0_socket_unsubscribe(*sock, buf, sz);
  return sub == 1 ? nng_sub0_ctx_subscribe(*ctx, buf, sz) :
                    nng_sub0_ctx_unsubscribe(*ctx, buf, sz);

}

// the topic bytes NNG 1 received for each R type through its untyped option
static int nano_subscribe_value(nng_socket *sock, nng_ctx *ctx, const int sub, SEXP value) {

  switch (TYPEOF(value)) {
  case NILSXP:
    return nano_subscribe(sock, ctx, sub, NULL, 0);
  case STRSXP: {
    const char *str = CHAR(STRING_ELT(value, 0));
    return nano_subscribe(sock, ctx, sub, str, strlen(str) + 1);
  }
  case REALSXP:
  case INTSXP: {
    const nng_duration val = (nng_duration) nano_integer(value);
    return nano_subscribe(sock, ctx, sub, &val, sizeof(val));
  }
  case LGLSXP: {
    const bool val = (bool) NANO_INTEGER(value);
    return nano_subscribe(sock, ctx, sub, &val, sizeof(val));
  }
  default:
    Rf_error("type of `value` not supported");
  }

}

// NNG_ENOTSUP for an unknown option, otherwise 0 or a handle error: emulates
// the untyped NNG 1 setters, which failed known options with a type or size
#define NANO_PROBE(pfx, obj, op, xc) do {                                    \
  bool b_; int i_; size_t z_; nng_duration d_;                               \
  if ((xc = pfx##_get_bool(obj, op, &b_)) == NNG_ENOTSUP &&                  \
      (xc = pfx##_get_int(obj, op, &i_)) == NNG_ENOTSUP &&                   \
      (xc = pfx##_get_size(obj, op, &z_)) == NNG_ENOTSUP &&                  \
      (xc = pfx##_get_ms(obj, op, &d_)) == NNG_ENOTSUP)                      \
    break;                                                                   \
  if (xc != NNG_ECLOSED) xc = 0;                                             \
} while (0)

static int nano_probe_socket(nng_socket s, const char *op) {
  int xc;
  NANO_PROBE(nng_socket, s, op, xc);
  return xc;
}

static int nano_probe_ctx(nng_ctx c, const char *op) {
  int xc;
  NANO_PROBE(nng_ctx, c, op, xc);
  return xc;
}

static int nano_probe_dialer(nng_dialer d, const char *op) {
  int xc;
  const char *s_;
  NANO_PROBE(nng_dialer, d, op, xc);
  if (xc == NNG_ENOTSUP && (xc = nng_dialer_get_string(d, op, &s_)) == NNG_ENOTSUP)
    return xc;
  return xc == NNG_ECLOSED ? xc : 0;
}

static int nano_probe_listener(nng_listener l, const char *op) {
  int xc;
  const char *s_;
  NANO_PROBE(nng_listener, l, op, xc);
  if (xc == NNG_ENOTSUP && (xc = nng_listener_get_string(l, op, &s_)) == NNG_ENOTSUP)
    return xc;
  return xc == NNG_ECLOSED ? xc : 0;
}

static int nano_unknown_or(const int probe, const int xc) {
  return probe ? probe : xc;
}

static const char *nano_listener_opt(const char *op) {

  if (!strcmp(op, "tcp-bound-port")) {
    nano_deprecate(NANO_DEPRECATED_BOUND_PORT);
    return NNG_OPT_BOUND_PORT;
  }
  return op;

}

static int nano_readonly_socket_opt(const char *op) {

  return !strcmp(op, "raw") || !strcmp(op, "protocol") || !strcmp(op, "peer") ||
    !strcmp(op, "protocol-name") || !strcmp(op, "peer-name") ||
    !strcmp(op, "recv-fd") || !strcmp(op, "send-fd");

}

static int nano_set_socket_name(nano_socket *ns, SEXP value) {

  int xc;
  bool raw;
  switch (TYPEOF(value)) {
  case STRSXP: {
    const char *name = CHAR(STRING_ELT(value, 0));
    const size_t len = strlen(name);
    if (len >= NANO_SOCKNAME_MAX)
      return NNG_EINVAL;
    if ((xc = nng_socket_raw(ns->sock, &raw)))
      return xc;
    memcpy(ns->name, name, len + 1);
    return 0;
  }
  case NILSXP:
    return NNG_EINVAL;
  case REALSXP:
  case INTSXP:
  case LGLSXP:
    return NNG_EBADTYPE;
  default:
    Rf_error("type of `value` not supported");
  }

}

SEXP rnng_set_opt(SEXP object, SEXP opt, SEXP value) {

  const char *op = CHAR(STRING_ELT(opt, 0));
  const int typ = TYPEOF(value);
  int xc, val, sub;

  if (!NANO_PTR_CHECK(object, nano_SocketSymbol)) {

    nano_socket *ns = (nano_socket *) NANO_PTR(object);
    nng_socket sock = ns->sock;
    if (typ == VECSXP) {
      if (strncmp(op, "serial", 6))
        Rf_error("type of `value` not supported");
      NANO_SET_PROT(object, Rf_xlength(value) ? value : R_NilValue);
      xc = 0;
    } else if ((sub = nano_sub_op(op))) {
      xc = nano_subscribe_value(&sock, NULL, sub, value);
    } else if (!strcmp(op, "socket-name")) {
      nano_deprecate(NANO_DEPRECATED_SOCKET_NAME);
      xc = nano_set_socket_name(ns, value);
    } else if (nano_readonly_socket_opt(op)) {
      switch (typ) {
      case NILSXP: case STRSXP: case REALSXP: case INTSXP: case LGLSXP: break;
      default: Rf_error("type of `value` not supported");
      }
      xc = NNG_EREADONLY;
    } else switch (typ) {
    case NILSXP:
      xc = nano_unknown_or(nano_probe_socket(sock, op), NNG_EINVAL);
      break;
    case STRSXP:
      xc = nano_unknown_or(nano_probe_socket(sock, op), NNG_EBADTYPE);
      break;
    case REALSXP:
    case INTSXP:
      val = nano_integer(value);
      xc = nng_socket_set_ms(sock, op, (nng_duration) val);
      if (xc == 0) break;
      xc = nng_socket_set_size(sock, op, (size_t) val);
      if (xc == 0) break;
      xc = nng_socket_set_int(sock, op, val);
      if (xc == 0) break;
      xc = nano_unknown_or(nano_probe_socket(sock, op), NNG_EBADTYPE);
      break;
    case LGLSXP:
      xc = nng_socket_set_bool(sock, op, (bool) NANO_INTEGER(value));
      break;
    default:
      Rf_error("type of `value` not supported");
    }

  } else if (!NANO_PTR_CHECK(object, nano_ContextSymbol)) {

    nng_ctx *ctx = (nng_ctx *) NANO_PTR(object);
    if ((sub = nano_sub_op(op))) {
      xc = nano_subscribe_value(NULL, ctx, sub, value);
    } else switch (typ) {
    case NILSXP:
      xc = nano_unknown_or(nano_probe_ctx(*ctx, op), NNG_EINVAL);
      break;
    case STRSXP:
      xc = nano_unknown_or(nano_probe_ctx(*ctx, op), NNG_EBADTYPE);
      break;
    case REALSXP:
    case INTSXP:
      val = nano_integer(value);
      xc = nng_ctx_set_ms(*ctx, op, (nng_duration) val);
      if (xc == 0) break;
      xc = nng_ctx_set_size(*ctx, op, (size_t) val);
      if (xc == 0) break;
      xc = nng_ctx_set_int(*ctx, op, val);
      if (xc == 0) break;
      xc = nano_unknown_or(nano_probe_ctx(*ctx, op), NNG_EBADTYPE);
      break;
    case LGLSXP:
      xc = nng_ctx_set_bool(*ctx, op, (bool) NANO_INTEGER(value));
      break;
    default:
      Rf_error("type of `value` not supported");
    }

  } else if (!NANO_PTR_CHECK(object, nano_StreamSymbol)) {

    switch (typ) {
    case NILSXP:
    case STRSXP:
    case REALSXP:
    case INTSXP:
    case LGLSXP:
      xc = NNG_ENOTSUP;
      break;
    default:
      Rf_error("type of `value` not supported");
    }

  } else if (!NANO_PTR_CHECK(object, nano_ListenerSymbol)) {

    nng_listener *list = (nng_listener *) NANO_PTR(object);
    op = nano_listener_opt(op);
    if (!strcmp(op, "url")) {
      switch (typ) {
      case NILSXP: case STRSXP: case REALSXP: case INTSXP: case LGLSXP: break;
      default: Rf_error("type of `value` not supported");
      }
      xc = NNG_EREADONLY;
    } else switch (typ) {
    case NILSXP:
      xc = nano_unknown_or(nano_probe_listener(*list, op), NNG_EINVAL);
      break;
    case STRSXP:
      xc = nng_listener_set_string(*list, op, CHAR(STRING_ELT(value, 0)));
      break;
    case REALSXP:
    case INTSXP:
      val = nano_integer(value);
      xc = nng_listener_set_ms(*list, op, (nng_duration) val);
      if (xc == 0) break;
      xc = nng_listener_set_size(*list, op, (size_t) val);
      if (xc == 0) break;
      xc = nng_listener_set_int(*list, op, val);
      if (xc == 0) break;
      xc = nano_unknown_or(nano_probe_listener(*list, op), NNG_EBADTYPE);
      break;
    case LGLSXP:
      xc = nng_listener_set_bool(*list, op, (bool) NANO_INTEGER(value));
      break;
    default:
      Rf_error("type of `value` not supported");
    }

  } else if (!NANO_PTR_CHECK(object, nano_DialerSymbol)) {

    nng_dialer *dial = (nng_dialer *) NANO_PTR(object);
    if (!strcmp(op, "url")) {
      switch (typ) {
      case NILSXP: case STRSXP: case REALSXP: case INTSXP: case LGLSXP: break;
      default: Rf_error("type of `value` not supported");
      }
      xc = NNG_EREADONLY;
    } else switch (typ) {
    case NILSXP:
      xc = nano_unknown_or(nano_probe_dialer(*dial, op), NNG_EINVAL);
      break;
    case STRSXP:
      xc = nng_dialer_set_string(*dial, op, CHAR(STRING_ELT(value, 0)));
      break;
    case REALSXP:
    case INTSXP:
      val = nano_integer(value);
      xc = nng_dialer_set_ms(*dial, op, (nng_duration) val);
      if (xc == 0) break;
      xc = nng_dialer_set_size(*dial, op, (size_t) val);
      if (xc == 0) break;
      xc = nng_dialer_set_int(*dial, op, val);
      if (xc == 0) break;
      xc = nano_unknown_or(nano_probe_dialer(*dial, op), NNG_EBADTYPE);
      break;
    case LGLSXP:
      xc = nng_dialer_set_bool(*dial, op, (bool) NANO_INTEGER(value));
      break;
    default:
      Rf_error("type of `value` not supported");
    }

  } else {
    Rf_error("`object` is not a valid Socket, Context, Stream, Listener or Dialer");
  }

  if (xc)
    ERROR_OUT(xc);

  return object;

}

SEXP rnng_subscribe(SEXP object, SEXP value, SEXP sub) {

  const int op = NANO_INTEGER(sub) ? 1 : 2;
  nano_buf buf;
  int xc;

  if (!NANO_PTR_CHECK(object, nano_SocketSymbol)) {

    nng_socket sock = NANO_SOCKET(object);
    nano_encode(&buf, value);
    xc = nano_subscribe(&sock, NULL, op, buf.buf, buf.cur - (TYPEOF(value) == STRSXP));

  } else if (!NANO_PTR_CHECK(object, nano_ContextSymbol)) {

    nng_ctx *ctx = (nng_ctx *) NANO_PTR(object);
    nano_encode(&buf, value);
    xc = nano_subscribe(NULL, ctx, op, buf.buf, buf.cur - (TYPEOF(value) == STRSXP));

  } else {
    Rf_error("`object` is not a valid Socket or Context");
  }

  NANO_FREE(buf);
  if (xc)
    ERROR_OUT(xc);

  return object;

}

static SEXP nano_socket_opt(nano_socket *ns, const char *op, int *xc) {

  bool b;
  int i;
  uint16_t id;
  const char *str;

  if (!strcmp(op, "socket-name")) {
    nano_deprecate(NANO_DEPRECATED_SOCKET_NAME);
    if ((*xc = nng_socket_raw(ns->sock, &b))) return R_NilValue;
    return Rf_mkString(ns->name);
  }
  if (!strcmp(op, "recv-fd")) {
    if ((*xc = nng_socket_get_recv_poll_fd(ns->sock, &i))) return R_NilValue;
    return Rf_ScalarInteger(i);
  }
  if (!strcmp(op, "send-fd")) {
    if ((*xc = nng_socket_get_send_poll_fd(ns->sock, &i))) return R_NilValue;
    return Rf_ScalarInteger(i);
  }
  if (!strcmp(op, "raw")) {
    if ((*xc = nng_socket_raw(ns->sock, &b))) return R_NilValue;
    return Rf_ScalarLogical((int) b);
  }
  if (!strcmp(op, "protocol") || !strcmp(op, "peer")) {
    if ((*xc = op[0] == 'p' && op[1] == 'r' ? nng_socket_proto_id(ns->sock, &id) :
                                              nng_socket_peer_id(ns->sock, &id)))
      return R_NilValue;
    return Rf_ScalarInteger((int) id);
  }
  if (!strcmp(op, "protocol-name") || !strcmp(op, "peer-name")) {
    if ((*xc = op[1] == 'r' ? nng_socket_proto_name(ns->sock, &str) :
                              nng_socket_peer_name(ns->sock, &str)))
      return R_NilValue;
    return Rf_mkString(str);
  }

  *xc = NNG_ENOTSUP;
  return NULL;

}

SEXP rnng_get_opt(SEXP object, SEXP opt) {

  const char *op = CHAR(STRING_ELT(opt, 0));
  SEXP out;
  int xc, typ;
  nano_opt optval;

  if (!NANO_PTR_CHECK(object, nano_SocketSymbol)) {

    nano_socket *ns = (nano_socket *) NANO_PTR(object);
    out = nano_socket_opt(ns, op, &xc);
    if (out != NULL) {
      if (xc) ERROR_OUT(xc);
      return out;
    }
    for (;;) {
      xc = nng_socket_get_ms(ns->sock, op, &optval.d);
      if (xc == 0) { typ = 2; break; }
      xc = nng_socket_get_size(ns->sock, op, &optval.s);
      if (xc == 0) { typ = 3; break; }
      xc = nng_socket_get_int(ns->sock, op, &optval.i);
      if (xc == 0) { typ = 4; break; }
      xc = nng_socket_get_bool(ns->sock, op, &optval.b);
      typ = 5; break;
    }

  } else if (!NANO_PTR_CHECK(object, nano_ContextSymbol)) {

    nng_ctx *ctx = (nng_ctx *) NANO_PTR(object);
    for (;;) {
      xc = nng_ctx_get_ms(*ctx, op, &optval.d);
      if (xc == 0) { typ = 2; break; }
      xc = nng_ctx_get_size(*ctx, op, &optval.s);
      if (xc == 0) { typ = 3; break; }
      xc = nng_ctx_get_int(*ctx, op, &optval.i);
      if (xc == 0) { typ = 4; break; }
      xc = nng_ctx_get_bool(*ctx, op, &optval.b);
      typ = 5; break;
    }

  } else if (!NANO_PTR_CHECK(object, nano_StreamSymbol)) {

    nng_stream **st = (nng_stream **) NANO_PTR(object);
    for (;;) {
      xc = nng_stream_get_string(*st, op, &optval.str);
      if (xc == 0) { typ = 1; break; }
      xc = nng_stream_get_ms(*st, op, &optval.d);
      if (xc == 0) { typ = 2; break; }
      xc = nng_stream_get_size(*st, op, &optval.s);
      if (xc == 0) { typ = 3; break; }
      xc = nng_stream_get_int(*st, op, &optval.i);
      if (xc == 0) { typ = 4; break; }
      xc = nng_stream_get_bool(*st, op, &optval.b);
      if (xc == 0) { typ = 5; break; }
      xc = nng_stream_get_uint64(*st, op, &optval.u);
      typ = 6; break;
    }

  } else if (!NANO_PTR_CHECK(object, nano_ListenerSymbol)) {

    nng_listener *list = (nng_listener *) NANO_PTR(object);
    op = nano_listener_opt(op);
    if (!strcmp(op, "url")) {
      const nng_url *up;
      if ((xc = nng_listener_get_url(*list, &up)))
        ERROR_OUT(xc);
      return nano_url_string(up);
    }
    for (;;) {
      xc = nng_listener_get_string(*list, op, &optval.str);
      if (xc == 0) { typ = 1; break; }
      xc = nng_listener_get_ms(*list, op, &optval.d);
      if (xc == 0) { typ = 2; break; }
      xc = nng_listener_get_size(*list, op, &optval.s);
      if (xc == 0) { typ = 3; break; }
      xc = nng_listener_get_int(*list, op, &optval.i);
      if (xc == 0) { typ = 4; break; }
      xc = nng_listener_get_bool(*list, op, &optval.b);
      typ = 5; break;
    }

  } else if (!NANO_PTR_CHECK(object, nano_DialerSymbol)) {

    nng_dialer *dial = (nng_dialer *) NANO_PTR(object);
    if (!strcmp(op, "url")) {
      const nng_url *up;
      if ((xc = nng_dialer_get_url(*dial, &up)))
        ERROR_OUT(xc);
      return nano_url_string(up);
    }
    for (;;) {
      xc = nng_dialer_get_string(*dial, op, &optval.str);
      if (xc == 0) { typ = 1; break; }
      xc = nng_dialer_get_ms(*dial, op, &optval.d);
      if (xc == 0) { typ = 2; break; }
      xc = nng_dialer_get_size(*dial, op, &optval.s);
      if (xc == 0) { typ = 3; break; }
      xc = nng_dialer_get_int(*dial, op, &optval.i);
      if (xc == 0) { typ = 4; break; }
      xc = nng_dialer_get_bool(*dial, op, &optval.b);
      typ = 5; break;
    }

  } else {
    Rf_error("`object` is not a valid Socket, Context, Stream, Listener, or Dialer");
  }

  if (xc)
    ERROR_OUT(xc);

  switch (typ) {
  case 1:
    out = Rf_mkString(optval.str);
    break;
  case 2:
    out = Rf_ScalarInteger((int) optval.d);
    break;
  case 3:
    out = Rf_ScalarInteger((int) optval.s);
    break;
  case 4:
    out = Rf_ScalarInteger(optval.i);
    break;
  case 5:
    out = Rf_ScalarLogical((int) optval.b);
    break;
  default:
    out = Rf_ScalarReal((double) optval.u);
  }

  return out;

}

// statistics ------------------------------------------------------------------

SEXP rnng_stats_get(SEXP object, SEXP stat) {

  const char *statname = CHAR(STRING_ELT(stat, 0));
  SEXP out;
  int xc;
  nng_stat *nst;
  const nng_stat *sst;

  if (!NANO_PTR_CHECK(object, nano_SocketSymbol)) {
    nano_socket *ns = (nano_socket *) NANO_PTR(object);
    if (!strcmp(statname, "name")) {
      nano_deprecate(NANO_DEPRECATED_SOCKET_NAME);
      nng_mtx_lock(nano_dev_mtx);
      const int stopped = ns->state == NANO_SOCK_STOPPED;
      nng_mtx_unlock(nano_dev_mtx);
      return stopped ? R_NilValue : Rf_mkString(ns->name);
    }
    if ((xc = nng_stats_get(&nst)))
      ERROR_OUT(xc);
    sst = nng_stat_find_socket(nst, ns->sock);

  } else if (!NANO_PTR_CHECK(object, nano_ListenerSymbol)) {
    nng_listener *list = (nng_listener *) NANO_PTR(object);
    if (!strcmp(statname, "url")) {
      const nng_url *up;
      return nng_listener_get_url(*list, &up) ? R_NilValue : nano_url_string(up);
    }
    if ((xc = nng_stats_get(&nst)))
      ERROR_OUT(xc);
    sst = nng_stat_find_listener(nst, *list);

  } else if (!NANO_PTR_CHECK(object, nano_DialerSymbol)) {
    nng_dialer *dial = (nng_dialer *) NANO_PTR(object);
    if (!strcmp(statname, "url")) {
      const nng_url *up;
      return nng_dialer_get_url(*dial, &up) ? R_NilValue : nano_url_string(up);
    }
    if ((xc = nng_stats_get(&nst)))
      ERROR_OUT(xc);
    sst = nng_stat_find_dialer(nst, *dial);

  } else {
    Rf_error("`object` is not a valid Socket, Listener or Dialer");
  }

  sst = nng_stat_find(sst, statname);
  if (sst == NULL) {
    nng_stats_free(nst);
    return R_NilValue;
  }

  out = nng_stat_type(sst) == NNG_STAT_STRING ? Rf_mkString(nng_stat_string(sst)) : Rf_ScalarReal((double) nng_stat_value(sst));

  nng_stats_free(nst);
  return out;

}

// serialization config --------------------------------------------------------

SEXP rnng_serial_config(SEXP klass, SEXP sfunc, SEXP ufunc) {

  SEXP out;
  PROTECT(out = Rf_allocVector(VECSXP, 3));

  if (TYPEOF(klass) != STRSXP)
    Rf_error("`class` must be a character vector");
  SET_VECTOR_ELT(out, 0, klass);

  R_xlen_t xlen = XLENGTH(klass);
  if (Rf_xlength(sfunc) != xlen || Rf_xlength(ufunc) != xlen)
    Rf_error("`class`, `sfunc` and `ufunc` must all be the same length");

  switch (TYPEOF(sfunc)) {
  case VECSXP:
    SET_VECTOR_ELT(out, 1, sfunc);
    break;
  case CLOSXP:
  case SPECIALSXP:
  case BUILTINSXP: {
    SEXP slist = Rf_allocVector(VECSXP, 1);
    SET_VECTOR_ELT(out, 1, slist);
    SET_VECTOR_ELT(slist, 0, sfunc);
    break;
  }
  default:
    Rf_error("`sfunc` must be a function or list of functions");
  }

  switch (TYPEOF(ufunc)) {
  case VECSXP:
    SET_VECTOR_ELT(out, 2, ufunc);
    break;
  case CLOSXP:
  case SPECIALSXP:
  case BUILTINSXP: {
    SEXP ulist = Rf_allocVector(VECSXP, 1);
    SET_VECTOR_ELT(out, 2, ulist);
    SET_VECTOR_ELT(ulist, 0, ufunc);
    break;
  }
  default:
    Rf_error("`ufunc` must be a function or list of functions");
  }

  UNPROTECT(1);
  return out;

}

// specials --------------------------------------------------------------------

SEXP rnng_advance_rng_state(void) {

  GetRNGstate();
  (void) exp_rand();
  PutRNGstate();
  return R_NilValue;

}

SEXP rnng_traverse_precious(void) {

  SEXP list = nano_precious;
  int x = 0;
  for (SEXP head = CDR(list); head != R_NilValue; head = CDR(head))
    if (TAG(head) == R_NilValue) ++x;

  return Rf_ScalarInteger(x);

}

// native test harness: internal hooks for timings R-level tests cannot force

SEXP rnng_test_hook(SEXP what, SEXP x, SEXP y) {

  switch (nano_integer(what)) {
  case 1:
    nano_test_device_mode = nano_integer(x);
    break;
  case 2: {
    if (TYPEOF(x) != ENVSXP) break;
    const SEXP coreaio = nano_findVarInFrame(x, nano_AioSymbol, NULL);
    if (NANO_PTR_CHECK(coreaio, nano_AioSymbol)) break;
    nano_aio *aiop = (nano_aio *) NANO_PTR(coreaio);
    nng_aio_abort(aiop->aio, (nng_err) nano_integer(y));
    nng_aio_wait(aiop->aio);
    break;
  }
  case 3:
    nano_test_write_cap = (size_t) nano_integer(x);
    break;
  case 4:
    return nano_lib_harness(nano_integer(x));
  case 5:
    return nano_http_session_edit(x, y);
  case 6:
    return nano_http_client_probe(x);
  case 7:
    nano_deprecate_reset();
    break;
  case 8:
#ifdef NNG_STATIC_LIB
    return Rf_ScalarLogical(1);
#else
    return Rf_ScalarLogical(0);
#endif
  }

  return R_NilValue;

}
