// nanonext - C level - Synchronization Primitives and Signals -----------------

#define NANONEXT_SIGNALS
#include "nanonext.h"

// internals -------------------------------------------------------------------

void nano_load_later(void) {

  SEXP str, call;
  PROTECT(str = Rf_mkString("later"));
  PROTECT(call = Rf_lang2(Rf_install("loadNamespace"), str));
  Rf_eval(call, R_BaseEnv);
  UNPROTECT(2);
  eln2 = (uint64_t (*)(void (*)(void *), void *, double, int)) R_GetCCallable("later", "execLaterNative2");

}

SEXP nano_PreserveObject(const SEXP x) {

  SEXP tail = CDR(nano_precious);
  SEXP node = Rf_cons(nano_precious, tail);
  SETCDR(nano_precious, node);
  if (tail != R_NilValue)
    SETCAR(tail, node);
  SET_TAG(node, x);

  return node;

}

void nano_ReleaseObject(SEXP node) {

  SET_TAG(node, R_NilValue);
  SEXP head = CAR(node);
  SEXP tail = CDR(node);
  SETCDR(head, tail);
  if (tail != R_NilValue)
    SETCAR(tail, head);

}

// aio completion callbacks ----------------------------------------------------


void raio_invoke_cb(void *arg) {

  SEXP call, node = (SEXP) arg;
  const SEXP x = TAG(node);
  if (x == R_NilValue) return;
  PROTECT(call = Rf_lcons(nano_ResolveSymbol, Rf_cons(nano_aio_get_msg(x), R_NilValue)));
  Rf_eval(call, NANO_ENCLOS(x));
  UNPROTECT(1);
  nano_ReleaseObject(node);

}

void haio_invoke_cb(void *arg) {

  SEXP call, out, node = (SEXP) arg;
  const SEXP x = TAG(node);
  if (x == R_NilValue) return;
  const char *names[] = {"status", "headers", "data", ""};
  PROTECT(out = Rf_mkNamed(VECSXP, names));
  SET_VECTOR_ELT(out, 0, nano_aio_http_status(x));
  SET_VECTOR_ELT(out, 1, nano_findVarInFrame(x, nano_ProtocolSymbol, NULL));
  SET_VECTOR_ELT(out, 2, nano_findVarInFrame(x, nano_ValueSymbol, NULL));
  PROTECT(call = Rf_lcons(nano_ResolveSymbol, Rf_cons(out, R_NilValue)));
  Rf_eval(call, NANO_ENCLOS(x));
  UNPROTECT(2);
  nano_ReleaseObject(node);

}

static void sendaio_complete(void *arg) {

  nng_aio *aio = ((nano_saio *) arg)->aio;
  if (nng_aio_result(aio))
    nng_msg_free(nng_aio_get_msg(aio));

}

static void request_complete(void *arg) {

  nano_aio *raio = (nano_aio *) arg;
  nano_saio *saio = (nano_saio *) raio->cb;
  int res = nng_aio_result(raio->aio);
  if (res == 0) {
    nng_msg *msg = nng_aio_get_msg(raio->aio);
    raio->data = msg;
    nng_pipe p = nng_msg_get_pipe(msg);
    res = - (int) p.id;
    if (saio->id == 0) {
      unsigned char *buf = (unsigned char *) nng_msg_body(msg);
      if (buf[0] == 0x7 && buf[3] == 0x1)
        nng_pipe_close(p);
    }
  } else if (res == 5 && saio->id > 0) {
    if (saio->disp != NULL) {
      if (saio->type) {
        nng_msg *msg = NULL;
        if (nng_msg_alloc(&msg, 0) ||
            nng_msg_append_u32(msg, 0) ||
            nng_msg_append(msg, &saio->id, sizeof(int)) ||
            nng_ctx_sendmsg(*(nng_ctx *) saio->disp, msg, NNG_FLAG_NONBLOCK)) {
          nng_msg_free(msg);
        }
      } else {
        dispatch_cancel_direct(saio->disp, saio->id);
      }
    }
  }

  void *cb;
  if (raio->next != NULL) {
    nano_cv *ncv = (nano_cv *) raio->next;
    nng_cv *cv = ncv->cv;
    nng_mtx *mtx = ncv->mtx;

    nng_mtx_lock(mtx);
    raio->result = res;
    cb = saio->cb;
    ncv->condition++;
    nng_cv_wake(cv);
    nng_mtx_unlock(mtx);
  } else {
    nng_mtx_lock(nano_aio_mtx);
    raio->result = res;
    cb = saio->cb;
    nng_mtx_unlock(nano_aio_mtx);
  }

  if (cb != NULL)
    later2(raio_invoke_cb, cb);

}

