// nanonext - C level - ncurl --------------------------------------------------

#define NANONEXT_HTTP
#include "nanonext.h"

// internals -------------------------------------------------------------------

static void nano_tmpl_free(nano_http_tmpl *t) {

  free(t->uri);
  free(t->method);
  for (int i = 0; i < t->count; i++) {
    free(t->names[i]);
    free(t->values[i]);
  }
  free(t->names);
  free(t->values);
  free(t->body);
  memset(t, 0, sizeof(nano_http_tmpl));

}

static int nano_tmpl_set_uri(nano_http_tmpl *t, const char *path, const char *query) {

  if (path == NULL || path[0] == '\0')
    path = "/";
  const size_t len = strlen(path) + (query != NULL ? strlen(query) + 1 : 0) + 1;
  char *uri = malloc(len);
  if (uri == NULL)
    return NNG_ENOMEM;
  if (query != NULL)
    snprintf(uri, len, "%s?%s", path, query);
  else
    snprintf(uri, len, "%s", path);
  free(t->uri);
  t->uri = uri;
  return 0;

}

static int nano_tmpl_set_method(nano_http_tmpl *t, SEXP method) {

  char *mthd = NULL;
  if (method != R_NilValue && (mthd = strdup(CHAR(STRING_ELT(method, 0)))) == NULL)
    return NNG_ENOMEM;
  free(t->method);
  t->method = mthd;
  return 0;

}

static int nano_tmpl_set_headers(nano_http_tmpl *t, SEXP headers) {

  for (int i = 0; i < t->count; i++) {
    free(t->names[i]);
    free(t->values[i]);
  }
  free(t->names);
  free(t->values);
  t->names = t->values = NULL;
  t->count = 0;

  if (headers == R_NilValue)
    return 0;
  const R_xlen_t hlen = XLENGTH(headers);
  SEXP hnames = Rf_getAttrib(headers, R_NamesSymbol);
  if (TYPEOF(hnames) != STRSXP || XLENGTH(hnames) != hlen || hlen == 0)
    return 0;
  if (TYPEOF(headers) != STRSXP && TYPEOF(headers) != VECSXP)
    return 0;

  t->names = calloc((size_t) hlen, sizeof(char *));
  t->values = calloc((size_t) hlen, sizeof(char *));
  if (t->names == NULL || t->values == NULL)
    return NNG_ENOMEM;

  const SEXP *hnames_p = STRING_PTR_RO(hnames);
  for (R_xlen_t i = 0; i < hlen; i++) {
    const char *value;
    if (TYPEOF(headers) == STRSXP) {
      value = CHAR(STRING_ELT(headers, i));
    } else {
      SEXP h = VECTOR_ELT(headers, i);
      if (TYPEOF(h) != STRSXP || XLENGTH(h) == 0)
        continue;
      value = CHAR(STRING_ELT(h, 0));
    }
    char *name = strdup(CHAR(hnames_p[i]));
    char *val = strdup(value);
    if (name == NULL || val == NULL) {
      free(name);
      free(val);
      return NNG_ENOMEM;
    }
    t->names[t->count] = name;
    t->values[t->count] = val;
    t->count++;
  }
  return 0;

}

static int nano_tmpl_set_body(nano_http_tmpl *t, SEXP data) {

  const unsigned char *buf = NULL;
  size_t len = 0;
  switch (TYPEOF(data)) {
  case STRSXP:
    buf = (const unsigned char *) CHAR(STRING_ELT(data, 0));
    len = strlen((const char *) buf);
    break;
  case RAWSXP:
    buf = (const unsigned char *) DATAPTR_RO(data);
    len = (size_t) XLENGTH(data);
    break;
  }

  unsigned char *body = NULL;
  if (len && (body = malloc(len)) == NULL)
    return NNG_ENOMEM;
  if (len)
    memcpy(body, buf, len);
  free(t->body);
  t->body = body;
  t->blen = len;
  return 0;

}

