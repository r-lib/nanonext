// nanonext - C level - Core Functions -----------------------------------------

#include "nanonext.h"

// internals -------------------------------------------------------------------

static int special_marker = 0;
static nano_serial_bundle nano_bundle;
static SEXP nano_eval_res;

static SEXP nano_eval_prot (void *call) {
  return Rf_eval((SEXP) call, R_GlobalEnv);
}

static void nano_write_msg(R_outpstream_t, void *, int);

static void nano_serial_release(R_outpstream_t stream) {
  if (stream->OutBytes == nano_write_msg)
    nng_msg_free((nng_msg *) stream->data);
  else
    free(((nano_buf *) stream->data)->buf);
}

static void nano_cleanup(void *data, Rboolean jump) {
  if (jump)
    nano_serial_release((R_outpstream_t) data);
}

static void nano_eval_safe (void *call) {
  nano_eval_res = Rf_eval((SEXP) call, R_GlobalEnv);
}

static void nano_write_bytes(R_outpstream_t stream, void *src, int len) {

  nano_buf *buf = (nano_buf *) stream->data;

  size_t req = buf->cur + (size_t) len;
  if (req > buf->len) {
    if (req > R_XLEN_T_MAX) {
      if (buf->len) free(buf->buf);
      Rf_error("serialization exceeds max length of raw vector");
    }
    do {
      buf->len += buf->len > NANONEXT_SERIAL_THR ? NANONEXT_SERIAL_THR : buf->len;
    } while (buf->len < req);
    unsigned char *nbuf = realloc(buf->buf, buf->len);
    if (nbuf == NULL) {
      free(buf->buf);
      Rf_error("memory allocation failed");
    }
    buf->buf = nbuf;
  }

  memcpy(buf->buf + buf->cur, src, len);
  buf->cur += len;

}

static void nano_write_msg(R_outpstream_t stream, void *src, int len) {

  nng_msg *msg = (nng_msg *) stream->data;

  const size_t req = nng_msg_len(msg) + (size_t) len;
  size_t cap = nng_msg_capacity(msg);
  if (req > cap) {
    if (req > R_XLEN_T_MAX) {
      nng_msg_free(msg);
      Rf_error("serialization exceeds max length of raw vector");
    }
    do {
      cap += cap > NANONEXT_SERIAL_THR ? NANONEXT_SERIAL_THR : cap;
    } while (cap < req);
    if (nng_msg_reserve(msg, cap)) {
      nng_msg_free(msg);
      Rf_error("memory allocation failed");
    }
  }

  nng_msg_append(msg, src, (size_t) len);

}

static void nano_read_bytes(R_inpstream_t stream, void *dst, int len) {

  nano_buf *buf = (nano_buf *) stream->data;
  if (buf->cur + len > buf->len) Rf_error("unserialization error");
  memcpy(dst, buf->buf + buf->cur, len);
  buf->cur += len;

}

static int nano_read_char(R_inpstream_t stream) {

  nano_buf *buf = (nano_buf *) stream->data;
  if (buf->cur >= buf->len) Rf_error("unserialization error");
  return buf->buf[buf->cur++];

}

// Serialization Hooks - this section only subject to copyright notice: --------

/*
 * MIT License
 *
 * Copyright (c) 2025 sakura authors
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 *
 */