static void delayed_sigterm(void *arg) {
  (void) arg;
  nng_msleep(NANONEXT_SLEEP_DUR);
#ifdef _WIN32
  raise(SIGTERM);
#else
  kill(getpid(), SIGTERM);
#endif
}

void pipe_cb_signal(nng_pipe p, nng_pipe_ev ev, void *arg) {

  int sig;
  nano_cv *ncv = (nano_cv *) arg;
  nng_cv *cv = ncv->cv;
  nng_mtx *mtx = ncv->mtx;

  nng_mtx_lock(mtx);
  sig = ncv->flag;
  if (sig > 0) ncv->flag = -1;
  ncv->condition++;
  nng_cv_wake(cv);
  nng_mtx_unlock(mtx);
  if (sig > 1) {
    if (sig == SIGTERM) {
      nng_thread *thr;
      nng_thread_create(&thr, delayed_sigterm, NULL);
    } else {
#ifdef _WIN32
      if (sig == SIGINT)
        UserBreak = 1;
      raise(sig);
#else
      if (sig == SIGINT)
        R_interrupts_pending = 1;
      kill(getpid(), sig);
#endif
    }
  }

}

void pipe_cb_monitor(nng_pipe p, nng_pipe_ev ev, void *arg) {

  nano_monitor *monitor = (nano_monitor *) arg;

  nano_cv *ncv = monitor->cv;
  nng_cv *cv = ncv->cv;
  nng_mtx *mtx = ncv->mtx;

  const int id = (int) p.id;
  if (!id)
    return;

  nng_mtx_lock(mtx);
  if (monitor->updates >= monitor->size) {
    monitor->size += 8;
    int *ids = realloc(monitor->ids, monitor->size * sizeof(int));
    if (ids == NULL) {
      monitor->size -= 8;
      nng_mtx_unlock(mtx);
      return;
    }
    monitor->ids = ids;
  }
  monitor->ids[monitor->updates] = ev == NNG_PIPE_EV_ADD_POST ? id : -id;
  monitor->updates++;
  ncv->condition++;
  nng_cv_wake(cv);
  nng_mtx_unlock(mtx);

}

// finalizers ------------------------------------------------------------------

static void cv_finalizer(SEXP xptr) {

  if (NANO_PTR(xptr) == NULL) return;
  nano_cv *xp = (nano_cv *) NANO_PTR(xptr);
  nng_cv_free(xp->cv);
  nng_mtx_free(xp->mtx);
  free(xp);

}

static void request_finalizer(SEXP xptr) {

  if (NANO_PTR(xptr) == NULL) return;
  nano_aio *xp = (nano_aio *) NANO_PTR(xptr);
  nano_saio *saio = (nano_saio *) xp->cb;
  nng_aio_free(saio->aio);
  nng_aio_free(xp->aio);
  if (xp->data != NULL)
    nng_msg_free((nng_msg *) xp->data);
  free(saio);
  free(xp);

}

static void monitor_finalizer(SEXP xptr) {

  if (NANO_PTR(xptr) == NULL) return;
  nano_monitor *xp = (nano_monitor *) NANO_PTR(xptr);
  free(xp->ids);
  free(xp);

}

// synchronization primitives --------------------------------------------------

SEXP rnng_cv_alloc(void) {

  SEXP xp;
  int xc;
  nano_cv *cvp = calloc(1, sizeof(nano_cv));
  NANO_ENSURE_ALLOC(cvp);

  if ((xc = nng_mtx_alloc(&cvp->mtx)))
    goto fail;

  if ((xc = nng_cv_alloc(&cvp->cv, cvp->mtx)))
    goto fail;

  PROTECT(xp = R_MakeExternalPtr(cvp, nano_CvSymbol, R_NilValue));
  R_RegisterCFinalizerEx(xp, cv_finalizer, TRUE);
  Rf_classgets(xp, Rf_mkString("conditionVariable"));

  UNPROTECT(1);
  return xp;

  fail:
  nng_mtx_free(cvp->mtx);
  free(cvp);
  failmem:
  ERROR_OUT(xc);

}