static int nano_tmpl_init(nano_http_tmpl *t, const nng_url *url, SEXP method,
                          SEXP headers, SEXP data) {

  int xc;
  nano_tmpl_free(t);
  if ((xc = nano_tmpl_set_uri(t, nng_url_path(url), nng_url_query(url))) ||
      (xc = nano_tmpl_set_method(t, method)) ||
      (xc = nano_tmpl_set_headers(t, headers)) ||
      (xc = nano_tmpl_set_body(t, data)))
    nano_tmpl_free(t);
  return xc;

}

// a reset connection keeps only its host: every other request field is
// reapplied from the template before each transaction
static int nano_tmpl_apply(nng_http *conn, nano_http_tmpl *t) {

  int xc;
  if ((xc = nng_http_set_uri(conn, t->uri, NULL)))
    return xc;
  if (t->method != NULL)
    nng_http_set_method(conn, t->method);
  for (int i = 0; i < t->count; i++) {
    if ((xc = nng_http_set_header(conn, t->names[i], t->values[i])))
      return xc;
  }
  if (t->blen)
    nng_http_set_body(conn, t->body, t->blen);
  return 0;

}

static int nano_handle_tls(nano_handle *h, SEXP tls) {

  if (strcmp(nng_url_scheme(h->url), "https"))
    return 0;

  int xc;
  if (tls == R_NilValue) {
    if ((xc = nng_tls_config_alloc(&h->cfg, NNG_TLS_MODE_CLIENT)) ||
        (xc = nng_tls_config_server_name(h->cfg, nng_url_hostname(h->url))) ||
        (xc = nng_tls_config_auth_mode(h->cfg, NNG_TLS_AUTH_MODE_NONE)))
      return xc;
  } else {
    h->cfg = (nng_tls_config *) NANO_PTR(tls);
    nng_tls_config_hold(h->cfg);
    // tolerate NNG_EBUSY when re-applying server name (SNI) on a reused config
    xc = nng_tls_config_server_name(h->cfg, nng_url_hostname(h->url));
    if (xc && xc != NNG_EBUSY)
      return xc;
  }

  return nng_http_client_set_tls(h->cli, h->cfg);

}

static int nano_handle_init(nano_handle *h, SEXP method, SEXP headers,
                            SEXP data, SEXP tls) {

  int xc;
  if ((xc = nano_tmpl_init(&h->tmpl, h->url, method, headers, data)) ||
      (xc = nng_http_client_alloc(&h->cli, h->url)) ||
      (xc = nano_handle_tls(h, tls)))
    return xc;
  return 0;

}

// the single owner of each connection: a failed or cancelled transaction is
// connection-fatal, and closing frees the connection, so it is closed once
static void nano_handle_close_conn(nano_handle *h) {

  if (h->conn != NULL) {
    nng_http_close(h->conn);
    h->conn = NULL;
  }

}

static void nano_handle_release(nano_handle *h) {

  nano_handle_close_conn(h);
  if (h->cli != NULL) {
    nng_http_client_free(h->cli);
    h->cli = NULL;
  }
  if (h->cfg != NULL) {
    nng_tls_config_free(h->cfg);
    h->cfg = NULL;
  }
  nano_tmpl_free(&h->tmpl);

}

static SEXP nano_all_headers(nng_http *conn) {

  const char *key, *val;
  void *ptr = NULL;
  int count = 0;
  while (nng_http_next_header(conn, &key, &val, &ptr))
    count++;

  if (count == 0)
    return R_NilValue;

  SEXP rvec, rnames;
  PROTECT(rvec = Rf_allocVector(VECSXP, count));
  rnames = Rf_allocVector(STRSXP, count);
  Rf_namesgets(rvec, rnames);

  int i = 0;
  ptr = NULL;
  while (i < count && nng_http_next_header(conn, &key, &val, &ptr)) {
    SET_STRING_ELT(rnames, i, Rf_mkChar(key));
    SET_VECTOR_ELT(rvec, i, Rf_mkString(val));
    i++;
  }

  UNPROTECT(1);
  return rvec;

}

