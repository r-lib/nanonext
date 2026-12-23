// nanonext - C level - HTTP/WebSocket Server ----------------------------------

#define NANONEXT_HTTP
#include "nanonext.h"

// internals -------------------------------------------------------------------

#define DL_PREPEND(head, node) do { \
  (node)->next = (head); \
  if ((head) != NULL) \
    (head)->prev = (node); \
  (head) = (node); \
} while (0)

#define DL_REMOVE(head, node) do { \
  if ((node)->prev != NULL) \
    (node)->prev->next = (node)->next; \
  else if ((head) == (node)) \
    (head) = (node)->next; \
  if ((node)->next != NULL) \
    (node)->next->prev = (node)->prev; \
  (node)->next = (node)->prev = NULL; \
} while (0)

#define SEXP_TO_BUF(data, buf, len) do { \
  switch (TYPEOF(data)) { \
  case RAWSXP: \
    (buf) = (unsigned char *) DATAPTR_RO(data); \
    (len) = (size_t) XLENGTH(data); \
    break; \
  case STRSXP: \
    (buf) = (unsigned char *) CHAR(STRING_ELT(data, 0)); \
    (len) = strlen((const char *) (buf)); \
    break; \
  default: \
    Rf_error("`data` must be raw or character"); \
  } \
} while (0)

#define STREAM_CONN_CHECK(xptr, sc) do { \
  if (NANO_PTR_CHECK(xptr, nano_ConnSymbol)) \
    Rf_error("`conn` is not a valid connection"); \
  nano_conn *conn_ = (nano_conn *) NANO_PTR(xptr); \
  if (conn_->type != NANO_CONN_HTTP_STREAM) \
    Rf_error("`conn` is not an HTTP stream connection"); \
  (sc) = (nano_stream_conn *) conn_; \
} while (0)

static int nano_strcaseeq(const char *a, const char *b) {
  for (; *a && *b; a++, b++) {
    if (tolower((unsigned char) *a) != tolower((unsigned char) *b))
      return 0;
  }
  return *a == *b;
}

static inline void prot_add(SEXP prot, SEXP obj) {
  SETCDR(prot, Rf_cons(obj, CDR(prot)));
}

static inline void prot_remove(SEXP prot, SEXP obj) {
  SEXP prev = prot;
  for (SEXP cur = CDR(prot); cur != R_NilValue; prev = cur, cur = CDR(cur)) {
    if (CAR(cur) == obj) {
      SETCDR(prev, CDR(cur));
      return;
    }
  }
}

static SEXP get_list_element(SEXP list, const char *name) {
  SEXP names = Rf_getAttrib(list, R_NamesSymbol);
  if (names != R_NilValue) {
    for (R_xlen_t i = 0; i < Rf_xlength(list); i++) {
      if (!strcmp(CHAR(STRING_ELT(names, i)), name))
        return VECTOR_ELT(list, i);
    }
  }
  return R_NilValue;
}

size_t nano_test_write_cap = 0;

static void http_handler_cb(nng_http *, void *, nng_aio *);
static void http_invoke_callback(void *);
static int http_request_unlink(nano_http_request *);
static void http_cancel_pending_requests(nano_http_server *);
static void ws_accept_cb(void *);
static int conn_close_locked(nano_conn *);
static void conn_close(nano_conn *);
static void ws_recv_cb(void *);
static void conn_cleanup(nano_conn *);
static void ws_invoke_onopen(void *);
static void ws_invoke_onmessage(void *);
static void conn_invoke_onclose(void *);
static void http_server_finalizer(SEXP);
static void http_server_stop(nano_http_server *);
static void http_server_cleanup(void *);
static SEXP make_request_list(nng_http *);
// HTTP streaming functions
static void stream_handler_cb(nng_http *, void *, nng_aio *);
static void stream_invoke_onrequest(void *);
static int stream_write_headers(nano_stream_conn *);
static int stream_write_chunk(nano_stream_conn *, const unsigned char *, size_t);
static int stream_write_terminator(nano_stream_conn *);

// On NNG threads --------------------------------------------------------------

// the handler aio is finished exactly once: by the R callback, or by the
// server stopping while the request is pending (srv->mtx orders the two)
static void http_handler_cb(nng_http *conn, void *arg, nng_aio *aio) {

  nano_http_handler_info *info = (nano_http_handler_info *) arg;
  nano_http_server *srv = info->server;

  nano_http_request *r = calloc(1, sizeof(nano_http_request));
  if (r == NULL) {
    nng_aio_finish(aio, NNG_ENOMEM);
    return;
  }
  r->aio = aio;
  r->conn = conn;
  r->callback = info->callback;
  r->server = srv;

  nng_mtx_lock(srv->mtx);
  if (srv->state == SERVER_STOPPED) {
    nng_mtx_unlock(srv->mtx);
    free(r);
    nng_aio_finish(aio, NNG_ECANCELED);
    return;
  }
  DL_PREPEND(srv->pending_reqs, r);
  nng_mtx_unlock(srv->mtx);

  later2(http_invoke_callback, r);

}

static int http_request_unlink(nano_http_request *r) {

  nano_http_server *srv = r->server;
  nng_mtx_lock(srv->mtx);
  DL_REMOVE(srv->pending_reqs, r);
  const int cancelled = r->cancelled;
  nng_mtx_unlock(srv->mtx);

  return cancelled;

}

// called under srv->mtx
static void http_cancel_pending_requests(nano_http_server *srv) {

  nano_http_request *r = srv->pending_reqs;
  while (r != NULL) {
    r->cancelled = 1;
    nng_aio_finish(r->aio, NNG_ECANCELED);
    r = r->next;
  }

}

// pending handler aios must be finished before the NNG server stops: stopping
// closes their connections, after which an aio may already have been freed.
// WebSocket listeners hold server starts and must close first, otherwise NNG
// stops its accept aio on a still-open server and the accept loop spins.
static void http_server_stop(nano_http_server *srv) {

  nng_mtx_lock(srv->mtx);
  srv->state = SERVER_STOPPED;
  http_cancel_pending_requests(srv);
  nng_mtx_unlock(srv->mtx);

  for (int i = 0; i < srv->handler_count; i++) {
    if (srv->handlers[i].listener != NULL) {
      nng_aio_stop(srv->handlers[i].accept_aio);
      nng_stream_listener_close(srv->handlers[i].listener);
    }

    // Schedule on_close for all connections (WebSocket and HTTP streaming)
    nng_mtx_lock(srv->mtx);
    for (nano_conn *conn = srv->handlers[i].conns; conn != NULL; conn = conn->next) {
      conn_close_locked(conn);
      if (!conn->onclose_scheduled) {
        conn->onclose_scheduled = 1;
        later2(conn_invoke_onclose, conn);
      }
    }
    nng_mtx_unlock(srv->mtx);

    // Wait for WebSocket receive AIOs
    for (nano_conn *conn = srv->handlers[i].conns; conn != NULL; conn = conn->next) {
      if (conn->type == NANO_CONN_WEBSOCKET) {
        nano_ws_conn *ws = (nano_ws_conn *) conn;
        nng_aio_wait(ws->recv_aio);
      }
    }
  }

  nng_http_server_stop(srv->server);

}