SEXP rnng_cv_wait(SEXP cvar) {

  if (NANO_PTR_CHECK(cvar, nano_CvSymbol))
    Rf_error("`cv` is not a valid Condition Variable");

  nano_cv *ncv = (nano_cv *) NANO_PTR(cvar);
  nng_cv *cv = ncv->cv;
  nng_mtx *mtx = ncv->mtx;
  int flag;

  nng_mtx_lock(mtx);
  while (ncv->condition == 0)
    nng_cv_wait(cv);
  ncv->condition--;
  flag = ncv->flag;
  nng_mtx_unlock(mtx);

  return Rf_ScalarLogical(flag >= 0);

}

SEXP rnng_cv_until(SEXP cvar, SEXP msec) {

  if (NANO_PTR_CHECK(cvar, nano_CvSymbol))
    Rf_error("`cv` is not a valid Condition Variable");

  nano_cv *ncv = (nano_cv *) NANO_PTR(cvar);
  nng_cv *cv = ncv->cv;
  nng_mtx *mtx = ncv->mtx;

  int signalled = 1;
  nng_time time = nng_clock();
  switch (TYPEOF(msec)) {
  case INTSXP:
    time = time + (nng_time) NANO_INTEGER(msec);
    break;
  case REALSXP:
    time = time + (nng_time) Rf_asInteger(msec);
    break;
  }

  nng_mtx_lock(mtx);
  while (ncv->condition == 0) {
    if (nng_cv_until(cv, time) == NNG_ETIMEDOUT) {
      signalled = 0;
      break;
    }
  }
  if (signalled) {
    ncv->condition--;
    nng_mtx_unlock(mtx);
  } else {
    nng_mtx_unlock(mtx);
    R_CheckUserInterrupt();
  }

  return Rf_ScalarLogical(signalled);

}

SEXP rnng_cv_wait_safe(SEXP cvar) {

  if (NANO_PTR_CHECK(cvar, nano_CvSymbol))
    Rf_error("`cv` is not a valid Condition Variable");

  nano_cv *ncv = (nano_cv *) NANO_PTR(cvar);
  nng_cv *cv = ncv->cv;
  nng_mtx *mtx = ncv->mtx;
  int signalled;
  int flag;
  nng_time time = nng_clock();

  while (1) {
    time = time + 400;
    signalled = 1;
    nng_mtx_lock(mtx);
    while (ncv->condition == 0) {
      if (nng_cv_until(cv, time) == NNG_ETIMEDOUT) {
        signalled = 0;
        break;
      }
    }
    if (signalled) break;
    nng_mtx_unlock(mtx);
    R_CheckUserInterrupt();
  }

  ncv->condition--;
  flag = ncv->flag;
  nng_mtx_unlock(mtx);

  return Rf_ScalarLogical(flag >= 0);

}

SEXP rnng_cv_until_safe(SEXP cvar, SEXP msec) {

  if (NANO_PTR_CHECK(cvar, nano_CvSymbol))
    Rf_error("`cv` is not a valid Condition Variable");

  nano_cv *ncv = (nano_cv *) NANO_PTR(cvar);
  nng_cv *cv = ncv->cv;
  nng_mtx *mtx = ncv->mtx;
  int signalled;

  nng_time time, period, now;
  switch (TYPEOF(msec)) {
  case INTSXP:
    period = (nng_time) NANO_INTEGER(msec);
    break;
  case REALSXP:
    period = (nng_time) Rf_asInteger(msec);
    break;
  default:
    period = 0;
  }

  now = nng_clock();

  do {
    time = period > 400 ? now + 400 : now + period;
    period = period > 400 ? period - 400 : 0;
    signalled = 1;
    nng_mtx_lock(mtx);
    while (ncv->condition == 0) {
      if (nng_cv_until(cv, time) == NNG_ETIMEDOUT) {
        signalled = 0;
        break;
      }
    }
    if (signalled) {
      ncv->condition--;
      nng_mtx_unlock(mtx);
      break;
    }
    nng_mtx_unlock(mtx);
    R_CheckUserInterrupt();
    now += 400;
  } while (period > 0);

  return Rf_ScalarLogical(signalled);

}