static SEXP nano_serialize_hook(SEXP x, SEXP hook_func) {

  SEXP klass = nano_bundle.klass;
  int len = (int) XLENGTH(klass), match = 0, i;
  const SEXP *klass_p = STRING_PTR_RO(klass);

  for (i = 0; i < len; i++) {
    if (Rf_inherits(x, CHAR(klass_p[i]))) {
      match = 1;
      break;
    }
  }

  if (!match)
    return R_NilValue;

  R_outpstream_t stream = nano_bundle.outpstream;
  void (*OutBytes)(R_outpstream_t, void *, int) = stream->OutBytes;

  SEXP out, call;
  PROTECT(call = Rf_lcons(VECTOR_PTR_RO(hook_func)[i], Rf_cons(x, R_NilValue)));
  out = R_UnwindProtect(nano_eval_prot, call, nano_cleanup, stream, NULL);
  UNPROTECT(1);
  if (TYPEOF(out) != RAWSXP) {
    nano_serial_release(stream);
    Rf_error("Serialization function for `%s` did not return a raw vector", CHAR(klass_p[i]));
  }

  uint64_t size = XLENGTH(out);
  char size_string[21];
  snprintf(size_string, sizeof(size_string), "%020" PRIu64, size);

  static int int_0 = 0;
  static int int_1 = 1;
  static int int_20 = 20;
  static int int_charsxp = CHARSXP;
  static int int_persistsxp = 247;

  OutBytes(stream, &int_persistsxp, sizeof(int)); // 4
  OutBytes(stream, &int_0, sizeof(int));          // 8
  OutBytes(stream, &int_1, sizeof(int));          // 12
  OutBytes(stream, &int_charsxp, sizeof(int));    // 16
  OutBytes(stream, &int_20, sizeof(int));         // 20
  OutBytes(stream, &size_string[0], 20);          // 40

  unsigned char *src = (unsigned char *) DATAPTR_RO(out);
  while (size > NANONEXT_CHUNK_SIZE) {
    OutBytes(stream, src, NANONEXT_CHUNK_SIZE);
    src += NANONEXT_CHUNK_SIZE;
    size -= NANONEXT_CHUNK_SIZE;
  }
  OutBytes(stream, src, (int) size);
  OutBytes(stream, &i, sizeof(int));              // 4

  return R_BlankScalarString;

}

static SEXP nano_unserialize_hook(SEXP x, SEXP hook_func) {

  R_inpstream_t stream = nano_bundle.inpstream;
  void (*InBytes)(R_inpstream_t, void *, int) = stream->InBytes;

  const char *size_string = CHAR(STRING_ELT(x, 0));
  uint64_t size = strtoull(size_string, NULL, 10);

  SEXP raw, call, out;
  PROTECT(raw = Rf_allocVector(RAWSXP, size));
  unsigned char *dest = (unsigned char *) DATAPTR_RO(raw);
  while (size > NANONEXT_CHUNK_SIZE) {
    InBytes(stream, dest, NANONEXT_CHUNK_SIZE);
    dest += NANONEXT_CHUNK_SIZE;
    size -= NANONEXT_CHUNK_SIZE;
  }
  InBytes(stream, dest, (int) size);

  int i;
  InBytes(stream, &i, 4);

  char buf[20];
  InBytes(stream, buf, 20);

  PROTECT(call = Rf_lcons(VECTOR_PTR_RO(hook_func)[i], Rf_cons(raw, R_NilValue)));
  const Rboolean ok = R_ToplevelExec(nano_eval_safe, call);
  out = nano_eval_res;

  UNPROTECT(2);
  return ok ? out : mk_error(NNG_EINTERNAL);

}

// functions with forward definitions in nanonext.h ----------------------------

void dialer_finalizer(SEXP xptr) {

  if (NANO_PTR(xptr) == NULL || nano_forked) return;
  nng_dialer *xp = (nng_dialer *) NANO_PTR(xptr);
  nng_dialer_close(*xp);
  free(xp);

}

void listener_finalizer(SEXP xptr) {

  if (NANO_PTR(xptr) == NULL || nano_forked) return;
  nng_listener *xp = (nng_listener *) NANO_PTR(xptr);
  nng_listener_close(*xp);
  free(xp);

}

int nano_socket_open(nano_socket **sp, int (*opener)(nng_socket *)) {

  int xc;
  nano_socket *s = calloc(1, sizeof(nano_socket));
  if (s == NULL)
    return NNG_ENOMEM;

  if ((xc = opener(&s->sock))) {
    free(s);
    return xc;
  }
  // NNG copies the receive limit to endpoints at creation, so it must be set
  // before any dialer or listener: zero keeps nanonext's unlimited default
  if ((xc = nng_socket_set_size(s->sock, NNG_OPT_RECVMAXSZ, 0))) {
    nng_socket_close(s->sock);
    free(s);
    return xc;
  }
  snprintf(s->name, sizeof(s->name), "%d", nng_socket_id(s->sock));
  s->state = NANO_SOCK_CALLER;
  s->refs = 1;
  *sp = s;
  return 0;

}