// On R main thread ------------------------------------------------------------

static SEXP make_ws_request_list(nng_stream *stream) {

  const char *names[] = {"uri", "headers", ""};
  SEXP request, headers, hdr_names;
  const char *str;
  bool more;
  PROTECT(request = Rf_mkNamed(VECSXP, names));

  if (nng_stream_get_string(stream, NNG_OPT_WS_REQUEST_URI, &str) == 0)
    SET_VECTOR_ELT(request, 0, Rf_mkString(str));

  int count = 0;
  if (nng_stream_get_bool(stream, NNG_OPT_WS_HEADER_RESET, &more) == 0) {
    while (nng_stream_get_bool(stream, NNG_OPT_WS_HEADER_NEXT, &more) == 0 && more)
      count++;
  }

  headers = Rf_allocVector(STRSXP, count);
  SET_VECTOR_ELT(request, 1, headers);
  hdr_names = Rf_allocVector(STRSXP, count);
  Rf_namesgets(headers, hdr_names);

  // the key and value are borrowed until the iterator advances
  int i = 0;
  if (count && nng_stream_get_bool(stream, NNG_OPT_WS_HEADER_RESET, &more) == 0) {
    while (i < count && nng_stream_get_bool(stream, NNG_OPT_WS_HEADER_NEXT, &more) == 0 && more) {
      if (nng_stream_get_string(stream, NNG_OPT_WS_HEADER_KEY, &str) == 0)
        SET_STRING_ELT(hdr_names, i, Rf_mkChar(str));
      if (nng_stream_get_string(stream, NNG_OPT_WS_HEADER_VALUE, &str) == 0)
        SET_STRING_ELT(headers, i, Rf_mkChar(str));
      i++;
    }
  }

  UNPROTECT(1);
  return request;

}

static SEXP make_request_vector(const char *method, const char *uri, const char **hnames,
                                const char **hvalues, const int count, const void *body,
                                const size_t body_len) {

  const char *names[] = {"method", "uri", "headers", "body", ""};
  SEXP request, headers, hdr_names, rbody;
  PROTECT(request = Rf_mkNamed(VECSXP, names));
  SET_VECTOR_ELT(request, 0, Rf_mkString(method));
  SET_VECTOR_ELT(request, 1, Rf_mkString(uri));

  headers = Rf_allocVector(STRSXP, count);
  SET_VECTOR_ELT(request, 2, headers);
  hdr_names = Rf_allocVector(STRSXP, count);
  Rf_namesgets(headers, hdr_names);
  for (int i = 0; i < count; i++) {
    SET_STRING_ELT(headers, i, Rf_mkChar(hvalues[i]));
    SET_STRING_ELT(hdr_names, i, Rf_mkChar(hnames[i]));
  }

  rbody = Rf_allocVector(RAWSXP, body_len);
  SET_VECTOR_ELT(request, 3, rbody);
  if (body_len)
    memcpy(NANO_DATAPTR(rbody), body, body_len);

  UNPROTECT(1);
  return request;

}

static int count_request_headers(nng_http *conn) {

  const char *key, *val;
  void *ptr = NULL;
  int count = 0;
  while (nng_http_next_header(conn, &key, &val, &ptr))
    count++;
  return count;

}

static SEXP make_request_list(nng_http *conn) {

  void *body;
  size_t body_len;
  nng_http_get_body(conn, &body, &body_len);
  const int count = count_request_headers(conn);

  SEXP request = PROTECT(make_request_vector(nng_http_get_method(conn), nng_http_get_uri(conn),
                                             NULL, NULL, 0, body, body_len));
  SEXP headers, hdr_names;
  headers = Rf_allocVector(STRSXP, count);
  SET_VECTOR_ELT(request, 2, headers);
  hdr_names = Rf_allocVector(STRSXP, count);
  Rf_namesgets(headers, hdr_names);

  const char *key, *val;
  void *ptr = NULL;
  int i = 0;
  while (i < count && nng_http_next_header(conn, &key, &val, &ptr)) {
    SET_STRING_ELT(headers, i, Rf_mkChar(val));
    SET_STRING_ELT(hdr_names, i, Rf_mkChar(key));
    i++;
  }

  UNPROTECT(1);
  return request;

}

static void http_snapshot_free(nano_http_snapshot *snap) {

  if (snap == NULL) return;
  free(snap->method);
  free(snap->uri);
  for (int i = 0; i < snap->count; i++) {
    free(snap->names[i]);
    free(snap->values[i]);
  }
  free(snap->names);
  free(snap->values);
  free(snap->body);
  free(snap);

}

// the request belongs to the HTTP connection, which is invalid once hijacked:
// copy everything the R callback later needs while it is still valid
static nano_http_snapshot *http_snapshot(nng_http *conn) {

  nano_http_snapshot *snap = calloc(1, sizeof(nano_http_snapshot));
  if (snap == NULL)
    return NULL;

  const int count = count_request_headers(conn);
  void *body;
  size_t body_len;
  nng_http_get_body(conn, &body, &body_len);

  if ((snap->method = strdup(nng_http_get_method(conn))) == NULL ||
      (snap->uri = strdup(nng_http_get_uri(conn))) == NULL ||
      (snap->names = calloc((size_t) count + 1, sizeof(char *))) == NULL ||
      (snap->values = calloc((size_t) count + 1, sizeof(char *))) == NULL ||
      (body_len && (snap->body = malloc(body_len)) == NULL))
    goto fail;

  const char *key, *val;
  void *ptr = NULL;
  while (snap->count < count && nng_http_next_header(conn, &key, &val, &ptr)) {
    if ((snap->names[snap->count] = strdup(key)) == NULL ||
        (snap->values[snap->count] = strdup(val)) == NULL) {
      free(snap->names[snap->count]);
      goto fail;
    }
    snap->count++;
  }
  if (body_len)
    memcpy(snap->body, body, body_len);
  snap->blen = body_len;
  return snap;

  fail:
  http_snapshot_free(snap);
  return NULL;

}