SEXP rnng_cv_reset(SEXP cvar) {

  if (NANO_PTR_CHECK(cvar, nano_CvSymbol))
    Rf_error("`cv` is not a valid Condition Variable");

  nano_cv *ncv = (nano_cv *) NANO_PTR(cvar);
  nng_mtx *mtx = ncv->mtx;

  nng_mtx_lock(mtx);
  ncv->flag = ncv->flag < 0;
  ncv->condition = 0;
  nng_mtx_unlock(mtx);

  return nano_success;

}

SEXP rnng_cv_value(SEXP cvar) {

  if (NANO_PTR_CHECK(cvar, nano_CvSymbol))
    Rf_error("`cv` is not a valid Condition Variable");

  nano_cv *ncv = (nano_cv *) NANO_PTR(cvar);
  nng_mtx *mtx = ncv->mtx;
  int cond;
  nng_mtx_lock(mtx);
  cond = ncv->condition;
  nng_mtx_unlock(mtx);

  return Rf_ScalarInteger(cond);

}

SEXP rnng_cv_signal(SEXP cvar) {

  if (NANO_PTR_CHECK(cvar, nano_CvSymbol))
    Rf_error("`cv` is not a valid Condition Variable");

  nano_cv *ncv = (nano_cv *) NANO_PTR(cvar);
  nng_cv *cv = ncv->cv;
  nng_mtx *mtx = ncv->mtx;

  nng_mtx_lock(mtx);
  ncv->condition++;
  nng_cv_wake(cv);
  nng_mtx_unlock(mtx);

  return nano_success;

}

// request ---------------------------------------------------------------------

SEXP rnng_request(SEXP con, SEXP data, SEXP sendmode, SEXP recvmode, SEXP timeout, SEXP cvar, SEXP msgid, SEXP clo) {

  if (NANO_PTR_CHECK(con, nano_ContextSymbol))
    Rf_error("`con` is not a valid Context");
  nng_ctx *ctx = (nng_ctx *) NANO_PTR(con);

  const nng_duration dur = timeout == R_NilValue ? NNG_DURATION_DEFAULT : (nng_duration) nano_integer(timeout);
  const uint8_t mod = nano_matcharg(recvmode);
  const int raw = nano_encode_mode(sendmode);
  const int id = nng_ctx_id(*ctx);
  const int signal = cvar != R_NilValue && !NANO_PTR_CHECK(cvar, nano_CvSymbol);
  int xc;

  nano_cv *ncv = signal ? (nano_cv *) NANO_PTR(cvar) : NULL;

  nano_saio *saio = NULL;
  nano_aio *raio = NULL;
  nng_msg *msg = NULL;
  SEXP aio, env, fun;
  nano_buf buf;

  if (raw) {
    nano_encode(&buf, data);
  } else {
    nano_serialize(&buf, data, NANO_PROT(con), id, NANO_HEADROOM);
  }

  saio = calloc(1, sizeof(nano_saio));
  NANO_ENSURE_ALLOC(saio);

  raio = calloc(1, sizeof(nano_aio));
  NANO_ENSURE_ALLOC(raio);

  if (TYPEOF(msgid) == EXTPTRSXP) {
    saio->disp = NANO_PTR(msgid);
  } else if (msgid != R_NilValue) {
    saio->disp = ctx;
    saio->type = 1;
  } else {
    saio->disp = NULL;
  }
  saio->id = msgid != R_NilValue ? id : mod != 1 ? -id : 0;

  if ((xc = nng_msg_alloc(&msg, 0)) ||
      (xc = nng_aio_alloc(&saio->aio, sendaio_complete, saio))) {
    nng_msg_free(msg);
    goto fail;
  }

  nano_msg_set_body(msg, &buf, raw ? 0 : NANO_HEADROOM);

  nng_aio_set_msg(saio->aio, msg);
  nng_ctx_send(*ctx, saio->aio);

  raio->type = signal ? REQAIOS : REQAIO;
  raio->mode = mod;
  raio->cb = saio;
  raio->next = ncv;

  if ((xc = nng_aio_alloc(&raio->aio, request_complete, raio)))
    goto fail;

  nng_aio_set_timeout(raio->aio, dur);
  nng_ctx_recv(*ctx, raio->aio);
  NANO_FREE(buf);

  PROTECT(aio = R_MakeExternalPtr(raio, nano_AioSymbol, NANO_PROT(con)));
  R_RegisterCFinalizerEx(aio, request_finalizer, TRUE);
  Rf_setAttrib(aio, nano_ContextSymbol, con);

  PROTECT(env = R_NewEnv(R_NilValue, 0, 0));
  Rf_classgets(env, nano_reqAio);
  Rf_setAttrib(env, nano_IdSymbol, Rf_ScalarInteger(id));
  Rf_defineVar(nano_AioSymbol, aio, env);

  PROTECT(fun = R_mkClosure(R_NilValue, nano_aioFuncMsg, clo));
  R_MakeActiveBinding(nano_DataSymbol, fun, env);

  UNPROTECT(3);
  return env;

  fail:
  nng_aio_free(saio->aio);
  failmem:
  free(raio);
  free(saio);
  NANO_FREE(buf);
  return mk_error_data(xc);

}

