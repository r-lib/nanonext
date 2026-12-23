// nanonext - package level registrations --------------------------------------

#include "nanonext.h"
#ifndef _WIN32
#include <pthread.h>
#endif

uint64_t (*eln2)(void (*)(void *), void *, double, int) = NULL;

SEXP nano_AioSymbol;
SEXP nano_ContextSymbol;
SEXP nano_CvSymbol;
SEXP nano_DataSymbol;
SEXP nano_DialerSymbol;
SEXP nano_DotcallSymbol;
SEXP nano_HeadersSymbol;
SEXP nano_IdSymbol;
SEXP nano_ListenerSymbol;
SEXP nano_MonitorSymbol;
SEXP nano_ProtocolSymbol;
SEXP nano_ResolveSymbol;
SEXP nano_ResponseSymbol;
SEXP nano_ResultSymbol;
SEXP nano_SocketSymbol;
SEXP nano_StateSymbol;
SEXP nano_StatusSymbol;
SEXP nano_StreamSymbol;
SEXP nano_ThreadSymbol;
SEXP nano_TlsSymbol;
SEXP nano_UrlSymbol;
SEXP nano_ValueSymbol;
SEXP nano_HttpServerSymbol;
SEXP nano_ConnSymbol;

SEXP nano_aioFuncMsg;
SEXP nano_aioFuncRes;
SEXP nano_aioNFuncs;
SEXP nano_error;
SEXP nano_precious;
SEXP nano_recvAio;
SEXP nano_reqAio;
SEXP nano_sendAio;
SEXP nano_success;
SEXP nano_unresolved;

int nano_forked = 0;

#ifndef _WIN32
static void nano_atfork_child(void) {
  nano_forked = 1;
}
#endif

nano_lib_state_t nano_lib_state = NANO_LIB_UNINIT;

typedef struct nano_lib_ref_s {
  int own_config;
  int holds_ref;
} nano_lib_ref;

static nano_lib_ref nano_lib = {0, 0};

static int nano_lib_acquire(nano_lib_ref *lib) {

  nng_init_params params;
  memset(&params, 0, sizeof(params));
  params.max_task_threads = 4;

  int xc = nng_init(&params);
  if (xc == 0) {
    lib->own_config = 1;
    lib->holds_ref = 1;
    return 0;
  }
  if (xc != NNG_EBUSY)
    return xc;
  if ((xc = nng_init(NULL)))
    return xc;
  lib->own_config = 0;
  lib->holds_ref = 1;
  return 0;

}

static void nano_lib_release(nano_lib_ref *lib) {

  if (lib->holds_ref) {
    lib->holds_ref = 0;
    nng_fini();
  }

}

SEXP rnng_fini_priors(void) {

  if (nano_lib_state != NANO_LIB_READY)
    return R_NilValue;

  nano_lib_state = NANO_LIB_CLOSING;
  nano_thread_shutdown();
  nano_list_do(SHUTDOWN, NULL);
  return R_NilValue;

}

SEXP rnng_fini(void) {

  if (nano_lib_state == NANO_LIB_READY)
    rnng_fini_priors();

  if (nano_lib_state != NANO_LIB_CLOSING)
    return R_NilValue;

  nano_lib_release(&nano_lib);
  nano_lib_state = NANO_LIB_FINALIZED;
  return R_NilValue;

}

static int nano_lib_load(nano_lib_ref *lib, const int fail) {

  int xc;
  if ((xc = nano_lib_acquire(lib)))
    return xc;
  if ((xc = fail ? NNG_ENOMEM : nano_list_do(INIT, NULL)))
    nano_lib_release(lib);
  return xc;

}

SEXP nano_lib_harness(const int mode) {

  nano_lib_ref lib = {0, 0};
  int xc = 0, held = 0;

  switch (mode) {
  case 1:
    if ((xc = nano_lib_acquire(&lib)) == 0) {
      held = lib.holds_ref;
      nano_lib_release(&lib);
    }
    break;
  case 2:
    xc = nano_lib_load(&lib, 1);
    held = lib.holds_ref;
    nano_lib_release(&lib);
    break;
  }

  SEXP out = Rf_allocVector(INTSXP, 7);
  int *op = INTEGER(out);
  op[0] = (int) nano_lib_state;
  op[1] = nano_lib.own_config;
  op[2] = nano_lib.holds_ref;
  op[3] = xc;
  op[4] = lib.own_config;
  op[5] = held;
  op[6] = lib.holds_ref;
  return out;

}