static SEXP nano_response_headers(nng_http *conn, SEXP response, const int relo) {

  if (response != R_NilValue && TYPEOF(response) == LGLSXP && LOGICAL(response)[0] == 1)
    return nano_all_headers(conn);

  int chk_resp = response != R_NilValue && TYPEOF(response) == STRSXP;
  SEXP rvec = R_NilValue;

  if (relo) {
    if (chk_resp) {
      const R_xlen_t rlen = XLENGTH(response);
      PROTECT(response = Rf_xlengthgets(response, rlen + 1));
      SET_STRING_ELT(response, rlen, Rf_mkChar("Location"));
    } else {
      PROTECT(response = Rf_mkString("Location"));
      chk_resp = 1;
    }
  }

  if (chk_resp) {
    const R_xlen_t rlen = XLENGTH(response);
    PROTECT(rvec = Rf_allocVector(VECSXP, rlen));
    Rf_namesgets(rvec, response);
    const SEXP *response_p = STRING_PTR_RO(response);
    for (R_xlen_t i = 0; i < rlen; i++) {
      const char *r = nng_http_get_header(conn, CHAR(response_p[i]));
      SET_VECTOR_ELT(rvec, i, r == NULL ? R_NilValue : Rf_mkString(r));
    }
    UNPROTECT(1);
  }
  if (relo) UNPROTECT(1);

  return rvec;

}

static SEXP nano_response_body(nng_http *conn, const int convert) {

  void *dat;
  size_t sz;
  SEXP vec;
  nng_http_get_body(conn, &dat, &sz);

  if (convert) {
    vec = nano_raw_char(dat, sz);
  } else {
    vec = Rf_allocVector(RAWSXP, sz);
    if (sz)
      memcpy(NANO_DATAPTR(vec), dat, sz);
  }
  return vec;

}

static SEXP nano_response_list(nng_http *conn, SEXP response, const int relo, const int convert) {

  const char *names[] = {"status", "headers", "data", ""};
  SEXP out;
  PROTECT(out = Rf_mkNamed(VECSXP, names));
  SET_VECTOR_ELT(out, 0, Rf_ScalarInteger((int) nng_http_get_status(conn)));
  SET_VECTOR_ELT(out, 1, nano_response_headers(conn, response, relo));
  SET_VECTOR_ELT(out, 2, nano_response_body(conn, convert));
  UNPROTECT(1);
  return out;

}

static SEXP mk_error_haio(const int xc, SEXP env) {

  SEXP err;
  PROTECT(err = Rf_ScalarInteger(xc));
  Rf_classgets(err, nano_error);
  Rf_defineVar(nano_ResultSymbol, err, env);
  Rf_defineVar(nano_ProtocolSymbol, err, env);
  Rf_defineVar(nano_ValueSymbol, err, env);
  Rf_defineVar(nano_AioSymbol, R_NilValue, env);
  UNPROTECT(1);
  return err;

}

static SEXP mk_error_ncurl(const int xc) {

  const char *names[] = {"status", "headers", "data", ""};
  SEXP out, err;
  PROTECT(out = Rf_mkNamed(VECSXP, names));
  PROTECT(err = Rf_ScalarInteger(xc));
  Rf_classgets(err, nano_error);
  SET_VECTOR_ELT(out, 0, err);
  SET_VECTOR_ELT(out, 1, err);
  SET_VECTOR_ELT(out, 2, err);
  UNPROTECT(2);
  return out;

}

static SEXP mk_error_ncurlaio(const int xc) {

  SEXP env, err;
  PROTECT(env = R_NewEnv(R_NilValue, 0, 0));
  NANO_CLASS2(env, "ncurlAio", "recvAio");
  PROTECT(err = Rf_ScalarInteger(xc));
  Rf_classgets(err, nano_error);
  Rf_defineVar(nano_ResultSymbol, err, env);
  Rf_defineVar(nano_StatusSymbol, err, env);
  Rf_defineVar(nano_ProtocolSymbol, err, env);
  Rf_defineVar(nano_HeadersSymbol, err, env);
  Rf_defineVar(nano_ValueSymbol, err, env);
  Rf_defineVar(nano_DataSymbol, err, env);
  UNPROTECT(2);
  return env;

}

// aio completion callbacks ----------------------------------------------------

