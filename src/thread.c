// nanonext - C level - Threaded Applications ----------------------------------

#define NANONEXT_IO
#include "nanonext.h"

// threads --------------------------------------------------------------------

static nng_mtx *nano_wait_mtx = NULL;
static nng_cv *nano_wait_cv = NULL;
static nng_thread *nano_wait_thr = NULL;
static nng_aio *nano_shared_aio = NULL;
static int nano_wait_condition = 0;

void nano_thread_shutdown(void) {
  if (nano_wait_thr == NULL)
    return;
  nng_mtx_lock(nano_wait_mtx);
  nng_aio *aio = nano_shared_aio;
  nano_wait_condition = -1;
  nng_cv_wake(nano_wait_cv);
  nng_mtx_unlock(nano_wait_mtx);
  if (aio != NULL)
    nng_aio_stop(aio);
  nng_thread_destroy(nano_wait_thr);
  nng_cv_free(nano_wait_cv);
  nng_mtx_free(nano_wait_mtx);
  nano_wait_thr = NULL;
}

static void thread_finalizer(SEXP xptr) {

  if (NANO_PTR(xptr) == NULL || nano_forked) return;
  if (NANO_FINALIZED) { R_ClearExternalPtr(xptr); return; }
  nng_thread *xp = (nng_thread *) NANO_PTR(xptr);
  nng_thread_destroy(xp);

}

// # nocov start
// tested interactively

static void thread_aio_finalizer(SEXP xptr) {

  if (NANO_PTR(xptr) == NULL || nano_forked) return;
  if (NANO_FINALIZED) { R_ClearExternalPtr(xptr); return; }
  nano_thread_aio *xp = (nano_thread_aio *) NANO_PTR(xptr);
  nano_cv *ncv = xp->cv;
  nng_mtx *mtx = ncv->mtx;
  nng_cv *cv = ncv->cv;
  nng_aio_stop(xp->aio);
  nng_thread_destroy(xp->thr);
  nng_cv_free(cv);
  nng_mtx_free(mtx);
  free(ncv);
  free(xp);

}


static void rnng_wait_thread_single(void *args) {

  nano_thread_aio *taio = (nano_thread_aio *) args;
  nano_cv *ncv = taio->cv;
  nng_mtx *mtx = ncv->mtx;
  nng_cv *cv = ncv->cv;

  nng_aio_wait(taio->aio);

  nng_mtx_lock(mtx);
  ncv->condition = 1;
  nng_cv_wake(cv);
  nng_mtx_unlock(mtx);

}

static void single_wait_thread_create(SEXP x) {

  nano_aio *aiop = (nano_aio *) NANO_PTR(x);

  int xc, signalled;
  nano_thread_aio *taio = NULL;
  nano_cv *ncv = NULL;

  taio = malloc(sizeof(nano_thread_aio));
  NANO_ENSURE_ALLOC(taio);
  ncv = calloc(1, sizeof(nano_cv));
  NANO_ENSURE_ALLOC(ncv);
  taio->aio = aiop->aio;
  taio->cv = ncv;
  nng_mtx *mtx = NULL;
  nng_cv *cv = NULL;

  if ((xc = nng_mtx_alloc(&mtx)) ||
      (xc = nng_cv_alloc(&cv, mtx)))
    goto fail;

  ncv->mtx = mtx;
  ncv->cv = cv;

  if ((xc = nng_thread_create(&taio->thr, rnng_wait_thread_single, taio)))
    goto fail;

  SEXP xptr;
  PROTECT(xptr = R_MakeExternalPtr(taio, R_NilValue, R_NilValue));
  R_RegisterCFinalizerEx(xptr, thread_aio_finalizer, TRUE);
  R_MakeWeakRef(x, xptr, R_NilValue, TRUE);
  UNPROTECT(1);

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
    nng_mtx_unlock(mtx);
    if (signalled) break;
    R_CheckUserInterrupt();
  }

  return;

  fail:
  nng_cv_free(cv);
  nng_mtx_free(mtx);
  failmem:
  free(ncv);
  free(taio);
  ERROR_OUT(xc);

}

// # nocov end

static void thread_duo_finalizer(SEXP xptr) {

  if (NANO_PTR(xptr) == NULL || nano_forked) return;
  nano_thread_duo *xp = (nano_thread_duo *) NANO_PTR(xptr);
  nano_cv *ncv = xp->cv;
  if (ncv != NULL) {
    nng_mtx *mtx = ncv->mtx;
    nng_cv *cv = ncv->cv;
    nng_mtx_lock(mtx);
    ncv->condition = -1;
    nng_cv_wake(cv);
    nng_mtx_unlock(mtx);
  }
  nng_thread_destroy(xp->thr);
  free(xp);

}