static void RegisterSymbols(void) {
  nano_AioSymbol = Rf_install("aio");
  nano_ConnSymbol = Rf_install("conn");
  nano_ContextSymbol = Rf_install("context");
  nano_CvSymbol = Rf_install("cv");
  nano_DataSymbol = Rf_install("data");
  nano_DialerSymbol = Rf_install("dialer");
  nano_DotcallSymbol = Rf_install(".Call");
  nano_HeadersSymbol = Rf_install("headers");
  nano_HttpServerSymbol = Rf_install("httpServer");
  nano_IdSymbol = Rf_install("id");
  nano_ListenerSymbol = Rf_install("listener");
  nano_MonitorSymbol = Rf_install("monitor");
  nano_ProtocolSymbol = Rf_install("protocol");
  nano_ResolveSymbol = Rf_install("resolve");
  nano_ResponseSymbol = Rf_install("response");
  nano_ResultSymbol = Rf_install("result");
  nano_SocketSymbol = Rf_install("socket");
  nano_StateSymbol = Rf_install("state");
  nano_StatusSymbol = Rf_install("status");
  nano_StreamSymbol = Rf_install("stream");
  nano_ThreadSymbol = Rf_install("thread");
  nano_TlsSymbol = Rf_install("tls");
  nano_UrlSymbol = Rf_install("url");
  nano_ValueSymbol = Rf_install("value");
}

static void PreserveObjects(void) {
  R_PreserveObject(nano_aioFuncMsg = Rf_lang3(nano_DotcallSymbol, Rf_install("rnng_aio_get_msg"), nano_DataSymbol));
  R_PreserveObject(nano_aioFuncRes = Rf_lang3(nano_DotcallSymbol, Rf_install("rnng_aio_result"), nano_DataSymbol));
  R_PreserveObject(nano_aioNFuncs = Rf_allocVector(LISTSXP, 3));
  SETCAR(nano_aioNFuncs, Rf_lang3(nano_DotcallSymbol, Rf_install("rnng_aio_http_status"), nano_DataSymbol));
  SETCADR(nano_aioNFuncs, Rf_lang3(nano_DotcallSymbol, Rf_install("rnng_aio_http_headers"), nano_DataSymbol));
  SETCADDR(nano_aioNFuncs, Rf_lang3(nano_DotcallSymbol, Rf_install("rnng_aio_http_data"), nano_DataSymbol));
  R_PreserveObject(nano_error = Rf_allocVector(STRSXP, 2));
  SET_STRING_ELT(nano_error, 0, Rf_mkChar("errorValue"));
  SET_STRING_ELT(nano_error, 1, Rf_mkChar("try-error"));
  R_PreserveObject(nano_precious = Rf_cons(R_NilValue, R_NilValue));
  R_PreserveObject(nano_recvAio = Rf_mkString("recvAio"));
  R_PreserveObject(nano_reqAio = Rf_allocVector(STRSXP, 2));
  SET_STRING_ELT(nano_reqAio, 0, Rf_mkChar("mirai"));
  SET_STRING_ELT(nano_reqAio, 1, Rf_mkChar("recvAio"));
  R_PreserveObject(nano_sendAio = Rf_mkString("sendAio"));
  R_PreserveObject(nano_success = Rf_ScalarInteger(0));
  R_PreserveObject(nano_unresolved = Rf_shallow_duplicate(Rf_ScalarLogical(NA_LOGICAL)));
  Rf_classgets(nano_unresolved, Rf_mkString("unresolvedValue"));
}