// connect and transaction run on one aio: the cancel flag is read under the
// lock that also orders the transaction's start, so a stop requested between
// the two stages is never lost to the aio reset at the start of the second
static void haio_complete(void *arg) {

  nano_aio *haio = (nano_aio *) arg;
  nano_handle *handle = (nano_handle *) haio->next;
  int res = nng_aio_result(haio->aio);
  void *cb;

  nng_mtx_lock(nano_aio_mtx);
  if (handle->conn == NULL && res == 0) {
    handle->conn = nng_aio_get_output(haio->aio, 0);
    if (handle->cancel) {
      res = NNG_ECANCELED;
    } else if ((res = nano_tmpl_apply(handle->conn, &handle->tmpl)) == 0) {
      nng_http_transact(handle->conn, haio->aio);
      nng_mtx_unlock(nano_aio_mtx);
      return;
    }
  }
  haio->result = res - !res;
  cb = haio->cb;
  nng_mtx_unlock(nano_aio_mtx);

  if (cb != NULL)
    later2(haio_invoke_cb, cb);

}

void nano_http_stop_begin(nano_aio *haio) {

  nano_handle *handle = (nano_handle *) haio->next;
  nng_mtx_lock(nano_aio_mtx);
  handle->cancel = 1;
  nng_mtx_unlock(nano_aio_mtx);

}

void nano_http_stop_end(nano_aio *haio) {

  if (haio->result > 0)
    nano_handle_close_conn((nano_handle *) haio->next);

}

// finalisers ------------------------------------------------------------------

static void haio_finalizer(SEXP xptr) {

  if (NANO_PTR(xptr) == NULL || nano_forked) return;
  if (NANO_FINALIZED) { R_ClearExternalPtr(xptr); return; }
  nano_aio *xp = (nano_aio *) NANO_PTR(xptr);
  nano_handle *handle = (nano_handle *) xp->next;
  nng_aio_free(xp->aio);
  nano_handle_release(handle);
  nng_url_free(handle->url);
  free(handle);
  free(xp);

}

static void session_finalizer(SEXP xptr) {

  if (NANO_PTR(xptr) == NULL || nano_forked) return;
  if (NANO_FINALIZED) { R_ClearExternalPtr(xptr); return; }
  nano_aio *xp = (nano_aio *) NANO_PTR(xptr);
  nano_handle *handle = (nano_handle *) xp->next;
  nng_aio_free(xp->aio);
  nano_handle_release(handle);
  nng_url_free(handle->url);
  free(handle);
  free(xp);

}

// ncurl - internal ------------------------------------------------------------

static inline SEXP create_aio_http(SEXP env, nano_aio *haio, int typ) {

  nano_handle *handle = (nano_handle *) haio->next;

  if (haio->result > 0) {
    nano_handle_close_conn(handle);
    return mk_error_haio(haio->result, env);
  }

  SEXP out, response;
  nng_http *conn = handle->conn;

  PROTECT(response = nano_findVarInFrame(env, nano_ResponseSymbol, NULL));
  const int code = (int) nng_http_get_status(conn), relo = code >= 300 && code < 400;
  Rf_defineVar(nano_ResultSymbol, Rf_ScalarInteger(code), env);
  Rf_defineVar(nano_ProtocolSymbol, nano_response_headers(conn, response, relo), env);
  UNPROTECT(1);
  Rf_defineVar(nano_ValueSymbol, nano_response_body(conn, haio->mode), env);
  Rf_defineVar(nano_AioSymbol, R_NilValue, env);
  nano_handle_close_conn(handle);

  switch (typ) {
  case 0: out = nano_findVarInFrame(env, nano_ResultSymbol, NULL); break;
  case 1: out = nano_findVarInFrame(env, nano_ProtocolSymbol, NULL); break;
  default: out = nano_findVarInFrame(env, nano_ValueSymbol, NULL); break;
  }
  return out;

}

static inline SEXP nano_aio_http_impl(SEXP env, const int typ) {

  int found;
  SEXP exist;
  switch (typ) {
  case 0: exist = nano_findVarInFrame(env, nano_ResultSymbol, &found); break;
  case 1: exist = nano_findVarInFrame(env, nano_ProtocolSymbol, &found); break;
  default: exist = nano_findVarInFrame(env, nano_ValueSymbol, &found); break;
  }
  if (found)
    return exist;

  const SEXP aio = nano_findVarInFrame(env, nano_AioSymbol, NULL);
  nano_aio *haio = (nano_aio *) NANO_PTR(aio);

  if (nng_aio_busy(haio->aio))
    return nano_unresolved;

  return create_aio_http(env, haio, typ);

}