static SEXP make_snapshot_list(nano_http_snapshot *snap) {

  return make_request_vector(snap->method, snap->uri, (const char **) snap->names,
                             (const char **) snap->values, snap->count, snap->body,
                             snap->blen);

}

static void http_server_cleanup(void *arg) {

  nano_http_server *srv = (nano_http_server *) arg;

  for (int i = 0; i < srv->handler_count; i++) {
    if (srv->handlers[i].handler != NULL) {
      nng_http_server_del_handler(srv->server, srv->handlers[i].handler);
      nng_http_handler_free(srv->handlers[i].handler);
    }

    if (srv->handlers[i].listener != NULL) {
      nng_stream_listener_free(srv->handlers[i].listener);
      nng_aio_free(srv->handlers[i].accept_aio);
    }

    // Free any connections not cleaned up by callbacks (shouldn't normally happen)
    nano_conn *conn = srv->handlers[i].conns;
    while (conn != NULL) {
      nano_conn *next = conn->next;
      if (conn->xptr != R_NilValue)
        R_ClearExternalPtr(conn->xptr);
      if (conn->type == NANO_CONN_WEBSOCKET) {
        nano_ws_conn *ws = (nano_ws_conn *) conn;
        nng_stream_free(ws->stream);
        nng_aio_free(ws->recv_aio);
      } else {
        nano_stream_conn *sc = (nano_stream_conn *) conn;
        nng_stream_free(sc->stream);
        http_snapshot_free(sc->req);
        for (int j = 0; j < sc->resp_header_count; j++) {
          free(sc->resp_header_names[j]);
          free(sc->resp_header_values[j]);
        }
        free(sc->resp_header_names);
        free(sc->resp_header_values);
      }
      nng_aio_free(conn->send_aio);
      free(conn);
      conn = next;
    }
  }

  if (srv->tls != NULL)
    nng_tls_config_free(srv->tls);
  nng_http_server_release(srv->server);
  if (srv->mtx != NULL)
    nng_mtx_free(srv->mtx);
  nano_ReleaseObject(srv->node);
  free(srv);

}

static void http_server_finalizer(SEXP xptr) {

  if (NANO_PTR(xptr) == NULL || nano_forked) return;
  if (NANO_FINALIZED) { R_ClearExternalPtr(xptr); return; }
  nano_http_server *srv = (nano_http_server *) NANO_PTR(xptr);

  // on_close callbacks scheduled here outlive the server object
  srv->node = nano_PreserveObject(srv->prot);
  R_ClearExternalPtr(xptr);

  if (srv->state == SERVER_STARTED)
    http_server_stop(srv);

  // Schedule deferred cleanup - runs after all pending later2 callbacks due to FIFO ordering
  later2(http_server_cleanup, srv);

}

static void http_invoke_callback(void *arg) {

  nano_http_request *r = (nano_http_request *) arg;

  const int cancelled = http_request_unlink(r);
  if (cancelled) {
    free(r);
    return;
  }

  nng_http *conn = r->conn;
  SEXP req_list, call;
  PROTECT(req_list = make_request_list(conn));
  PROTECT(call = Rf_lang2(r->callback, req_list));
  int err;
  SEXP result = R_tryEvalSilent(call, R_GlobalEnv, &err);
  UNPROTECT(2);

  if (err) {
    nng_http_set_status(conn, NNG_HTTP_STATUS_INTERNAL_SERVER_ERROR, NULL);
    nng_http_server_error(r->server->server, conn);
  } else {
    PROTECT(result);

    SEXP status_elem = get_list_element(result, "status");
    int status_code = TYPEOF(status_elem) == INTSXP ? NANO_INTEGER(status_elem) : 200;
    nng_http_set_status(conn, (nng_http_status) status_code, NULL);

    int has_ctype = 0;
    SEXP res_headers = get_list_element(result, "headers");
    if (TYPEOF(res_headers) == STRSXP) {
      PROTECT(res_headers);
      SEXP hdr_nm = Rf_getAttrib(res_headers, R_NamesSymbol);
      if (TYPEOF(hdr_nm) == STRSXP) {
        const SEXP *hdr_nm_p = STRING_PTR_RO(hdr_nm);
        const SEXP *res_headers_p = STRING_PTR_RO(res_headers);
        for (int i = 0; i < XLENGTH(res_headers); i++) {
          const char *name = CHAR(hdr_nm_p[i]);
          has_ctype |= nano_strcaseeq(name, "Content-Type");
          nng_http_set_header(conn, name, CHAR(res_headers_p[i]));
        }
      }
      UNPROTECT(1);
    }

    SEXP res_body = get_list_element(result, "body");
    switch (TYPEOF(res_body)) {
    case RAWSXP:
      nng_http_copy_body(conn, NANO_DATAPTR(res_body), XLENGTH(res_body));
      break;
    case STRSXP:
      if (XLENGTH(res_body) > 0) {
        const char *str = CHAR(STRING_ELT(res_body, 0));
        nng_http_copy_body(conn, str, strlen(str));
        if (!has_ctype)
          nng_http_set_header(conn, "Content-Type", "text/plain; charset=utf-8");
      }
      break;
    default:
      break;
    }

    UNPROTECT(1);
  }

  nng_aio_finish(r->aio, 0);
  free(r);

}

// WebSocket functions ---------------------------------------------------------

static void ws_accept_cb(void *arg) {

  nano_http_handler_info *info = (nano_http_handler_info *) arg;
  nano_http_server *srv = info->server;
  const int xc = nng_aio_result(info->accept_aio);

  if (xc == 0) {
    nng_stream *stream = nng_aio_get_output(info->accept_aio, 0);

    nano_ws_conn *ws = calloc(1, sizeof(nano_ws_conn));
    if (ws == NULL) {
      nng_stream_free(stream);
      goto next;
    }

    // Initialize base fields
    ws->conn.type = NANO_CONN_WEBSOCKET;
    ws->conn.handler = info;
    ws->conn.state = CONN_STATE_OPEN;
    ws->conn.xptr = R_NilValue;

    // Initialize WebSocket-specific fields
    ws->stream = stream;

    if (nng_aio_alloc(&ws->recv_aio, ws_recv_cb, ws) ||
        nng_aio_alloc(&ws->conn.send_aio, NULL, NULL)) {
      nng_aio_free(ws->recv_aio);
      nng_stream_free(stream);
      free(ws);
      goto next;
    }

    // Add to handler's connection list via base pointer
    nano_conn *conn = &ws->conn;
    nng_mtx_lock(srv->mtx);
    conn->id = ++srv->conn_counter;
    DL_PREPEND(info->conns, conn);
    // under the lock so that on_close, which frees the connection, is queued after
    later2(ws_invoke_onopen, ws);
    nng_mtx_unlock(srv->mtx);
  }

  next:
  if (xc == NNG_ESTOPPED || xc == NNG_ECLOSED)
    return;
  nng_mtx_lock(srv->mtx);
  const int stopped = srv->state == SERVER_STOPPED;
  nng_mtx_unlock(srv->mtx);
  if (!stopped)
    nng_stream_listener_accept(info->listener, info->accept_aio);

}