static void rnng_wait_thread(void *args) {

  while (1) {
    nng_mtx_lock(nano_wait_mtx);
    while (nano_wait_condition == 0)
      nng_cv_wait(nano_wait_cv);
    if (nano_wait_condition == -1) {
      nng_mtx_unlock(nano_wait_mtx);
      break;
    }
    nng_mtx_unlock(nano_wait_mtx);

    nng_aio_wait(nano_shared_aio);

    nng_mtx_lock(nano_wait_mtx);
    nano_shared_aio = NULL;
    if (nano_wait_condition == 1)
      nano_wait_condition = 0;
    nng_cv_wake(nano_wait_cv);
    nng_mtx_unlock(nano_wait_mtx);
  }

}

SEXP rnng_wait_thread_create(SEXP x) {

  const SEXPTYPE typ = TYPEOF(x);
  if (typ == ENVSXP) {

    const SEXP coreaio = nano_findVarInFrame(x, nano_AioSymbol, NULL);
    if (NANO_PTR_CHECK(coreaio, nano_AioSymbol))
      return x;

    nano_aio *aiop = (nano_aio *) NANO_PTR(coreaio);

    int xc, signalled;

    if (nano_wait_thr == NULL) {
      if ((xc = nng_mtx_alloc(&nano_wait_mtx)) ||
          (xc = nng_cv_alloc(&nano_wait_cv, nano_wait_mtx)) ||
          (xc = nng_thread_create(&nano_wait_thr, rnng_wait_thread, NULL)))
        goto fail;
    }

    int thread_required = 0;
    nng_mtx_lock(nano_wait_mtx);
    if (nano_wait_condition == 0) {
      nano_shared_aio = aiop->aio;
      nano_wait_condition = 1;
      nng_cv_wake(nano_wait_cv);
    } else {
      thread_required = nano_shared_aio != aiop->aio;
    }
    nng_mtx_unlock(nano_wait_mtx);

    if (thread_required) {

      PROTECT(coreaio);
      single_wait_thread_create(coreaio);
      UNPROTECT(1);

    } else {

      nng_time time = nng_clock();

      while (1) {
        time = time + 400;
        signalled = 1;
        nng_mtx_lock(nano_wait_mtx);
        while (nano_wait_condition == 1) {
          if (nng_cv_until(nano_wait_cv, time) == NNG_ETIMEDOUT) {
            signalled = 0;
            break;
          }
        }
        nng_mtx_unlock(nano_wait_mtx);
        if (signalled) break;
        R_CheckUserInterrupt();
      }

    }

    switch (aiop->type) {
    case RECVAIO:
    case REQAIO:
    case IOV_RECVAIO:
    case RECVAIOS:
    case REQAIOS:
    case IOV_RECVAIOS:
      nano_aio_get_msg(x);
      break;
    case SENDAIO:
    case IOV_SENDAIO:
    case DEVICE_AIO:
      nano_aio_result(x);
      break;
    case HTTP_AIO:
      nano_aio_http_status(x);
      break;
    }

    return x;

    fail:
    nng_cv_free(nano_wait_cv);
    nng_mtx_free(nano_wait_mtx);
    ERROR_OUT(xc);

  } else if (typ == VECSXP) {

    const R_xlen_t xlen = Rf_xlength(x);
    const SEXP *xp = VECTOR_PTR_RO(x);
    for (R_xlen_t i = 0; i < xlen; i++) {
      rnng_wait_thread_create(xp[i]);
    }

  }

  return x;

}

static void rnng_signal_thread(void *args) {

  nano_thread_duo *duo = (nano_thread_duo *) args;
  nano_cv *ncv = duo->cv;
  nng_mtx *mtx = ncv->mtx;
  nng_cv *cv = ncv->cv;
  nano_cv *ncv2 = duo->cv2;
  nng_mtx *mtx2 = ncv2->mtx;
  nng_cv *cv2 = ncv2->cv;

  int incr, cond = 0;

  nng_mtx_lock(mtx);
  while (ncv->condition == cond)
    nng_cv_wait(cv);
  if (ncv->condition < 0) {
    ncv->condition = cond;
    nng_mtx_unlock(mtx);
    return;
  }
  incr = ncv->condition - cond;
  cond = cond + incr;
  nng_mtx_unlock(mtx);

  while (1) {

    nng_mtx_lock(mtx2);
    ncv2->condition = ncv2->condition + incr;
    nng_cv_wake(cv2);
    nng_mtx_unlock(mtx2);

    nng_mtx_lock(mtx);
    while (ncv->condition == cond)
      nng_cv_wait(cv);
    if (ncv->condition < 0) {
      ncv->condition = cond;
      nng_mtx_unlock(mtx);
      break;
    }
    incr = ncv->condition - cond;
    cond = cond + incr;
    nng_mtx_unlock(mtx);

  }

}