SEXP nano_aio_http_status(SEXP env) {

  int found;
  SEXP exist = nano_findVarInFrame(env, nano_ResultSymbol, &found);
  if (found)
    return exist;

  const SEXP aio = nano_findVarInFrame(env, nano_AioSymbol, NULL);
  nano_aio *haio = (nano_aio *) NANO_PTR(aio);

  return create_aio_http(env, haio, 0);

}

// ncurl - minimalist http client ----------------------------------------------

SEXP rnng_ncurl(SEXP http, SEXP convert, SEXP follow, SEXP method, SEXP headers,
                SEXP data, SEXP response, SEXP timeout, SEXP tls) {

  nano_tls_guard(http, tls);

  const char *addr = CHAR(STRING_ELT(http, 0));
  const nng_duration dur = timeout == R_NilValue ? NNG_DURATION_DEFAULT : (nng_duration) nano_integer(timeout);
  if (tls != R_NilValue && NANO_PTR_CHECK(tls, nano_TlsSymbol))
    Rf_error("`tls` is not a valid TLS Configuration");

  nano_handle handle;
  memset(&handle, 0, sizeof(nano_handle));
  nng_aio *aio = NULL;
  int xc, code;

  if ((xc = nng_url_parse(&handle.url, addr)) ||
      (xc = nng_aio_alloc(&aio, NULL, NULL)))
    goto fail;
  nng_aio_set_timeout(aio, dur);

  relocall:

  if ((xc = nano_handle_init(&handle, method, headers, data, tls)))
    goto fail;

  nng_http_client_connect(handle.cli, aio);
  nng_aio_wait(aio);
  if ((xc = nng_aio_result(aio)))
    goto fail;
  handle.conn = nng_aio_get_output(aio, 0);

  if ((xc = nano_tmpl_apply(handle.conn, &handle.tmpl)))
    goto fail;

  nng_http_transact(handle.conn, aio);
  nng_aio_wait(aio);
  if ((xc = nng_aio_result(aio)))
    goto fail;

  code = (int) nng_http_get_status(handle.conn);
  const int relo = code >= 300 && code < 400;

  if (relo && NANO_INTEGER(follow)) {
    const char *location = nng_http_get_header(handle.conn, "Location");
    nng_url *newurl;
    if (location != NULL && nng_url_parse(&newurl, location) == 0) {
      nano_handle_release(&handle);
      nng_url_free(handle.url);
      handle.url = newurl;
#ifdef NANONEXT_NO_TLS
      if (nano_url_secure(newurl)) {
        nng_url_free(newurl);
        nng_aio_free(aio);
        return nano_no_tls();
      }
#endif
      goto relocall;
    }
  }

  SEXP out = nano_response_list(handle.conn, response, relo, NANO_INTEGER(convert));

  nano_handle_release(&handle);
  nng_url_free(handle.url);
  nng_aio_free(aio);
  return out;

  fail:
  nano_handle_release(&handle);
  nng_url_free(handle.url);
  nng_aio_free(aio);
  return mk_error_ncurl(xc);

}

// ncurl aio -------------------------------------------------------------------