// called under nano_dev_mtx
void nano_socket_release(nano_socket *s) {

  if (--s->refs == 0)
    free(s);

}

void socket_finalizer(SEXP xptr) {

  if (NANO_PTR(xptr) == NULL || nano_forked) return;
  nano_socket *s = (nano_socket *) NANO_PTR(xptr);
  nng_mtx_lock(nano_dev_mtx);
  const int owned = s->state == NANO_SOCK_CALLER;
  if (owned)
    s->state = NANO_SOCK_STOPPED;
  nng_mtx_unlock(nano_dev_mtx);
  if (owned)
    nng_socket_close(s->sock);
  nng_mtx_lock(nano_dev_mtx);
  nano_socket_release(s);
  nng_mtx_unlock(nano_dev_mtx);

}

void tls_finalizer(SEXP xptr) {

  if (NANO_PTR(xptr) == NULL || nano_forked) return;
  nng_tls_config *xp = (nng_tls_config *) NANO_PTR(xptr);
  nng_tls_config_free(xp);

}

static int nano_deprecate_warned[NANO_DEPRECATED_COUNT];

void nano_deprecate(const nano_deprecation which) {

  static const char *msg[NANO_DEPRECATED_COUNT] = {
    [NANO_DEPRECATED_BOUND_PORT] =
      "option 'tcp-bound-port' is deprecated and will be removed in a future major release: use 'bound-port' instead",
    [NANO_DEPRECATED_SOCKET_NAME] =
      "socket names (option 'socket-name' and statistic 'name') are deprecated and will be removed in a future major release: keep track of names in R instead"
  };

  if (!nano_deprecate_warned[which]) {
    nano_deprecate_warned[which] = 1;
    Rf_warningcall(R_NilValue, "%s", msg[which]);
  }

}

void nano_deprecate_reset(void) {

  memset(nano_deprecate_warned, 0, sizeof(nano_deprecate_warned));

}

SEXP mk_error(const int xc) {

  SEXP err = Rf_ScalarInteger(xc);
  Rf_classgets(err, nano_error);
  return err;

}

SEXP mk_error_data(const int xc) {

  SEXP env, err;
  PROTECT(env = R_NewEnv(R_NilValue, 0, 0));
  Rf_classgets(env, xc < 0 ? nano_sendAio : nano_recvAio);
  PROTECT(err = Rf_ScalarInteger(abs(xc)));
  Rf_classgets(err, nano_error);
  Rf_defineVar(nano_ValueSymbol, err, env);
  Rf_defineVar(xc < 0 ? nano_ResultSymbol : nano_DataSymbol, err, env);
  UNPROTECT(2);
  return env;

}

SEXP nano_raw_char(const unsigned char *buf, const size_t sz) {

  SEXP out;
  const unsigned char *nul = sz ? memchr(buf, 0, sz) : NULL;
  size_t i = nul == NULL ? sz : (size_t) (nul - buf);
  if (sz - i > 1) {
    Rf_warningcall_immediate(R_NilValue, "data could not be converted to a character string");
    out = Rf_allocVector(RAWSXP, sz);
    memcpy(NANO_DATAPTR(out), buf, sz);
    return out;
  }

  PROTECT(out = Rf_allocVector(STRSXP, 1));
  SET_STRING_ELT(out, 0, Rf_mkCharLenCE((const char *) buf, (int) i, CE_NATIVE));

  UNPROTECT(1);
  return out;

}

SEXP nano_findVarInFrame(const SEXP env, const SEXP sym, int *found) {

  SEXP frame = CAR(env);  // FRAME
  while (frame != R_NilValue) {
    if (TAG(frame) == sym) {
      if (found != NULL) *found = 1;
      return CAR(frame); // BINDING_VALUE
    }
    frame = CDR(frame);
  }
  if (found != NULL) *found = 0;
  return R_NilValue;

}