SEXP rnng_signal_thread_create(SEXP cv, SEXP cv2) {

  if (NANO_PTR_CHECK(cv, nano_CvSymbol))
    Rf_error("`cv` is not a valid Condition Variable");

  if (NANO_PTR_CHECK(cv2, nano_CvSymbol))
    Rf_error("`cv2` is not a valid Condition Variable");

  int xc;
  nano_thread_duo *duo = malloc(sizeof(nano_thread_duo));
  NANO_ENSURE_ALLOC(duo);

  SEXP existing = Rf_getAttrib(cv, nano_ThreadSymbol);
  if (existing != R_NilValue) {
    thread_duo_finalizer(existing);
    R_ClearExternalPtr(existing);
  }

  nano_cv *ncv = (nano_cv *) NANO_PTR(cv);
  nano_cv *ncv2 = (nano_cv *) NANO_PTR(cv2);
  duo->cv = ncv;
  duo->cv2 = ncv2;

  nng_mtx *dmtx = ncv->mtx;
  nng_mtx_lock(dmtx);
  ncv->condition = 0;
  nng_mtx_unlock(dmtx);

  if ((xc = nng_thread_create(&duo->thr, rnng_signal_thread, duo)))
    goto fail;

  SEXP xptr = R_MakeExternalPtr(duo, R_NilValue, R_NilValue);
  Rf_setAttrib(cv, nano_ThreadSymbol, xptr);
  R_RegisterCFinalizerEx(xptr, thread_duo_finalizer, TRUE);

  return cv2;

  fail:
  free(duo);
  Rf_setAttrib(cv, nano_ThreadSymbol, R_NilValue);
  failmem:
  ERROR_OUT(xc);

}

static char *nano_readline(void) {

  size_t sz = NANONEXT_INIT_BUFSIZE;
  size_t cur = 0;
  char *buf = malloc(sz);
  if (buf == NULL) {
    return NULL;
  }

  int c;
  while ((c = fgetc(stdin)) != EOF) {
    if (cur + 1 >= sz) {
      sz += sz;
      char *nbuf = realloc(buf, sz);
      if (nbuf == NULL)
        break;
      buf = nbuf;
    }

    buf[cur++] = (char) c;
    if (c == '\n')
      break;
  }

  if (cur == 0 && c == EOF) {
    free(buf);
    return NULL;
  }

  buf[cur] = '\0';
  return buf;

}

static void nano_read_thread(void *arg) {

  int xc = 0;
  nng_socket sock = {0};
  nng_dialer dp = {0};
  if ((xc = nng_push0_open(&sock)) ||
      (xc = nng_socket_set_size(sock, NNG_OPT_RECVMAXSZ, 0)) ||
      (xc = nng_dialer_create(&dp, sock, "inproc://nanonext-reserved-reader")) ||
      (xc = nng_dialer_start(dp, 0)))
    goto cleanup;

  char *buf = NULL;
  while (1) {
    buf = nano_readline();
    if (buf == NULL)
      break;
    xc = nng_send(sock, buf, strlen(buf) + 1, 0);
    free(buf);
    if (xc)
      break;
  }

  cleanup:
  nng_socket_close(sock);

}

SEXP rnng_read_stdin(SEXP interactive) {

  if (NANO_INTEGER(interactive))
    Rf_error("can only be used in non-interactive sessions");

  int xc;
  nano_socket *sock = NULL;
  nng_listener *lp = malloc(sizeof(nng_listener));
  NANO_ENSURE_ALLOC(lp);

  if ((xc = nano_socket_open(&sock, nng_pull0_open)))
    goto failmem;

  if ((xc = nng_listener_create(lp, sock->sock, "inproc://nanonext-reserved-reader")) ||
      (xc = nng_listener_start(*lp, 0)))
    goto fail;

  nng_thread *thr;

  if ((xc = nng_thread_create(&thr, nano_read_thread, NULL)))
    ERROR_OUT(xc);

  SEXP socket, con, thread;
  PROTECT(thread = R_MakeExternalPtr(thr, R_NilValue, R_NilValue));
  R_RegisterCFinalizerEx(thread, thread_finalizer, TRUE);
  PROTECT(con = R_MakeExternalPtr(lp, R_NilValue, thread));
  R_RegisterCFinalizerEx(con, listener_finalizer, TRUE);
  PROTECT(socket = R_MakeExternalPtr(sock, nano_SocketSymbol, con));
  R_RegisterCFinalizerEx(socket, socket_finalizer, TRUE);

  NANO_CLASS2(socket, "nanoSocket", "nano");
  Rf_setAttrib(socket, nano_IdSymbol, Rf_ScalarInteger(nng_socket_id(sock->sock)));
  Rf_setAttrib(socket, nano_ProtocolSymbol, Rf_mkString("pull"));
  Rf_setAttrib(socket, nano_StateSymbol, Rf_mkString("opened"));

  UNPROTECT(3);
  return socket;

  fail:
  nng_socket_close(sock->sock);
  free(sock);
  failmem:
  free(lp);
  ERROR_OUT(xc);

}