SEXP rnng_ncurl_aio(SEXP http, SEXP convert, SEXP method, SEXP headers, SEXP data,
                    SEXP response, SEXP timeout, SEXP tls, SEXP clo) {

  nano_tls_guard(http, tls);

  const char *httr = CHAR(STRING_ELT(http, 0));
  const nng_duration dur = timeout == R_NilValue ? NNG_DURATION_DEFAULT : (nng_duration) nano_integer(timeout);
  if (tls != R_NilValue && NANO_PTR_CHECK(tls, nano_TlsSymbol))
    Rf_error("`tls` is not a valid TLS Configuration");

  SEXP aio, env, fun;
  int xc;
  nano_aio *haio = NULL;
  nano_handle *handle = NULL;
  haio = calloc(1, sizeof(nano_aio));
  NANO_ENSURE_ALLOC(haio);
  handle = calloc(1, sizeof(nano_handle));
  NANO_ENSURE_ALLOC(handle);

  haio->type = HTTP_AIO;
  haio->mode = (uint8_t) NANO_INTEGER(convert);
  haio->next = handle;

  if ((xc = nng_url_parse(&handle->url, httr)) ||
      (xc = nano_handle_init(handle, method, headers, data, tls)) ||
      (xc = nng_aio_alloc(&haio->aio, haio_complete, haio)))
    goto fail;

  nng_aio_set_timeout(haio->aio, dur);
  nng_http_client_connect(handle->cli, haio->aio);

  PROTECT(aio = R_MakeExternalPtr(haio, nano_AioSymbol, R_NilValue));
  R_RegisterCFinalizerEx(aio, haio_finalizer, TRUE);

  PROTECT(env = R_NewEnv(R_NilValue, 0, 0));
  NANO_CLASS2(env, "ncurlAio", "recvAio");
  Rf_defineVar(nano_AioSymbol, aio, env);
  Rf_defineVar(nano_ResponseSymbol, response, env);

  int i = 0;
  for (SEXP fnlist = nano_aioNFuncs; fnlist != R_NilValue; fnlist = CDR(fnlist)) {
    PROTECT(fun = R_mkClosure(R_NilValue, CAR(fnlist), clo));
    switch (++i) {
    case 1: R_MakeActiveBinding(nano_StatusSymbol, fun, env); break;
    case 2: R_MakeActiveBinding(nano_HeadersSymbol, fun, env); break;
    case 3: R_MakeActiveBinding(nano_DataSymbol, fun, env); break;
    }
    UNPROTECT(1);
  }

  UNPROTECT(2);
  return env;

  fail:
  nng_aio_free(haio->aio);
  nano_handle_release(handle);
  nng_url_free(handle->url);
  failmem:
  free(handle);
  free(haio);
  return mk_error_ncurlaio(xc);

}

SEXP rnng_aio_http_status(SEXP env) {
  return nano_aio_http_impl(env, 0);
}

SEXP rnng_aio_http_headers(SEXP env) {
  return nano_aio_http_impl(env, 1);
}

SEXP rnng_aio_http_data(SEXP env) {
  return nano_aio_http_impl(env, 2);
}

// ncurl session ---------------------------------------------------------------

static int nano_session_connect(nano_aio *haio, nano_handle *handle) {

  int xc;
  nng_http_client_connect(handle->cli, haio->aio);
  nng_aio_wait(haio->aio);
  if ((xc = nng_aio_result(haio->aio)) == 0)
    handle->conn = nng_aio_get_output(haio->aio, 0);
  return xc;

}

SEXP rnng_ncurl_session(SEXP http, SEXP convert, SEXP method, SEXP headers, SEXP data,
                        SEXP response, SEXP timeout, SEXP tls) {

  nano_tls_guard(http, tls);

  const char *httr = CHAR(STRING_ELT(http, 0));
  const nng_duration dur = timeout == R_NilValue ? NNG_DURATION_DEFAULT : (nng_duration) nano_integer(timeout);
  if (tls != R_NilValue && NANO_PTR_CHECK(tls, nano_TlsSymbol))
    Rf_error("`tls` is not a valid TLS Configuration");

  SEXP sess;
  int xc;
  nano_aio *haio = NULL;
  nano_handle *handle = NULL;
  haio = calloc(1, sizeof(nano_aio));
  NANO_ENSURE_ALLOC(haio);
  handle = calloc(1, sizeof(nano_handle));
  NANO_ENSURE_ALLOC(handle);

  haio->type = HTTP_AIO;
  haio->mode = (uint8_t) NANO_INTEGER(convert);
  haio->next = handle;

  if ((xc = nng_url_parse(&handle->url, httr)) ||
      (xc = nano_handle_init(handle, method, headers, data, tls)) ||
      (xc = nng_aio_alloc(&haio->aio, NULL, NULL)))
    goto fail;

  nng_aio_set_timeout(haio->aio, dur);
  if ((xc = nano_session_connect(haio, handle)))
    goto fail;

  int store_resp = response != R_NilValue &&
    (TYPEOF(response) == STRSXP || (TYPEOF(response) == LGLSXP && LOGICAL(response)[0] == 1));
  PROTECT(sess = R_MakeExternalPtr(haio, nano_StatusSymbol, store_resp ? response : R_NilValue));
  R_RegisterCFinalizerEx(sess, session_finalizer, TRUE);
  Rf_classgets(sess, Rf_mkString("ncurlSession"));

  UNPROTECT(1);
  return sess;

  fail:
  nng_aio_free(haio->aio);
  nano_handle_release(handle);
  nng_url_free(handle->url);
  failmem:
  free(handle);
  free(haio);
  ERROR_RET(xc);

}