SEXP nano_url_string(const nng_url *up) {

  const int len = nng_url_sprintf(NULL, 0, up);
  char *buf = R_alloc((size_t) len + 1, 1);
  nng_url_sprintf(buf, (size_t) len + 1, up);
  return Rf_mkString(buf);

}

// an unset port is resolved by NNG on binding, in which case the listener URL
// carries the ephemeral port: otherwise the user-supplied URL is kept
SEXP nano_listener_url(nng_listener l, SEXP url) {

  nng_url *up;
  const nng_url *lp;
  if (nng_url_parse(&up, CHAR(STRING_ELT(url, 0))))
    return url;
  const int unset = nng_url_port(up) == 0;
  nng_url_free(up);
  if (unset && nng_listener_get_url(l, &lp) == 0 && nng_url_port(lp) != 0)
    return nano_url_string(lp);

  return url;

}

static void nano_serialize_stream(R_outpstream_t stream, R_pstream_data_t data,
                                  void (*out)(R_outpstream_t, void *, int),
                                  SEXP object, SEXP hook, int header) {

  R_InitOutPStream(
    stream,
    data,
    R_pstream_binary_format,
    NANONEXT_SERIAL_VER,
    NULL,
    out,
    hook != R_NilValue ? nano_serialize_hook : NULL,
    hook != R_NilValue ? VECTOR_PTR_RO(hook)[1] : R_NilValue
  );

  if (header || special_marker) {
    unsigned char marker[8] = {0x7, 0, 0, (unsigned char) special_marker, 0, 0, 0, 0};
    if (header)
      memcpy(marker + 4, &header, sizeof(int));
    out(stream, marker, 8);
  }

  if (hook != R_NilValue) {
    nano_bundle.klass = VECTOR_PTR_RO(hook)[0];
    nano_bundle.outpstream = stream;
  }

  R_Serialize(object, stream);

}

void nano_serialize(nano_buf *buf, SEXP object, SEXP hook, int header) {

  NANO_ALLOC(buf, NANONEXT_INIT_BUFSIZE);
  struct R_outpstream_st output_stream;
  nano_serialize_stream(&output_stream, (R_pstream_data_t) buf, nano_write_bytes,
                        object, hook, header);

}

int nano_serialize_msg(nng_msg **msgp, SEXP object, SEXP hook, int header) {

  size_t hint = NANONEXT_INIT_BUFSIZE;
  if (!ALTREP(object)) switch (TYPEOF(object)) {
  case REALSXP: hint += sizeof(double) * (size_t) XLENGTH(object); break;
  case INTSXP:
  case LGLSXP: hint += sizeof(int) * (size_t) XLENGTH(object); break;
  case CPLXSXP: hint += 2 * sizeof(double) * (size_t) XLENGTH(object); break;
  case RAWSXP: hint += (size_t) XLENGTH(object); break;
  }

  int xc;
  nng_msg *msg = NULL;
  if ((xc = nng_msg_alloc(&msg, 0)))
    return xc;
  if ((xc = nng_msg_reserve(msg, hint))) {
    nng_msg_free(msg);
    return xc;
  }

  struct R_outpstream_st output_stream;
  nano_serialize_stream(&output_stream, (R_pstream_data_t) msg, nano_write_msg,
                        object, hook, header);

  *msgp = msg;
  return 0;

}

int nano_msg_encode(nng_msg **msgp, const SEXP data, const int raw, SEXP hook, const int header) {

  if (!raw)
    return nano_serialize_msg(msgp, data, hook, header);

  nano_buf buf;
  nano_encode(&buf, data);
  const int xc = nng_msg_alloc(msgp, buf.cur);
  if (xc == 0 && buf.cur)
    memcpy(nng_msg_body(*msgp), buf.buf, buf.cur);
  NANO_FREE(buf);
  return xc;

}