static inline int conn_is_open(nano_conn *conn) {

  nano_http_server *srv = conn->handler->server;
  nng_mtx_lock(srv->mtx);
  const int is_open = conn->state == CONN_STATE_OPEN;
  nng_mtx_unlock(srv->mtx);
  return is_open;

}

// Caller must hold srv->mtx
static int conn_close_locked(nano_conn *conn) {

  if (conn->state != CONN_STATE_OPEN)
    return 0;

  conn->state = CONN_STATE_CLOSING;

  // Cancel common AIO
  nng_aio_cancel(conn->send_aio);

  // Type-specific close
  if (conn->type == NANO_CONN_WEBSOCKET) {
    nano_ws_conn *ws = (nano_ws_conn *) conn;
    nng_aio_cancel(ws->recv_aio);
    nng_stream_close(ws->stream);
  } else {
    nano_stream_conn *sc = (nano_stream_conn *) conn;
    nng_stream_close(sc->stream);
  }
  return 1;

}

static void conn_close(nano_conn *conn) {

  nano_http_server *srv = conn->handler->server;
  nng_mtx_lock(srv->mtx);
  conn_close_locked(conn);
  const int scheduled = conn->onclose_scheduled;
  conn->onclose_scheduled = 1;
  nng_mtx_unlock(srv->mtx);

  if (!scheduled)
    later2(conn_invoke_onclose, conn);

}

static void ws_recv_cb(void *arg) {

  nano_ws_conn *ws = (nano_ws_conn *) arg;
  const int xc = nng_aio_result(ws->recv_aio);

  if (xc == 0) {
    nng_msg *msgp = nng_aio_get_msg(ws->recv_aio);

    ws_message *msg = malloc(sizeof(ws_message));
    if (msg != NULL) {
      msg->conn = ws;
      msg->msg = msgp;
      later2(ws_invoke_onmessage, msg);
    } else {
      nng_msg_free(msgp);
    }

    nano_http_server *srv = ws->conn.handler->server;
    nng_mtx_lock(srv->mtx);
    if (ws->conn.state == CONN_STATE_OPEN)
      nng_stream_recv(ws->stream, ws->recv_aio);
    nng_mtx_unlock(srv->mtx);

  } else {
    conn_close(&ws->conn);
  }

}

static void conn_cleanup(nano_conn *conn) {

  nano_http_handler_info *info = conn->handler;
  nano_http_server *srv = info->server;

  nng_mtx_lock(srv->mtx);
  DL_REMOVE(info->conns, conn);
  nng_mtx_unlock(srv->mtx);

  conn->state = CONN_STATE_CLOSED;

  if (conn->xptr != R_NilValue) {
    prot_remove(srv->prot, conn->xptr);
    R_ClearExternalPtr(conn->xptr);
    conn->xptr = R_NilValue;
  }

  // Type-specific cleanup
  if (conn->type == NANO_CONN_WEBSOCKET) {
    nano_ws_conn *ws = (nano_ws_conn *) conn;
    nng_stream_free(ws->stream);
    nng_aio_free(ws->recv_aio);
  } else {
    nano_stream_conn *sc = (nano_stream_conn *) conn;
    nng_stream_free(sc->stream);
    http_snapshot_free(sc->req);
    for (int i = 0; i < sc->resp_header_count; i++) {
      free(sc->resp_header_names[i]);
      free(sc->resp_header_values[i]);
    }
    free(sc->resp_header_names);
    free(sc->resp_header_values);
  }

  nng_aio_free(conn->send_aio);
  free(conn);

}

static void ws_invoke_onopen(void *arg) {

  nano_ws_conn *ws = (nano_ws_conn *) arg;
  if (!conn_is_open(&ws->conn))
    return;
  nano_http_handler_info *info = ws->conn.handler;

  SEXP xptr;
  PROTECT(xptr = R_MakeExternalPtr(ws, nano_ConnSymbol, R_NilValue));
  NANO_CLASS2(xptr, "nanoWsConn", "nano");
  Rf_setAttrib(xptr, nano_IdSymbol, Rf_ScalarInteger(ws->conn.id));
  prot_add(info->server->prot, xptr);
  ws->conn.xptr = xptr;
  UNPROTECT(1);

  if (info->on_open != R_NilValue) {
    SEXP request, call;
    PROTECT(request = make_ws_request_list(ws->stream));
    PROTECT(call = Rf_lang3(info->on_open, ws->conn.xptr, request));
    R_tryEval(call, R_GlobalEnv, NULL);
    UNPROTECT(2);
  }

  // on_open callback may have closed connection e.g. if not authorized
  if (NANO_PTR(ws->conn.xptr) == NULL)
    return;

  nano_http_server *srv = info->server;
  nng_mtx_lock(srv->mtx);
  if (ws->conn.state == CONN_STATE_OPEN)
    nng_stream_recv(ws->stream, ws->recv_aio);
  nng_mtx_unlock(srv->mtx);

}

static void ws_invoke_onmessage(void *arg) {

  ws_message *wsmsg = (ws_message *) arg;
  nano_ws_conn *ws = wsmsg->conn;
  if (!conn_is_open(&ws->conn)) {
    nng_msg_free(wsmsg->msg);
    free(wsmsg);
    return;
  }
  nano_http_handler_info *info = ws->conn.handler;

  const size_t len = nng_msg_len(wsmsg->msg);
  unsigned char *buf = nng_msg_body(wsmsg->msg);

  SEXP data;
  if (info->textframes) {
    PROTECT(data = Rf_ScalarString(Rf_mkCharLenCE((char *) buf, (int) len, CE_UTF8)));
  } else {
    PROTECT(data = Rf_allocVector(RAWSXP, len));
    memcpy(NANO_DATAPTR(data), buf, len);
  }

  if (info->callback != R_NilValue) {
    SEXP call;
    PROTECT(call = Rf_lang3(info->callback, ws->conn.xptr, data));
    R_tryEval(call, R_GlobalEnv, NULL);
    UNPROTECT(1);
  }

  UNPROTECT(1);
  nng_msg_free(wsmsg->msg);
  free(wsmsg);

}