SEXP rnng_set_promise_context(SEXP x, SEXP ctx) {

  if (TYPEOF(x) != ENVSXP)
    return R_NilValue;

  const SEXP aio = nano_findVarInFrame(x, nano_AioSymbol, NULL);
  if (NANO_PTR_CHECK(aio, nano_AioSymbol))
    return R_NilValue;

  nano_aio *raio = (nano_aio *) NANO_PTR(aio);

  if (eln2 == NULL)
    nano_load_later();

  SEXP node;
  int done;
  nano_cv *ncv = (nano_cv *) raio->next;
  switch (raio->type) {
  case REQAIO:
  case REQAIOS: {
    NANO_SET_ENCLOS(x, ctx);
    nano_saio *saio = (nano_saio *) raio->cb;
    node = nano_PreserveObject(x);
    if (ncv != NULL) {
      nng_mtx_lock(ncv->mtx);
      saio->cb = node;
      done = raio->result != 0;
      nng_mtx_unlock(ncv->mtx);
    } else {
      nng_mtx_lock(nano_aio_mtx);
      saio->cb = node;
      done = raio->result != 0;
      nng_mtx_unlock(nano_aio_mtx);
    }
    if (done)
      later2(raio_invoke_cb, node);
    break;
  }
  case RECVAIO:
  case RECVAIOS:
  case IOV_RECVAIO:
  case IOV_RECVAIOS:
    NANO_SET_ENCLOS(x, ctx);
    node = nano_PreserveObject(x);
    if (ncv != NULL) {
      nng_mtx_lock(ncv->mtx);
      raio->cb = node;
      done = raio->result != 0;
      nng_mtx_unlock(ncv->mtx);
    } else {
      nng_mtx_lock(nano_aio_mtx);
      raio->cb = node;
      done = raio->result != 0;
      nng_mtx_unlock(nano_aio_mtx);
    }
    if (done)
      later2(raio_invoke_cb, node);
    break;
  case HTTP_AIO:
    NANO_SET_ENCLOS(x, ctx);
    node = nano_PreserveObject(x);
    nng_mtx_lock(nano_aio_mtx);
    raio->cb = node;
    done = raio->result != 0;
    nng_mtx_unlock(nano_aio_mtx);
    if (done)
      later2(haio_invoke_cb, node);
    break;
  case SENDAIO:
  case IOV_SENDAIO:
    break;
  }

  return R_NilValue;

}

// pipes -----------------------------------------------------------------------