SEXP nano_unserialize(unsigned char *buf, size_t sz, SEXP hook) {

  int match = 0;
  size_t cur;

  if (sz > 12) {
    switch (buf[0]) {
    case 0x41:
    case 0x42:
    case 0x58:
      cur = 0;
      match = 1;
      break;
    case 0x7:
      cur = 8;
      match = 1;
      break;
    }
  }

  if (!match) {
    Rf_warningcall_immediate(R_NilValue, "received data could not be unserialized");
    return nano_decode(buf, sz, 8, R_NilValue);
  }

  nano_buf nbuf = {.buf = buf, .len = sz, .cur = cur};

  struct R_inpstream_st input_stream;

  if (hook != R_NilValue) {
    nano_bundle.inpstream = &input_stream;
  }

  R_InitInPStream(
    &input_stream,
    (R_pstream_data_t) &nbuf,
    R_pstream_any_format,
    nano_read_char,
    nano_read_bytes,
    hook != R_NilValue ? nano_unserialize_hook : NULL,
    hook != R_NilValue ? VECTOR_PTR_RO(hook)[2] : R_NilValue
  );

  return R_Unserialize(&input_stream);

}

SEXP nano_decode(unsigned char *buf, const size_t sz, const uint8_t mod, SEXP hook) {

  SEXP data;
  size_t size;

  switch (mod) {
  case 2: {
    R_xlen_t n = 0;
    for (size_t k = 0; k < sz; k++)
      n += (buf[k] == '\0');
    if (sz && buf[sz - 1] != '\0')
      n++;
    PROTECT(data = Rf_allocVector(STRSXP, n));
    R_xlen_t i;
    size_t np = 0;
    for (i = 0; i < n; i++) {
      const unsigned char *nul = memchr(buf + np, 0, sz - np);
      size_t j = nul == NULL ? sz : (size_t) (nul - buf);
      SEXP res = Rf_mkCharLenCE((const char *) (buf + np), (int) (j - np), CE_NATIVE);
      if (res == R_NilValue) break;
      SET_STRING_ELT(data, i, res);
      np = j < sz ? j + 1 : sz;
    }
    if (i < n)
      data = Rf_xlengthgets(data, i);
    UNPROTECT(1);
    return data;
  }
  case 3:
    size = 2 * sizeof(double);
    if (sz % size) {
      Rf_warningcall_immediate(R_NilValue, "received data could not be converted to complex");
      data = Rf_allocVector(RAWSXP, sz);
    } else {
      data = Rf_allocVector(CPLXSXP, sz / size);
    }
    break;
  case 4:
    size = sizeof(double);
    if (sz % size) {
      Rf_warningcall_immediate(R_NilValue, "received data could not be converted to double");
      data = Rf_allocVector(RAWSXP, sz);
    } else {
      data = Rf_allocVector(REALSXP, sz / size);
    }
    break;
  case 5:
    size = sizeof(int);
    if (sz % size) {
      Rf_warningcall_immediate(R_NilValue, "received data could not be converted to integer");
      data = Rf_allocVector(RAWSXP, sz);
    } else {
      data = Rf_allocVector(INTSXP, sz / size);
    }
    break;
  case 6:
    size = sizeof(int);
    if (sz % size) {
      Rf_warningcall_immediate(R_NilValue, "received data could not be converted to logical");
      data = Rf_allocVector(RAWSXP, sz);
    } else {
      data = Rf_allocVector(LGLSXP, sz / size);
    }
    break;
  case 7:
    size = sizeof(double);
    if (sz % size) {
      Rf_warningcall_immediate(R_NilValue, "received data could not be converted to numeric");
      data = Rf_allocVector(RAWSXP, sz);
    } else {
      data = Rf_allocVector(REALSXP, sz / size);
    }
    break;
  case 8:
    data = Rf_allocVector(RAWSXP, sz);
    break;
  case 9:
    return nano_raw_char(buf, sz);
  default:
    return nano_unserialize(buf, sz, hook);
  }

  if (sz)
    memcpy(NANO_DATAPTR(data), buf, sz);

  return data;

}