static void conn_invoke_onclose(void *arg) {

  nano_conn *conn = (nano_conn *) arg;
  nano_http_handler_info *info = conn->handler;

  if (info->on_close != R_NilValue && conn->xptr != R_NilValue) {
    SEXP call;
    PROTECT(call = Rf_lang2(info->on_close, conn->xptr));
    R_tryEval(call, R_GlobalEnv, NULL);
    UNPROTECT(1);
  }

  conn_cleanup(conn);

}

// R-callable functions --------------------------------------------------------

SEXP rnng_http_server_create(SEXP url, SEXP handlers, SEXP tls) {

  if (tls != R_NilValue && NANO_PTR_CHECK(tls, nano_TlsSymbol))
    Rf_error("`tls` is not a valid TLS Configuration");

  if (eln2 == NULL)
    nano_load_later();

  const char *ur = CHAR(STRING_ELT(url, 0));
  nng_url *up = NULL;
  int xc;
  int handlers_added = 0;
  const R_xlen_t handler_count = Rf_xlength(handlers);

  nano_http_server *srv = calloc(1, sizeof(nano_http_server) +
                                    (size_t) handler_count * sizeof(nano_http_handler_info));
  if (srv == NULL) {
    xc = NNG_ENOMEM;
    goto fail;
  }
  srv->xptr = R_NilValue;
  srv->prot = R_NilValue;
  srv->handler_count = (int) handler_count;
  for (R_xlen_t i = 0; i < handler_count; i++) {
    srv->handlers[i].callback = R_NilValue;
    srv->handlers[i].on_open = R_NilValue;
    srv->handlers[i].on_close = R_NilValue;
  }

  if ((xc = nng_mtx_alloc(&srv->mtx)))
    goto fail;

  SEXP prot;
  PROTECT(prot = Rf_cons(R_NilValue, R_NilValue));

  if ((xc = nng_url_parse(&up, ur)))
    goto fail;

  if ((xc = nng_http_server_hold(&srv->server, up)))
    goto fail;

  if (tls != R_NilValue) {
    srv->tls = (nng_tls_config *) NANO_PTR(tls);
    nng_tls_config_hold(srv->tls);
    prot_add(prot, tls);
    if ((xc = nng_http_server_set_tls(srv->server, srv->tls)))
      goto fail;
  }

  if (handler_count > 0) {
    for (R_xlen_t i = 0; i < handler_count; i++) {
      SEXP h = VECTOR_ELT(handlers, i);

      const int type = NANO_INTEGER(get_list_element(h, "type"));
      SEXP path_elem = get_list_element(h, "path");
      const char *path = CHAR(STRING_ELT(path_elem, 0));
      SEXP tree_elem = get_list_element(h, "prefix");
      const int tree = (tree_elem != R_NilValue) ? NANO_INTEGER(tree_elem) : 0;

      switch (type) {
      case 1: {
        // Dynamic callback handler
        SEXP method_elem = get_list_element(h, "method");
        const char *method = CHAR(STRING_ELT(method_elem, 0));
        if (method[0] == '*' && method[1] == '\0')
          method = NULL;

        if ((xc = nng_http_handler_alloc(&srv->handlers[i].handler, path, http_handler_cb)))
          goto fail;

        nng_http_handler_set_method(srv->handlers[i].handler, method);
        if (tree)
          nng_http_handler_set_tree(srv->handlers[i].handler);

        SEXP callback = get_list_element(h, "callback");
        prot_add(prot, callback);
        srv->handlers[i].callback = callback;
        srv->handlers[i].server = srv;
        nng_http_handler_set_data(srv->handlers[i].handler, &srv->handlers[i], NULL);

        if ((xc = nng_http_server_add_handler(srv->server, srv->handlers[i].handler)))
          goto fail;

        handlers_added++;
        break;
      }
      case 2: {
        // WebSocket handler
        SEXP textframes_elem = get_list_element(h, "textframes");
        const int textframes = textframes_elem != R_NilValue ? NANO_INTEGER(textframes_elem) : 0;

        const char *scheme = strcmp(nng_url_scheme(up), "https") == 0 ? "wss" : "ws";
        const char *host = nng_url_hostname(up);
        const int ipv6 = strchr(host, ':') != NULL;
        char port[12];
        snprintf(port, sizeof(port), "%u", (unsigned) nng_url_port(up));
        const size_t ws_url_len = strlen(scheme) + strlen(host) + strlen(port) +
                                  strlen(path) + (ipv6 ? 7 : 5);
        if (ws_url_len > NANO_URL_MAX) {
          xc = NNG_EINVAL;
          goto fail;
        }
        char ws_url[ws_url_len];
        if (ipv6)
          snprintf(ws_url, ws_url_len, "%s://[%s]:%s%s", scheme, host, port, path);
        else
          snprintf(ws_url, ws_url_len, "%s://%s:%s%s", scheme, host, port, path);

        if ((xc = nng_stream_listener_alloc(&srv->handlers[i].listener, ws_url)) ||
            (xc = nng_stream_listener_set_bool(srv->handlers[i].listener, "ws:msgmode", true)))
          goto fail;

        if (textframes) {
          if ((xc = nng_stream_listener_set_bool(srv->handlers[i].listener, "ws:recv-text", true)) ||
              (xc = nng_stream_listener_set_bool(srv->handlers[i].listener, "ws:send-text", true)))
            goto fail;

          srv->handlers[i].textframes = 1;
        }

        if (srv->tls != NULL)
          nng_stream_listener_set_tls(srv->handlers[i].listener, srv->tls);

        SEXP on_message = get_list_element(h, "on_message");
        prot_add(prot, on_message);
        srv->handlers[i].callback = on_message;
        SEXP on_open = get_list_element(h, "on_open");
        if (on_open != R_NilValue) {
          prot_add(prot, on_open);
          srv->handlers[i].on_open = on_open;
        }
        SEXP on_close = get_list_element(h, "on_close");
        if (on_close != R_NilValue) {
          prot_add(prot, on_close);
          srv->handlers[i].on_close = on_close;
        }

        srv->handlers[i].server = srv;

        if ((xc = nng_aio_alloc(&srv->handlers[i].accept_aio, ws_accept_cb, &srv->handlers[i])))
          goto fail;

        handlers_added++;
        break;
      }
      case 3: {
        // Static file handler
        SEXP file_elem = get_list_element(h, "file");
        const char *file = CHAR(STRING_ELT(file_elem, 0));

        if ((xc = nng_http_handler_alloc_file(&srv->handlers[i].handler, path, file)))
          goto fail;

        if (tree)
          nng_http_handler_set_tree(srv->handlers[i].handler);

        if ((xc = nng_http_server_add_handler(srv->server, srv->handlers[i].handler)))
          goto fail;

        handlers_added++;
        break;
      }
      case 4: {
        // Directory handler (tree is implicit)
        SEXP dir_elem = get_list_element(h, "directory");
        const char *dir = CHAR(STRING_ELT(dir_elem, 0));

        if ((xc = nng_http_handler_alloc_directory(&srv->handlers[i].handler, path, dir)))
          goto fail;

        if ((xc = nng_http_server_add_handler(srv->server, srv->handlers[i].handler)))
          goto fail;

        handlers_added++;
        break;
      }
      case 5: {
        // Inline static content handler
        SEXP ct_elem = get_list_element(h, "content_type");
        const char *content_type = TYPEOF(ct_elem) == STRSXP ?
                                   CHAR(STRING_ELT(ct_elem, 0)) : "application/octet-stream";
        SEXP data_elem = get_list_element(h, "data");
        const unsigned char *data;
        size_t size;

        switch (TYPEOF(data_elem)) {
        case STRSXP:
          data = (const unsigned char *) CHAR(STRING_ELT(data_elem, 0));
          size = strlen((const char *) data);
          break;
        default:
          data = NANO_DATAPTR(data_elem);
          size = (size_t) XLENGTH(data_elem);
        }

        if ((xc = nng_http_handler_alloc_static(&srv->handlers[i].handler,
                                                path, data, size, content_type)))
          goto fail;

        if (tree)
          nng_http_handler_set_tree(srv->handlers[i].handler);

        if ((xc = nng_http_server_add_handler(srv->server, srv->handlers[i].handler)))
          goto fail;

        handlers_added++;
        break;
      }
      case 6: {
        // Redirect handler
        SEXP loc_elem = get_list_element(h, "location");
        const char *location = CHAR(STRING_ELT(loc_elem, 0));
        SEXP status_elem = get_list_element(h, "status");
        const int status_int = NANO_INTEGER(status_elem);
        if ((xc = nng_http_handler_alloc_redirect(&srv->handlers[i].handler,
                                                  path,
                                                  (nng_http_status) status_int,
                                                  location)))
          goto fail;

        if (tree)
          nng_http_handler_set_tree(srv->handlers[i].handler);

        if ((xc = nng_http_server_add_handler(srv->server, srv->handlers[i].handler)))
          goto fail;

        handlers_added++;
        break;
      }
      case 7: {
        // HTTP streaming handler
        SEXP on_request = get_list_element(h, "on_request");
        SEXP on_close = get_list_element(h, "on_close");
        SEXP method_elem = get_list_element(h, "method");
        const char *method = CHAR(STRING_ELT(method_elem, 0));
        if (method[0] == '*' && method[1] == '\0')
          method = NULL;

        if ((xc = nng_http_handler_alloc(&srv->handlers[i].handler, path, stream_handler_cb)))
          goto fail;
        nng_http_handler_set_method(srv->handlers[i].handler, method);
        if (tree)
          nng_http_handler_set_tree(srv->handlers[i].handler);

        srv->handlers[i].callback = on_request;
        prot_add(prot, on_request);

        if (on_close != R_NilValue) {
          srv->handlers[i].on_close = on_close;
          prot_add(prot, on_close);
        }

        srv->handlers[i].server = srv;
        nng_http_handler_set_data(srv->handlers[i].handler, &srv->handlers[i], NULL);

        if ((xc = nng_http_server_add_handler(srv->server, srv->handlers[i].handler)))
          goto fail;

        handlers_added++;
        break;
      }
      default:
        xc = NNG_EINVAL;
        goto fail;
      }
    }
  }

  nng_url_free(up);

  SEXP xptr = PROTECT(R_MakeExternalPtr(srv, nano_HttpServerSymbol, prot));
  R_RegisterCFinalizerEx(xptr, http_server_finalizer, TRUE);
  srv->xptr = xptr;
  srv->prot = prot;

  NANO_CLASS2(xptr, "nanoServer", "nano");
  Rf_setAttrib(xptr, nano_UrlSymbol, url);
  Rf_setAttrib(xptr, nano_StateSymbol, Rf_mkString("not started"));

  UNPROTECT(2);
  return xptr;

  fail:
  if (srv != NULL) {
    if (srv->tls != NULL)
      nng_tls_config_free(srv->tls);
    for (int i = 0; i < handlers_added; i++) {
      if (srv->handlers[i].handler != NULL) {
        nng_http_server_del_handler(srv->server, srv->handlers[i].handler);
        nng_http_handler_free(srv->handlers[i].handler);
      }
      if (srv->handlers[i].listener != NULL)
        nng_stream_listener_free(srv->handlers[i].listener);
      if (srv->handlers[i].accept_aio != NULL)
        nng_aio_free(srv->handlers[i].accept_aio);
    }
    if (handlers_added < handler_count) {
      if (srv->handlers[handlers_added].handler != NULL)
        nng_http_handler_free(srv->handlers[handlers_added].handler);
      if (srv->handlers[handlers_added].listener != NULL)
        nng_stream_listener_free(srv->handlers[handlers_added].listener);
      if (srv->handlers[handlers_added].accept_aio != NULL)
        nng_aio_free(srv->handlers[handlers_added].accept_aio);
    }
    if (srv->server != NULL) nng_http_server_release(srv->server);
    if (srv->mtx != NULL) nng_mtx_free(srv->mtx);
    free(srv);
  }
  nng_url_free(up);
  ERROR_OUT(xc);

}