SEXP rnng_pipe_notify(SEXP socket, SEXP cv, SEXP add, SEXP remove, SEXP flag) {

  if (NANO_PTR_CHECK(socket, nano_SocketSymbol))
    Rf_error("`socket` is not a valid Socket");

  int xc;
  nng_socket *sock;

  if (cv == R_NilValue) {

    sock = (nng_socket *) NANO_PTR(socket);
    if (NANO_INTEGER(add) && (xc = nng_pipe_notify(*sock, NNG_PIPE_EV_ADD_POST, NULL, NULL)))
      ERROR_OUT(xc);

    if (NANO_INTEGER(remove) && (xc = nng_pipe_notify(*sock, NNG_PIPE_EV_REM_POST, NULL, NULL)))
      ERROR_OUT(xc);

    return nano_success;

  } else if (NANO_PTR_CHECK(cv, nano_CvSymbol)) {
    Rf_error("`cv` is not a valid Condition Variable");
  }

  sock = (nng_socket *) NANO_PTR(socket);
  nano_cv *cvp = (nano_cv *) NANO_PTR(cv);
  const int flg = nano_integer(flag);

  cvp->flag = flg < 0 ? 1 : flg;

  if (NANO_INTEGER(add) && (xc = nng_pipe_notify(*sock, NNG_PIPE_EV_ADD_POST, pipe_cb_signal, cvp)))
    ERROR_OUT(xc);

  if (NANO_INTEGER(remove) && (xc = nng_pipe_notify(*sock, NNG_PIPE_EV_REM_POST, pipe_cb_signal, cvp)))
    ERROR_OUT(xc);

  R_MakeWeakRef(socket, cv, R_NilValue, FALSE);
  return nano_success;

}

// monitors --------------------------------------------------------------------

SEXP rnng_monitor_create(SEXP socket, SEXP cv) {

  if (NANO_PTR_CHECK(socket, nano_SocketSymbol))
    Rf_error("`socket` is not a valid Socket");

  if (NANO_PTR_CHECK(cv, nano_CvSymbol))
    Rf_error("`cv` is not a valid Condition Variable");

  const int n = 8;
  SEXP xptr;
  int xc;

  nano_monitor *monitor = calloc(1, sizeof(nano_monitor));
  NANO_ENSURE_ALLOC(monitor);
  monitor->ids = calloc(n, sizeof(int));
  NANO_ENSURE_ALLOC(monitor->ids);
  monitor->size = n;
  monitor->cv = (nano_cv *) NANO_PTR(cv);
  nng_socket *sock = (nng_socket *) NANO_PTR(socket);

  if ((xc = nng_pipe_notify(*sock, NNG_PIPE_EV_ADD_POST, pipe_cb_monitor, monitor)))
    goto failmem;

  if ((xc = nng_pipe_notify(*sock, NNG_PIPE_EV_REM_POST, pipe_cb_monitor, monitor)))
    goto failmem;

  PROTECT(xptr = R_MakeExternalPtr(monitor, nano_MonitorSymbol, R_NilValue));
  R_RegisterCFinalizerEx(xptr, monitor_finalizer, TRUE);
  NANO_CLASS2(xptr, "nanoMonitor", "nano");
  Rf_setAttrib(xptr, nano_SocketSymbol, Rf_ScalarInteger(nng_socket_id(*sock)));
  UNPROTECT(1);

  return xptr;

  failmem:
  if (monitor != NULL)
    free(monitor->ids);
  free(monitor);
  ERROR_OUT(xc);

}

SEXP rnng_monitor_read(SEXP x) {

  if (NANO_PTR_CHECK(x, nano_MonitorSymbol))
    Rf_error("`x` is not a valid Monitor");

  nano_monitor *monitor = (nano_monitor *) NANO_PTR(x);

  nano_cv *ncv = monitor->cv;
  nng_mtx *mtx = ncv->mtx;

  SEXP out;
  nng_mtx_lock(mtx);
  const int updates = monitor->updates;
  if (updates) {
    out = Rf_allocVector(INTSXP, updates);
    int *op = INTEGER(out);
    for (int i = 0; i < updates; i++)
      op[i] = monitor->ids[i];
    monitor->updates = 0;
  }
  nng_mtx_unlock(mtx);

  if (!updates)
    out = R_NilValue;

  return out;

}

// specials --------------------------------------------------------------------

SEXP rnng_suspend_interrupts(SEXP suspend) {

  if (LOGICAL(suspend)[0]) {
    R_interrupts_suspended = TRUE;
  } else {
    // clear any pending interrupt whilst still suspended so that a stale
    // signal (e.g. from a cancelled task) cannot fire once un-suspended
#ifdef _WIN32
    UserBreak = 0;
#else
    R_interrupts_pending = 0;
#endif
    R_interrupts_suspended = FALSE;
  }

  return R_NilValue;

}