void nano_encode(nano_buf *enc, const SEXP object) {

  switch (TYPEOF(object)) {
  case STRSXP: {
    const char *s;
    R_xlen_t xlen = XLENGTH(object);
    if (xlen == 1) {
      s = CHAR(STRING_ELT(object, 0));
      NANO_INIT(enc, (unsigned char *) s, strlen(s) + 1);
      break;
    }
    R_xlen_t i;
    size_t slen, outlen = 0;
    const SEXP *object_p = STRING_PTR_RO(object);
    for (i = 0; i < xlen; i++)
      outlen += strlen(CHAR(object_p[i])) + 1;
    NANO_ALLOC(enc, outlen);
    for (i = 0; i < xlen; i++) {
      s = CHAR(object_p[i]);
      slen = strlen(s) + 1;
      memcpy(enc->buf + enc->cur, s, slen);
      enc->cur += slen;
    }
    break;
  }
  case REALSXP:
    NANO_INIT(enc, (unsigned char *) DATAPTR_RO(object), XLENGTH(object) * sizeof(double));
    break;
  case INTSXP:
  case LGLSXP:
    NANO_INIT(enc, (unsigned char *) DATAPTR_RO(object), XLENGTH(object) * sizeof(int));
    break;
  case CPLXSXP:
    NANO_INIT(enc, (unsigned char *) DATAPTR_RO(object), XLENGTH(object) * 2 * sizeof(double));
    break;
  case RAWSXP:
    NANO_INIT(enc, (unsigned char *) DATAPTR_RO(object), XLENGTH(object));
    break;
  case NILSXP:
    NANO_INIT(enc, NULL, 0);
    break;
  default:
    Rf_error("`data` must be an atomic vector type or NULL to send in mode 'raw'");
  }

}

int nano_encode_mode(const SEXP mode) {

  if (TYPEOF(mode) == INTSXP)
    return NANO_INTEGER(mode) == 2;

  const char *mod = CHAR(STRING_ELT(mode, 0));
  const size_t slen = strlen(mod);

  switch (slen) {
  case 3:
    if (!memcmp(mod, "raw", slen)) return 1;
    break;
  case 6:
    if (!memcmp(mod, "serial", slen)) return 0;
    break;
  }

  Rf_error("`mode` should be one of: serial, raw");

}

uint8_t nano_matcharg(const SEXP mode) {

  if (TYPEOF(mode) == INTSXP)
    return (uint8_t) NANO_INTEGER(mode);

  const char *mod = CHAR(STRING_ELT(mode, 0));
  size_t slen = strlen(mod);
  uint8_t i;
  switch (slen) {
  case 3:
    if (!memcmp(mod, "raw", slen)) { i = 8; break; }
    goto fail;
  case 6:
    if (!memcmp(mod, "serial", slen)) { i = 1; break; }
    if (!memcmp(mod, "double", slen)) { i = 4; break; }
    if (!memcmp(mod, "string", slen)) { i = 9; break; }
    goto fail;
  case 7:
    if (!memcmp(mod, "integer", slen)) { i = 5; break; }
    if (!memcmp(mod, "numeric", slen)) { i = 7; break; }
    if (!memcmp(mod, "logical", slen)) { i = 6; break; }
    if (!memcmp(mod, "complex", slen)) { i = 3; break; }
    goto fail;
  case 9:
    if (!memcmp(mod, "character", slen)) { i = 2; break; }
    goto fail;
  default:
    goto fail;
  }

  return i;

  fail:
  Rf_error("`mode` should be one of: serial, character, complex, double, integer, logical, numeric, raw, string");

}

SEXP rnng_eval_safe(SEXP arg) {

  if (R_ToplevelExec(nano_eval_safe, arg))
    return nano_eval_res;

  SEXP res = Rf_allocVector(RAWSXP, 1);
  RAW(res)[0] = 0;
  return res;

}

// specials --------------------------------------------------------------------

SEXP rnng_marker_set(SEXP x) {

  special_marker = NANO_INTEGER(x);
  return x;

}