SEXP rnng_http_server_start(SEXP xptr) {

  if (NANO_PTR_CHECK(xptr, nano_HttpServerSymbol))
    Rf_error("`server` is not a valid HTTP Server");

  nano_http_server *srv = (nano_http_server *) NANO_PTR(xptr);

  if (srv->state == SERVER_STARTED)
    return nano_success;

  if (srv->state == SERVER_STOPPED)
    Rf_error("server has been stopped");

  int xc;

  if ((xc = nng_http_server_start(srv->server)))
    ERROR_OUT(xc);

  for (int i = 0; i < srv->handler_count; i++) {
    if (srv->handlers[i].listener != NULL) {
      if ((xc = nng_stream_listener_listen(srv->handlers[i].listener)))
        goto fail;
      nng_stream_listener_accept(srv->handlers[i].listener, srv->handlers[i].accept_aio);
    }
  }

  srv->state = SERVER_STARTED;
  Rf_setAttrib(xptr, nano_StateSymbol, Rf_mkString("started"));

  SEXP url = Rf_getAttrib(xptr, nano_UrlSymbol);
  nng_url *up;
  int port;
  if (nng_url_parse(&up, CHAR(STRING_ELT(url, 0))) == 0) {
    if (nng_url_port(up) == 0 && nng_http_server_get_port(srv->server, &port) == 0 && port > 0) {
      nng_url_resolve_port(up, (uint32_t) port);
      Rf_setAttrib(xptr, nano_UrlSymbol, nano_url_string(up));
    }
    nng_url_free(up);
  }

  return nano_success;

  fail:
  for (int j = 0; j < srv->handler_count; j++) {
    if (srv->handlers[j].listener != NULL)
      nng_stream_listener_close(srv->handlers[j].listener);
  }
  nng_http_server_stop(srv->server);
  ERROR_OUT(xc);

}