static const R_CallMethodDef callMethods[] = {
  {"rnng_advance_rng_state", (DL_FUNC) &rnng_advance_rng_state, 0},
  {"rnng_aio_call", (DL_FUNC) &rnng_aio_call, 1},
  {"rnng_aio_collect", (DL_FUNC) &rnng_aio_collect, 1},
  {"rnng_aio_collect_safe", (DL_FUNC) &rnng_aio_collect_safe, 1},
  {"rnng_aio_get_msg", (DL_FUNC) &rnng_aio_get_msg, 1},
  {"rnng_aio_http_data", (DL_FUNC) &rnng_aio_http_data, 1},
  {"rnng_aio_http_headers", (DL_FUNC) &rnng_aio_http_headers, 1},
  {"rnng_aio_http_status", (DL_FUNC) &rnng_aio_http_status, 1},
  {"rnng_aio_result", (DL_FUNC) &rnng_aio_result, 1},
  {"rnng_aio_stop", (DL_FUNC) &rnng_aio_stop, 1},
  {"rnng_clock", (DL_FUNC) &rnng_clock, 0},
  {"rnng_close", (DL_FUNC) &rnng_close, 1},
  {"rnng_conn_close", (DL_FUNC) &rnng_conn_close, 1},
  {"rnng_ctx_close", (DL_FUNC) &rnng_ctx_close, 1},
  {"rnng_ctx_create", (DL_FUNC) &rnng_ctx_create, 1},
  {"rnng_ctx_open", (DL_FUNC) &rnng_ctx_open, 1},
  {"rnng_cv_alloc", (DL_FUNC) &rnng_cv_alloc, 0},
  {"rnng_cv_reset", (DL_FUNC) &rnng_cv_reset, 1},
  {"rnng_cv_signal", (DL_FUNC) &rnng_cv_signal, 1},
  {"rnng_cv_until", (DL_FUNC) &rnng_cv_until, 2},
  {"rnng_cv_until_safe", (DL_FUNC) &rnng_cv_until_safe, 2},
  {"rnng_cv_value", (DL_FUNC) &rnng_cv_value, 1},
  {"rnng_cv_wait", (DL_FUNC) &rnng_cv_wait, 1},
  {"rnng_cv_wait_safe", (DL_FUNC) &rnng_cv_wait_safe, 1},
  {"rnng_device_aio", (DL_FUNC) &rnng_device_aio, 3},
  {"rnng_dial", (DL_FUNC) &rnng_dial, 5},
  {"rnng_dialer_close", (DL_FUNC) &rnng_dialer_close, 1},
  {"rnng_dialer_start", (DL_FUNC) &rnng_dialer_start, 2},
  {"rnng_dispatcher_capacity", (DL_FUNC) &rnng_dispatcher_capacity, 1},
  {"rnng_dispatcher_gate", (DL_FUNC) &rnng_dispatcher_gate, 1},
  {"rnng_dispatcher_try_gate", (DL_FUNC) &rnng_dispatcher_try_gate, 1},
  {"rnng_dispatcher_info", (DL_FUNC) &rnng_dispatcher_info, 1},
  {"rnng_dispatcher_start", (DL_FUNC) &rnng_dispatcher_start, 6},
  {"rnng_dispatcher_stop", (DL_FUNC) &rnng_dispatcher_stop, 1},
  {"rnng_dispatcher_wait", (DL_FUNC) &rnng_dispatcher_wait, 2},
  {"rnng_eval_safe", (DL_FUNC) &rnng_eval_safe, 1},
  {"rnng_fini", (DL_FUNC) &rnng_fini, 0},
  {"rnng_fini_priors", (DL_FUNC) &rnng_fini_priors, 0},
  {"rnng_get_opt", (DL_FUNC) &rnng_get_opt, 2},
  {"rnng_http_server_close", (DL_FUNC) &rnng_http_server_close, 1},
  {"rnng_http_server_create", (DL_FUNC) &rnng_http_server_create, 3},
  {"rnng_http_server_start", (DL_FUNC) &rnng_http_server_start, 1},
  {"rnng_http_server_stop", (DL_FUNC) &rnng_http_server_stop, 1},
  {"rnng_ip_addr", (DL_FUNC) &rnng_ip_addr, 0},
  {"rnng_is_error_value", (DL_FUNC) &rnng_is_error_value, 1},
  {"rnng_is_nul_byte", (DL_FUNC) &rnng_is_nul_byte, 1},
  {"rnng_listen", (DL_FUNC) &rnng_listen, 5},
  {"rnng_listener_close", (DL_FUNC) &rnng_listener_close, 1},
  {"rnng_listener_start", (DL_FUNC) &rnng_listener_start, 1},
  {"rnng_marker_set", (DL_FUNC) &rnng_marker_set, 1},
  {"rnng_monitor_create", (DL_FUNC) &rnng_monitor_create, 2},
  {"rnng_monitor_read", (DL_FUNC) &rnng_monitor_read, 1},
  {"rnng_ncurl", (DL_FUNC) &rnng_ncurl, 9},
  {"rnng_ncurl_aio", (DL_FUNC) &rnng_ncurl_aio, 9},
  {"rnng_ncurl_session", (DL_FUNC) &rnng_ncurl_session, 8},
  {"rnng_ncurl_session_close", (DL_FUNC) &rnng_ncurl_session_close, 1},
  {"rnng_ncurl_transact", (DL_FUNC) &rnng_ncurl_transact, 1},
  {"rnng_pipe_notify", (DL_FUNC) &rnng_pipe_notify, 5},
  {"rnng_protocol_open", (DL_FUNC) &rnng_protocol_open, 6},
  {"rnng_race_aio", (DL_FUNC) &rnng_race_aio, 2},
  {"rnng_random", (DL_FUNC) &rnng_random, 2},
  {"rnng_read_stdin", (DL_FUNC) &rnng_read_stdin, 1},
  {"rnng_reap", (DL_FUNC) &rnng_reap, 1},
  {"rnng_recv", (DL_FUNC) &rnng_recv, 3},
  {"rnng_recv_aio", (DL_FUNC) &rnng_recv_aio, 5},
  {"rnng_request", (DL_FUNC) &rnng_request, 8},
  {"rnng_request_stop", (DL_FUNC) &rnng_request_stop, 1},
  {"rnng_send", (DL_FUNC) &rnng_send, 5},
  {"rnng_send_aio", (DL_FUNC) &rnng_send_aio, 6},
  {"rnng_serial_config", (DL_FUNC) &rnng_serial_config, 3},
  {"rnng_set_opt", (DL_FUNC) &rnng_set_opt, 3},
  {"rnng_set_promise_context", (DL_FUNC) &rnng_set_promise_context, 2},
  {"rnng_signal_thread_create", (DL_FUNC) &rnng_signal_thread_create, 2},
  {"rnng_sleep", (DL_FUNC) &rnng_sleep, 1},
  {"rnng_stats_get", (DL_FUNC) &rnng_stats_get, 2},
  {"rnng_status_code", (DL_FUNC) &rnng_status_code, 1},
  {"rnng_stream_close", (DL_FUNC) &rnng_stream_close, 1},
  {"rnng_stream_conn_send", (DL_FUNC) &rnng_stream_conn_send, 2},
  {"rnng_stream_conn_set_header", (DL_FUNC) &rnng_stream_conn_set_header, 3},
  {"rnng_stream_conn_set_status", (DL_FUNC) &rnng_stream_conn_set_status, 2},
  {"rnng_stream_open", (DL_FUNC) &rnng_stream_open, 6},
  {"rnng_strerror", (DL_FUNC) &rnng_strerror, 1},
  {"rnng_subscribe", (DL_FUNC) &rnng_subscribe, 3},
  {"rnng_suspend_interrupts", (DL_FUNC) &rnng_suspend_interrupts, 1},
  {"rnng_test_hook", (DL_FUNC) &rnng_test_hook, 3},
  {"rnng_tls_config", (DL_FUNC) &rnng_tls_config, 5},
  {"rnng_tls_guard", (DL_FUNC) &rnng_tls_guard, 2},
  {"rnng_traverse_precious", (DL_FUNC) &rnng_traverse_precious, 0},
  {"rnng_unresolved", (DL_FUNC) &rnng_unresolved, 1},
  {"rnng_unresolved2", (DL_FUNC) &rnng_unresolved2, 1},
  {"rnng_url_parse", (DL_FUNC) &rnng_url_parse, 1},
  {"rnng_version", (DL_FUNC) &rnng_version, 0},
  {"rnng_wait_thread_create", (DL_FUNC) &rnng_wait_thread_create, 1},
  {"rnng_write_cert", (DL_FUNC) &rnng_write_cert, 2},
  {"rnng_write_stdout", (DL_FUNC) &rnng_write_stdout, 1},
  {"rnng_ws_close", (DL_FUNC) &rnng_ws_close, 1},
  {"rnng_ws_send", (DL_FUNC) &rnng_ws_send, 2},
  {NULL, NULL, 0}
};

void attribute_visible R_init_nanonext(DllInfo* dll) {
  RegisterSymbols();
  PreserveObjects();
  R_registerRoutines(dll, NULL, callMethods, NULL, NULL);
  R_useDynamicSymbols(dll, FALSE);
  R_forceSymbols(dll, TRUE);
  const int xc = nano_lib_load(&nano_lib, 0);
  if (xc)
    Rf_error("NNG library initialization failed with code %d", xc);
  nano_lib_state = NANO_LIB_READY;
#ifndef _WIN32
  pthread_atfork(NULL, NULL, nano_atfork_child);
#endif
}