// after a failure the session keeps only its template, and the next
// transaction runs on a fresh connection
SEXP rnng_ncurl_transact(SEXP session) {

  if (NANO_PTR_CHECK(session, nano_StatusSymbol))
    Rf_error("`session` is not a valid or active ncurlSession");

  nano_aio *haio = (nano_aio *) NANO_PTR(session);
  nano_handle *handle = (nano_handle *) haio->next;
  int xc;

  if (handle->closed)
    return mk_error_ncurl(NNG_ECLOSED);

  if (handle->conn == NULL && (xc = nano_session_connect(haio, handle)))
    return mk_error_ncurl(xc);

  if ((xc = nano_tmpl_apply(handle->conn, &handle->tmpl)))
    goto fail;

  nng_http_transact(handle->conn, haio->aio);
  nng_aio_wait(haio->aio);
  if ((xc = nng_aio_result(haio->aio)))
    goto fail;

  SEXP out = nano_response_list(handle->conn, NANO_PROT(session), 0, haio->mode);
  nng_http_reset(handle->conn);
  return out;

  fail:
  nano_handle_close_conn(handle);
  return mk_error_ncurl(xc);

}

SEXP rnng_ncurl_session_close(SEXP session) {

  if (NANO_PTR_CHECK(session, nano_StatusSymbol))
    Rf_error("`session` is not a valid or active ncurlSession");

  nano_aio *haio = (nano_aio *) NANO_PTR(session);
  nano_handle *handle = (nano_handle *) haio->next;

  if (handle->closed)
    ERROR_RET(NNG_ECLOSED);

  nano_handle_close_conn(handle);
  handle->closed = 1;
  Rf_setAttrib(session, nano_StateSymbol, Rf_mkString("closed"));

  return nano_success;

}

// native test harness: HTTP client creation alone, without any DNS lookup
SEXP nano_http_client_probe(SEXP url) {

  nng_url *up = NULL;
  nng_http_client *cli = NULL;
  int xc;
  if ((xc = nng_url_parse(&up, CHAR(STRING_ELT(url, 0)))) == 0 &&
      (xc = nng_http_client_alloc(&cli, up)) == 0)
    nng_http_client_free(cli);
  nng_url_free(up);
  return Rf_ScalarInteger(xc);

}

// native test harness: edits a session's template between transactions; NULL
// list elements leave the corresponding field unchanged
SEXP nano_http_session_edit(SEXP session, SEXP fields) {

  if (NANO_PTR_CHECK(session, nano_StatusSymbol) || TYPEOF(fields) != VECSXP || XLENGTH(fields) < 4)
    return R_NilValue;

  nano_aio *haio = (nano_aio *) NANO_PTR(session);
  nano_http_tmpl *t = &((nano_handle *) haio->next)->tmpl;
  const SEXP *f = VECTOR_PTR_RO(fields);
  int xc = 0;

  if (f[0] != R_NilValue)
    xc = nano_tmpl_set_uri(t, CHAR(STRING_ELT(f[0], 0)), NULL);
  if (xc == 0 && f[1] != R_NilValue)
    xc = nano_tmpl_set_method(t, f[1]);
  if (xc == 0 && f[2] != R_NilValue)
    xc = nano_tmpl_set_headers(t, f[2]);
  if (xc == 0 && f[3] != R_NilValue)
    xc = nano_tmpl_set_body(t, f[3]);

  return Rf_ScalarInteger(xc);

}