SEXP rnng_http_server_close(SEXP xptr) {

  if (NANO_PTR_CHECK(xptr, nano_HttpServerSymbol))
    Rf_error("`server` is not a valid HTTP Server");

  http_server_finalizer(xptr);
  Rf_setAttrib(xptr, nano_StateSymbol, Rf_mkString("closed"));

  return nano_success;

}

SEXP rnng_ws_send(SEXP xptr, SEXP data) {

  if (NANO_PTR_CHECK(xptr, nano_ConnSymbol))
    return mk_error(NNG_ECLOSED);

  nano_ws_conn *ws = (nano_ws_conn *) NANO_PTR(xptr);

  unsigned char *buf;
  size_t len;
  SEXP_TO_BUF(data, buf, len);

  nng_msg *msgp = NULL;
  int xc;
  if ((xc = nng_msg_alloc(&msgp, len)))
    return mk_error(xc);

  memcpy(nng_msg_body(msgp), buf, len);

  nng_aio_set_msg(ws->conn.send_aio, msgp);
  nng_stream_send(ws->stream, ws->conn.send_aio);
  nng_aio_wait(ws->conn.send_aio);

  if ((xc = nng_aio_result(ws->conn.send_aio))) {
    nng_msg_free(nng_aio_get_msg(ws->conn.send_aio));
    return mk_error(xc);
  }

  return nano_success;

}

SEXP rnng_ws_close(SEXP xptr) {

  if (NANO_PTR_CHECK(xptr, nano_ConnSymbol))
    return mk_error(NNG_ECLOSED);

  nano_ws_conn *ws = (nano_ws_conn *) NANO_PTR(xptr);
  conn_close(&ws->conn);

  return nano_success;

}

// HTTP Streaming functions ----------------------------------------------------

// the handler aio is finished exactly once on every path: after a successful
// hijack with NNG_OK, so the server drops the detached connection without
// responding, and otherwise with an error before any ownership transfers
static void stream_handler_cb(nng_http *http_conn, void *arg, nng_aio *aio) {

  nano_http_handler_info *info = (nano_http_handler_info *) arg;
  nano_http_server *srv = info->server;
  nng_stream *stream;
  int xc;

  nng_mtx_lock(srv->mtx);
  const int stopped = srv->state == SERVER_STOPPED;
  nng_mtx_unlock(srv->mtx);
  if (stopped) {
    nng_aio_finish(aio, NNG_ECANCELED);
    return;
  }

  nano_stream_conn *sc = calloc(1, sizeof(nano_stream_conn));
  if (sc == NULL) {
    nng_aio_finish(aio, NNG_ENOMEM);
    return;
  }
  if ((sc->req = http_snapshot(http_conn)) == NULL) {
    free(sc);
    nng_aio_finish(aio, NNG_ENOMEM);
    return;
  }
  if ((xc = nng_aio_alloc(&sc->conn.send_aio, NULL, NULL))) {
    http_snapshot_free(sc->req);
    free(sc);
    nng_aio_finish(aio, xc);
    return;
  }
  if ((xc = nng_http_hijack_stream(http_conn, &stream))) {
    nng_aio_free(sc->conn.send_aio);
    http_snapshot_free(sc->req);
    free(sc);
    nng_aio_finish(aio, xc);
    return;
  }

  sc->conn.type = NANO_CONN_HTTP_STREAM;
  sc->conn.handler = info;
  sc->conn.state = CONN_STATE_OPEN;
  sc->conn.xptr = R_NilValue;
  sc->stream = stream;
  sc->status_code = 200;

  nano_conn *conn = &sc->conn;
  nng_mtx_lock(srv->mtx);
  conn->id = ++srv->conn_counter;
  DL_PREPEND(info->conns, conn);
  // under the lock so that on_close, which frees the connection, is queued after
  later2(stream_invoke_onrequest, conn);
  nng_mtx_unlock(srv->mtx);

  nng_aio_finish(aio, NNG_OK);

}

static void stream_invoke_onrequest(void *arg) {

  nano_conn *conn = (nano_conn *) arg;
  nano_stream_conn *sc = (nano_stream_conn *) conn;
  nano_http_handler_info *info = conn->handler;
  nano_http_server *srv = info->server;

  if (!conn_is_open(conn))
    return;

  SEXP xptr;
  PROTECT(xptr = R_MakeExternalPtr(conn, nano_ConnSymbol, R_NilValue));
  NANO_CLASS2(xptr, "nanoStreamConn", "nano");
  Rf_setAttrib(xptr, nano_IdSymbol, Rf_ScalarInteger(conn->id));
  prot_add(srv->prot, xptr);
  conn->xptr = xptr;
  UNPROTECT(1);

  if (info->callback != R_NilValue) {
    SEXP request, call;
    PROTECT(request = make_snapshot_list(sc->req));
    PROTECT(call = Rf_lang3(info->callback, conn->xptr, request));
    R_tryEval(call, R_GlobalEnv, NULL);
    UNPROTECT(2);
  }

}

// a stream send may complete after writing only part of the buffer: resubmit
// the remainder until all of it is written or the send fails
static int stream_write_all(nano_stream_conn *sc, const unsigned char *buf, size_t len) {

  nng_aio *aio = sc->conn.send_aio;
  int xc;

  while (len > 0) {
    nng_iov iov = {
      .iov_buf = (void *) buf,
      .iov_len = nano_test_write_cap && len > nano_test_write_cap ? nano_test_write_cap : len
    };
    if ((xc = nng_aio_set_iov(aio, 1u, &iov)))
      return xc;
    nng_stream_send(sc->stream, aio);
    nng_aio_wait(aio);
    if ((xc = nng_aio_result(aio)))
      return xc;
    const size_t n = nng_aio_count(aio);
    if (n == 0)
      return NNG_ECLOSED;
    buf += n;
    len -= n;
  }

  return 0;

}

