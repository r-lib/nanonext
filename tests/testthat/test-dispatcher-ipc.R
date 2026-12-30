test_that("IPC and TLS dispatchers route, cancel, queue, and stop cleanly", {
  skip_on_cran()
  local_dispatcher_stop <- function(x, env = parent.frame()) {
    force(x)
    defer(try(.dispatcher_stop(x), silent = TRUE), env)
  }
  local_daemon_reap <- function(x, env = parent.frame()) {
    force(x)
    defer(reap(x), env, priority = "last")
  }
  local_rng_kind <- function(kind, env = parent.frame()) {
    force(kind)
    defer(do.call(RNGkind, as.list(kind)), env)
  }
  if (.Platform$OS.type == "windows") {
    disp_poly_url <- sprintf("winpipe://nanonext-dpoly-%d", Sys.getpid())
  } else {
    disp_poly_url <- sprintf("ipc://%s", tempfile())
  }
  disp_inproc_url <- sprintf("inproc://disp-test-%d", Sys.getpid())
  local_preserve_seed()
  local_rng_kind(RNGkind())
  RNGkind("L'Ecuyer-CMRG")
  .advance()
  stream <- .Random.seed
  cvar <- cv()
  client <- socket("req", listen = disp_inproc_url)
  local_reap(client)
  disp <- .dispatcher_start(disp_poly_url, disp_inproc_url, NULL, NULL, stream, NULL, cvar)
  local_dispatcher_stop(disp)
  expect_type(disp, "externalptr")
  expect_identical(attr(disp, "url"), disp_poly_url)
  daemon <- socket("poly", dial = disp_poly_url)
  local_daemon_reap(daemon)
  .dispatcher_wait(disp, 1L)
  init_data <- recv(daemon, mode = "raw", block = 2000)
  expect_type(init_data, "raw")
  info <- .dispatcher_info(disp)
  expect_equal(length(info), 5L)
  expect_true(info[1L] >= 1L)
  expect_true(info[2L] >= 1L)
  cap <- .dispatcher_capacity(disp)
  expect_type(cap, "double")
  expect_identical(names(cap), c("used", "peak", "capacity"))
  expect_true(is.na(cap[["capacity"]]))
  expect_true(cap[["used"]] >= 0)
  expect_true(cap[["peak"]] >= cap[["used"]])
  task_msg <- raw(13)
  task_msg[1] <- as.raw(7)
  task_msg[5] <- as.raw(1L)
  send(client, task_msg, mode = "raw", block = 2000)
  task_recv <- recv(daemon, mode = "raw", block = 2000)
  expect_type(task_recv, "raw")
  send(daemon, raw(13), mode = "raw", block = 2000)
  result <- recv(client, mode = "raw", block = 2000)
  expect_type(result, "raw")
  info2 <- .dispatcher_info(disp)
  expect_true(info2[5L] >= 1L)
  ctx <- context(client)
  local_reap(ctx)
  aio <- request(ctx, data = "task", id = disp)
  task_recv2 <- recv(daemon, mode = "raw", block = 2000)
  expect_type(task_recv2, "raw")
  expect_true(stop_request(aio))
  cancel_sig <- recv(daemon, mode = "raw", block = 2000)
  expect_equal(length(cancel_sig), 0L)
  close(ctx)
  ctx2 <- context(client)
  local_reap(ctx2)
  aio2 <- request(ctx2, data = "queued_task", id = disp)
  while (.dispatcher_info(disp)[3L] == 0L) {
    msleep(1)
  }
  send(daemon, raw(13), mode = "raw", block = 2000)
  expect_true(stop_request(aio2))
  close(ctx2)
  expect_null(.dispatcher_stop(disp))
  expect_equal(length(.dispatcher_info(disp)), 5L)
  expect_null(.dispatcher_stop(disp))
  close(daemon)
  close(client)
  cvar2 <- cv()
  client2 <- socket("req", listen = disp_inproc_url)
  local_reap(client2)
  disp2 <- .dispatcher_start(disp_poly_url, disp_inproc_url, NULL, NULL, stream, 2L, cvar2)
  local_dispatcher_stop(disp2)
  expect_type(disp2, "externalptr")
  expect_true(.dispatcher_gate(disp2))
  expect_true(.dispatcher_try_gate(disp2))
  expect_equal(.dispatcher_capacity(disp2)[["capacity"]], 2)
  expect_null(.dispatcher_stop(disp2))
  close(client2)
  cvar2u <- cv()
  client2u <- socket("req", listen = disp_inproc_url)
  local_reap(client2u)
  disp2u <- .dispatcher_start(disp_poly_url, disp_inproc_url, NULL, NULL, stream, NULL, cvar2u)
  local_dispatcher_stop(disp2u)
  expect_true(.dispatcher_try_gate(disp2u))
  expect_null(.dispatcher_stop(disp2u))
  close(client2u)
  disp_tls_cert <- write_cert(cn = "127.0.0.1")
  disp_tls <- tls_config(server = disp_tls_cert$server)
  disp_inproc_url3 <- sprintf("inproc://disp-test3-%d", Sys.getpid())
  cvar3 <- cv()
  client3 <- socket("req", listen = disp_inproc_url3)
  local_reap(client3)
  disp3 <- .dispatcher_start(
    "tls+tcp://127.0.0.1:0",
    disp_inproc_url3,
    disp_tls,
    NULL,
    stream,
    NULL,
    cvar3
  )
  local_dispatcher_stop(disp3)
  expect_type(disp3, "externalptr")
  disp3_url <- attr(disp3, "url")
  expect_type(disp3_url, "character")
  disp_tls_client <- tls_config(client = disp_tls_cert$client)
  daemon3 <- socket("poly", dial = disp3_url, tls = disp_tls_client)
  local_daemon_reap(daemon3)
  .dispatcher_wait(disp3, 1L)
  init_data3 <- recv(daemon3, mode = "raw", block = 2000)
  expect_type(init_data3, "raw")
  expect_true(.dispatcher_info(disp3)[1L] >= 1L)
  expect_null(.dispatcher_stop(disp3))
  close(daemon3)
  close(client3)
  q_durld <- sprintf("inproc://%s", random(8))
  q_durl <- sprintf("inproc://%s", random(8))
  q_client <- socket("req", listen = q_durld)
  local_reap(q_client)
  opt(q_client, "req:resend-time") <- 0L
  q_disp <- .dispatcher_start(q_durl, q_durld, NULL, NULL, stream, 100, NULL)
  local_dispatcher_stop(q_disp)
  q_daemon <- socket("poly", dial = q_durl)
  local_daemon_reap(q_daemon)
  .dispatcher_wait(q_disp, 1L)
  expect_type(recv(q_daemon, mode = "raw", block = 2000), "raw")
  q_ctxA <- context(q_client)
  local_reap(q_ctxA)
  q_aioA <- request(q_ctxA, data = "A", id = q_disp)
  expect_type(recv(q_daemon, mode = "raw", block = 2000), "raw")
  while (.dispatcher_info(q_disp)[4L] < 1L) {
    msleep(1)
  }
  q_ctxB <- context(q_client)
  local_reap(q_ctxB)
  q_aioB <- request(q_ctxB, data = "B", id = q_disp)
  while (.dispatcher_info(q_disp)[3L] < 1L) {
    msleep(1)
  }
  q_ctxC <- context(q_client)
  local_reap(q_ctxC)
  q_aioC <- request(q_ctxC, data = "C", id = q_disp)
  while (.dispatcher_info(q_disp)[3L] < 2L) {
    msleep(1)
  }
  expect_equal(.dispatcher_info(q_disp)[3L], 2L)
  expect_true(.dispatcher_capacity(q_disp)[["used"]] > 0)
  expect_true(stop_request(q_aioC))
  while (.dispatcher_info(q_disp)[3L] > 1L) {
    msleep(1)
  }
  expect_equal(.dispatcher_info(q_disp)[3L], 1L)
  q_ctxD <- context(q_client)
  local_reap(q_ctxD)
  q_aioD <- request(q_ctxD, data = "D", id = q_disp)
  while (.dispatcher_info(q_disp)[3L] < 2L) {
    msleep(1)
  }
  expect_equal(send(q_daemon, raw(13), mode = "raw", block = 2000), 0L)
  expect_type(recv(q_daemon, mode = "raw", block = 2000), "raw")
  while (.dispatcher_info(q_disp)[3L] > 1L) {
    msleep(1)
  }
  expect_equal(.dispatcher_info(q_disp)[3L], 1L)
  expect_false(stop_request(q_aioA))
  expect_equal(send(q_daemon, raw(13), mode = "raw", block = 2000), 0L)
  expect_type(recv(q_daemon, mode = "raw", block = 2000), "raw")
  while (.dispatcher_info(q_disp)[3L] > 0L) {
    msleep(1)
  }
  expect_equal(send(q_daemon, raw(13), mode = "raw", block = 2000), 0L)
  while (.dispatcher_info(q_disp)[4L] > 0L) {
    msleep(1)
  }
  expect_equal(send(q_daemon, raw(13), mode = "raw", block = 2000), 0L)
  msleep(100)
  expect_null(.dispatcher_stop(q_disp))
  expect_equal(as.integer(close(q_daemon)), 0L)
  expect_equal(as.integer(close(q_client)), 0L)
  b_durld <- sprintf("inproc://%s", random(8))
  b_durl <- sprintf("inproc://%s", random(8))
  b_client <- socket("req", listen = b_durld)
  local_reap(b_client)
  opt(b_client, "req:resend-time") <- 0L
  b_disp <- .dispatcher_start(b_durl, b_durld, NULL, NULL, stream, NULL, NULL)
  local_dispatcher_stop(b_disp)
  b_daemon <- socket("poly", dial = b_durl)
  local_daemon_reap(b_daemon)
  .dispatcher_wait(b_disp, 1L)
  expect_type(recv(b_daemon, mode = "raw", block = 2000), "raw")
  b_ctx <- context(b_client)
  local_reap(b_ctx)
  b_aio <- request(b_ctx, data = "task", id = b_disp)
  expect_type(recv(b_daemon, mode = "raw", block = 2000), "raw")
  while (.dispatcher_info(b_disp)[4L] < 1L) {
    msleep(1)
  }
  expect_true(stop_request(b_aio))
  expect_equal(length(recv(b_daemon, mode = "raw", block = 2000)), 0L)
  expect_null(.dispatcher_stop(b_disp))
  expect_equal(as.integer(close(b_daemon)), 0L)
  expect_equal(as.integer(close(b_client)), 0L)
  f_durld <- sprintf("inproc://%s", random(8))
  expect_snapshot(
    .dispatcher_start("foobar://invalid", f_durld, NULL, NULL, stream, NULL),
    error = TRUE
  )
  expect_snapshot(
    .dispatcher_start(
      sprintf("inproc://%s", random(8)),
      sprintf("inproc://%s", random(8)),
      NULL,
      NULL,
      stream,
      NULL
    ),
    error = TRUE
  )
})