// the response line uses nanonext's own reason phrases, as the detached
// connection can no longer supply NNG's; a later header replaces an earlier
// one of the same name in place, as NNG 1 response headers did
static int stream_write_headers(nano_stream_conn *sc) {

  const int n = sc->resp_header_count + 1;
  const char **names = malloc((size_t) n * sizeof(char *));
  const char **values = malloc((size_t) n * sizeof(char *));
  if (names == NULL || values == NULL) {
    free(names);
    free(values);
    return NNG_ENOMEM;
  }

  int count = 1;
  names[0] = "Transfer-Encoding";
  values[0] = "chunked";
  for (int i = 0; i < sc->resp_header_count; i++) {
    int j;
    for (j = 0; j < count; j++) {
      if (nano_strcaseeq(names[j], sc->resp_header_names[i]))
        break;
    }
    if (j == count) {
      names[count] = sc->resp_header_names[i];
      count++;
    }
    values[j] = sc->resp_header_values[i];
  }

  const char *reason = nano_http_reason(sc->status_code);
  size_t len = (size_t) snprintf(NULL, 0, "HTTP/1.1 %d %s\r\n", sc->status_code, reason) + 2;
  for (int i = 0; i < count; i++)
    len += strlen(names[i]) + strlen(values[i]) + 4;

  char *buf = malloc(len + 1);
  if (buf == NULL) {
    free(names);
    free(values);
    return NNG_ENOMEM;
  }
  size_t pos = (size_t) snprintf(buf, len + 1, "HTTP/1.1 %d %s\r\n", sc->status_code, reason);
  for (int i = 0; i < count; i++)
    pos += (size_t) snprintf(buf + pos, len + 1 - pos, "%s: %s\r\n", names[i], values[i]);
  memcpy(buf + pos, "\r\n", 2);

  const int xc = stream_write_all(sc, (const unsigned char *) buf, len);
  free(buf);
  free(names);
  free(values);
  return xc;

}

static int stream_write_chunk(nano_stream_conn *sc, const unsigned char *data,
                              size_t len) {

  // Format: hex_size + CRLF + data + CRLF
  char header[24];
  int header_len = snprintf(header, sizeof(header), "%" PRIxPTR "\r\n", (uintptr_t) len);

  size_t chunk_len = (size_t) header_len + len + 2;
  unsigned char *chunk = malloc(chunk_len);
  if (chunk == NULL)
    return NNG_ENOMEM;

  memcpy(chunk, header, (size_t) header_len);
  if (len > 0)
    memcpy(chunk + header_len, data, len);
  memcpy(chunk + header_len + len, "\r\n", 2);

  const int xc = stream_write_all(sc, chunk, chunk_len);
  free(chunk);
  return xc;

}

static int stream_write_terminator(nano_stream_conn *sc) {

  static const unsigned char terminator[] = "0\r\n\r\n";
  return stream_write_all(sc, terminator, 5);

}

SEXP rnng_stream_conn_send(SEXP xptr, SEXP data) {

  nano_stream_conn *sc;
  STREAM_CONN_CHECK(xptr, sc);

  unsigned char *buf;
  size_t len;
  SEXP_TO_BUF(data, buf, len);

  int xc;

  if (!sc->headers_sent) {
    if ((xc = stream_write_headers(sc)))
      return mk_error(xc);
    sc->headers_sent = 1;
  }

  if ((xc = stream_write_chunk(sc, buf, len)))
    return mk_error(xc);

  return nano_success;

}

SEXP rnng_stream_conn_set_status(SEXP xptr, SEXP code) {

  nano_stream_conn *sc;
  STREAM_CONN_CHECK(xptr, sc);

  if (sc->headers_sent)
    Rf_error("cannot set status after headers have been sent");

  sc->status_code = nano_integer(code);
  return nano_success;

}

SEXP rnng_stream_conn_set_header(SEXP xptr, SEXP name, SEXP value) {

  nano_stream_conn *sc;
  STREAM_CONN_CHECK(xptr, sc);

  if (sc->headers_sent)
    Rf_error("cannot set header after headers have been sent");

  const char *hdr_name = CHAR(STRING_ELT(name, 0));
  const char *hdr_value = CHAR(STRING_ELT(value, 0));

  if (sc->resp_header_count >= sc->resp_header_capacity) {
    int new_cap = sc->resp_header_capacity == 0 ? 8 : sc->resp_header_capacity * 2;
    char **new_names = realloc(sc->resp_header_names, new_cap * sizeof(char *));
    char **new_values = realloc(sc->resp_header_values, new_cap * sizeof(char *));
    if (new_names == NULL || new_values == NULL) {
      free(new_names);
      free(new_values);
      Rf_error("memory allocation failed");
    }
    sc->resp_header_names = new_names;
    sc->resp_header_values = new_values;
    sc->resp_header_capacity = new_cap;
  }

  sc->resp_header_names[sc->resp_header_count] = strdup(hdr_name);
  sc->resp_header_values[sc->resp_header_count] = strdup(hdr_value);
  if (sc->resp_header_names[sc->resp_header_count] == NULL ||
      sc->resp_header_values[sc->resp_header_count] == NULL)
    Rf_error("memory allocation failed");

  sc->resp_header_count++;
  return nano_success;

}

SEXP rnng_conn_close(SEXP xptr) {

  if (NANO_PTR_CHECK(xptr, nano_ConnSymbol))
    return mk_error(NNG_ECLOSED);

  nano_conn *conn = (nano_conn *) NANO_PTR(xptr);

  if (conn->type == NANO_CONN_HTTP_STREAM) {
    nano_stream_conn *sc = (nano_stream_conn *) conn;
    if (conn_is_open(conn) && sc->headers_sent)
      stream_write_terminator(sc);
  }

  conn_close(conn);
  return nano_success;

}

SEXP rnng_http_server_stop(SEXP xptr) {

  if (NANO_PTR_CHECK(xptr, nano_HttpServerSymbol))
    Rf_error("`server` is not a valid HTTP Server");

  nano_http_server *srv = (nano_http_server *) NANO_PTR(xptr);

  if (srv->state == SERVER_STOPPED)
    return nano_success;

  if (srv->state == SERVER_STARTED)
    http_server_stop(srv);

  Rf_setAttrib(xptr, nano_StateSymbol, Rf_mkString("stopped"));
  return nano_success;

}
