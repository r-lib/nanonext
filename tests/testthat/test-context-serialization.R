test_that("condition variables, contexts, serialization, and pub/sub work together", {
  expect_s3_class(cv <- cv(), "conditionVariable")
  expect_type(capture.output(print(cv)), "character")
  expect_false(until(cv, 10L))
  expect_false(until(cv, 10))
  expect_false(until_(cv, 10L))
  expect_false(until_(cv, 10))
  expect_false(until_(cv, "test"))
  expect_equal(cv_reset(cv), 0L)
  expect_equal(cv_value(cv), 0L)
  req <- nano("req", listen = "inproc://testing")
  local_reap(req$socket)
  local_reap(req$listener[[1L]])
  expect_s3_class(req, "nanoObject")
  rep <- socket("rep", dial = "inproc://testing", listen = "inproc://testing2")
  local_reap(rep)
  local_reap(rep$dialer[[1L]])
  local_reap(rep$listener[[1L]])
  expect_s3_class(rep, "nanoSocket")
  expect_type(capture.output(print(rep)), "character")
  expect_equal(stat(rep, "dialers"), 1)
  expect_equal(stat(rep, "protocol"), "rep")
  expect_null(stat(rep, "nonexistentstat"))
  expect_type(stat(rep, "name"), "character")
  expect_equal(stat(rep, "listeners"), 1)
  expect_s3_class(req$opt("req:resend-time", 1000), "nano")
  expect_equal(req$opt("req:resend-time"), 1000L)
  expect_snapshot(error = TRUE, req$opt("none"))
  ctx_open <- req$context_open()
  local_reap(req$context)
  expect_type(ctx_open, "externalptr")
  expect_s3_class(req$context, "nanoContext")
  expect_s3_class(req$context, "nano")
  expect_true(is_nano(req$context))
  expect_type(req$context$id, "integer")
  expect_equal(req$context$state, "opened")
  expect_equal(req$context$protocol, "req")
  expect_s3_class(req$opt("send-timeout", 1000), "nano")
  expect_equal(req$opt("send-timeout"), 1000L)
  expect_snapshot(error = TRUE, req$opt("false", 100))
  expect_snapshot(error = TRUE, req$opt("false"))
  expect_snapshot(error = TRUE, req$opt("false", "false"))
  expect_snapshot(error = TRUE, req$opt("false", NULL))
  expect_snapshot(error = TRUE, req$opt("false", TRUE))
  expect_snapshot(error = TRUE, req$opt("false", list()))
  ctx <- context(rep)
  local_reap(ctx)
  expect_s3_class(ctx, "nanoContext")
  expect_type(capture.output(print(ctx)), "character")
  expect_true(is_error_value(recv(ctx, block = FALSE)))
  expect_true(.mark())
  expect_s3_class(csaio <- req$send_aio(data.frame(), mode = 1L, timeout = 500), "sendAio")
  expect_equal(call_aio_(csaio)$result, 0L)
  expect_s3_class(craio <- recv_aio(ctx, mode = 8L, timeout = 500), "recvAio")
  expect_type(res <- collect_aio(craio), "raw")
  expect_type(unserialize(res[9:length(res)]), "list")
  expect_false(.mark(FALSE))
  expect_equal(req$send("context test", mode = "raw", block = 500), 0L)
  expect_equal(recv(ctx, mode = "string", block = 500), "context test")
  expect_type(req$send(data.frame(), mode = "serial", block = 500), "integer")
  expect_s3_class(msg <- recv_aio(ctx, mode = "serial", timeout = 500), "recvAio")
  expect_type(.unresolved(msg), "logical")
  expect_type(unresolved(msg), "logical")
  expect_s3_class(call_aio(msg)$data, "data.frame")
  expect_false(unresolved(msg))
  expect_equal(req$send(c(TRUE, FALSE, TRUE), mode = 2L, block = 500), 0L)
  expect_s3_class(msg <- recv_aio(ctx, mode = 6L, timeout = 500), "recvAio")
  expect_type(msg[], "logical")
  expect_identical(collect_aio(msg), collect_aio_(msg))
  expect_s3_class(err <- send_aio(ctx, msg[["data"]], mode = "serial"), "sendAio")
  expect_null(stop_aio(err))
  expect_s3_class(err <- send_aio(ctx, "test"), "sendAio")
  expect_s3_class(call_aio(err)$result, "errorValue")
  expect_s3_class(call_aio(list(err))[[1L]][["result"]], "errorValue")
  expect_s3_class(call_aio_(err)$result, "errorValue")
  expect_s3_class(call_aio_(list(item = err))[["item"]][["result"]], "errorValue")
  expect_s3_class(collect_aio(err), "errorValue")
  expect_s3_class(collect_aio(list(item = err))[["item"]], "errorValue")
  expect_s3_class(collect_aio_(list(err))[[1L]], "errorValue")
  expect_equal(req$send(serialize(NULL, NULL, ascii = TRUE), mode = 2L, block = 500), 0L)
  expect_null(call_aio(recv_aio(ctx, mode = 1L, timeout = 500))[["value"]])
  expect_s3_class(saio <- send_aio(ctx, as.raw(1L), mode = 2L, timeout = 500), "sendAio")
  expect_identical(req$recv(mode = 8L, block = 500), as.raw(1L))
  expect_s3_class(
    rek <- request(
      req$context,
      c(1 + (0 + 3i), 4 + (0 + 2i)),
      send_mode = 2L,
      recv_mode = "complex",
      timeout = 500
    ),
    "recvAio"
  )
  expect_equal(reply(ctx, execute = identity, recv_mode = 3L, send_mode = "raw", timeout = 500), 0L)
  expect_type(call_aio(rek)[["data"]], "complex")
  expect_s3_class(
    rek <- request(
      req$context,
      c(1 + (0 + 3i), 4 + (0 + 2i)),
      send_mode = "serial",
      recv_mode = "serial",
      timeout = 500
    ),
    "recvAio"
  )
  expect_equal(reply(ctx, execute = identity, recv_mode = 1L, send_mode = 1L, timeout = 500), 0L)
  expect_type(call_aio(rek)[["data"]], "complex")
  expect_type(rek[["aio"]], "integer")
  expect_type(
    cfg <- serial_config(
      class = c("invalid", "custom"),
      sfunc = list(identity, function(x) raw(1L)),
      ufunc = list(identity, as.integer)
    ),
    "list"
  )
  opt(req$socket, "serial") <- cfg
  opt(rep, "serial") <- cfg
  custom <- list(`class<-`(new.env(), "custom"), new.env())
  expect_equal(send(req$socket, custom, mode = "serial", block = 500), 0L)
  expect_type(recv(rep, block = 500)[[1L]], "integer")
  custom <- list(`class<-`(new.env(), "unused"), new.env())
  expect_equal(send(req$socket, custom, mode = "serial", block = 500), 0L)
  expect_type(recv(rep, block = 500), "list")
  cfg <- serial_config("custom", function(x) as.raw(length(x)), function(x) {
    lapply(seq_len(as.integer(x)), new.env)
  })
  expect_type(cfg, "list")
  opt(req$socket, "serial") <- cfg
  opt(rep, "serial") <- cfg
  expect_equal(send(rep, custom, block = 500), 0L)
  expect_type(recv(req$socket, mode = 1L, block = 500), "list")
  cfg <- serial_config(
    c("error_env", "string_class"),
    list(function(x) stop("serialization failue"), function(x) "serialized string"),
    list(function(x) stop(), function(x) stop())
  )
  opt(req$socket, "serial") <- cfg
  expect_snapshot(error = TRUE, send(req$socket, `class<-`(new.env(), "error_env"), block = 500))
  expect_snapshot(error = TRUE, send(req$socket, `class<-`(new.env(), "string_class"), block = 500))
  opt(req$socket, "serial") <- cfg
  opt(req$socket, "serial") <- list()
  opt(rep, "serial") <- list()
  capture_message <- function(expr) {
    path <- tempfile()
    con <- file(path, open = "wt")
    sink(con, type = "message")
    on.exit(
      {
        sink(type = "message")
        close(con)
        unlink(path)
      },
      add = TRUE
    )
    expr
  }
  cfg <- serial_config("ufunc_error", function(x) raw(1L), function(x) stop("hook failure"))
  opt(req$socket, "serial") <- cfg
  opt(rep, "serial") <- cfg
  expect_equal(
    send(req$socket, `class<-`(new.env(), "ufunc_error"), mode = "serial", block = 500),
    0L
  )
  capture_message(expect_s3_class(res <- recv(rep, mode = "serial", block = 500), "errorValue"))
  expect_equal(as.integer(res), 1000L)
  expect_equal(
    send(req$socket, list(`class<-`(new.env(), "ufunc_error"), "ok"), mode = "serial", block = 500),
    0L
  )
  capture_message(expect_type(res <- recv(rep, mode = "serial", block = 500), "list"))
  expect_s3_class(res[[1L]], "errorValue")
  expect_equal(as.integer(res[[1L]]), 1000L)
  expect_equal(res[[2L]], "ok")
  expect_equal(send(req$socket, "next message", mode = "serial", block = 500), 0L)
  expect_equal(recv(rep, mode = "serial", block = 500), "next message")
  opt(req$socket, "serial") <- list()
  opt(rep, "serial") <- list()
  expect_equal(send(rep, TRUE, block = 500), 0L)
  expect_true(recv(req$socket, block = 500))
  expect_snapshot(error = TRUE, serial_config(1L, identity, identity))
  expect_snapshot(
    error = TRUE,
    serial_config(c("custom", "custom2"), list(identity), list(identity))
  )
  expect_snapshot(error = TRUE, serial_config("custom", "func1", "func2"))
  expect_snapshot(error = TRUE, serial_config("custom", identity, "func2"))
  expect_snapshot(error = TRUE, opt(rep, "wrong") <- cfg)
  expect_snapshot(error = TRUE, opt(rep, "serial") <- pairlist(a = 1L))
  expect_s3_class(
    cs <- request(req$context, "test", send_mode = "serial", cv = cv, timeout = 500, id = TRUE),
    "recvAio"
  )
  expect_false(is.null(cs$data))
  ctxn <- .context(rep)
  local_reap(ctxn)
  expect_type(ctxn, "externalptr")
  expect_s3_class(cr <- recv_aio(ctxn, mode = 8L, cv = cv, timeout = 500), "recvAio")
  expect_type(call_aio(cr)$data, "raw")
  expect_type(cr$aio, "integer")
  expect_type(send(ctxn, TRUE, mode = 0L, block = FALSE), "integer")
  ctxn <- .context(rep)
  local_reap(ctxn)
  expect_type(ctxn, "externalptr")
  ctx_req <- .context(req$socket)
  local_reap(ctx_req)
  expect_s3_class(cs <- request(ctx_req, data = TRUE, cv = NA, id = TRUE), "recvAio")
  expect_false(is.null(cs$data))
  expect_true(recv(ctxn, block = 500))
  expect_equal(send(ctxn, TRUE, mode = 1L, block = 500), 0L)
  ctx_req2 <- .context(req$socket)
  local_reap(ctx_req2)
  expect_s3_class(cs <- request(ctx_req2, data = TRUE, timeout = 5, id = TRUE), "recvAio")
  expect_false(stop_request(cs))
  expect_equal(reap(ctxn), 0L)
  expect_equal(as.integer(reap(ctxn)), 7L)
  expect_equal(pipe_notify(rep, cv, add = TRUE, flag = TRUE), 0L)
  expect_equal(pipe_notify(rep, cv, remove = TRUE, flag = tools::SIGCONT), 0L)
  expect_equal(pipe_notify(req$socket, cv = cv, add = TRUE), 0L)
  expect_equal(pipe_notify(rep, cv = NULL, add = TRUE, remove = TRUE), 0L)
  expect_snapshot(error = TRUE, request(err, "test", cv = cv))
  expect_snapshot(error = TRUE, recv_aio(err, cv = cv, timeout = 500))
  expect_snapshot(error = TRUE, wait(err))
  expect_snapshot(error = TRUE, wait_(err))
  expect_snapshot(error = TRUE, until(err, 10))
  expect_snapshot(error = TRUE, until_(err, 10))
  expect_snapshot(error = TRUE, cv_value(err))
  expect_snapshot(error = TRUE, cv_reset(err))
  expect_snapshot(error = TRUE, cv_signal(err))
  expect_snapshot(error = TRUE, pipe_notify(err, cv))
  expect_snapshot(error = TRUE, pipe_notify(rep, err))
  expect_equal(req$context_close(), 0L)
  expect_null(req$context_close)
  expect_equal(req$close(), 0L)
  expect_null(req$context)
  rep$dialer <- NULL
  expect_type(rep$dialer[[1L]], "externalptr")
  expect_equal(close(ctx), 0L)
  expect_equal(as.integer(suppressWarnings(close(ctx))), 7L)
  expect_equal(close(rep), 0L)
  pub <- nano("pub", listen = "inproc://ps")
  local_reap(pub$socket)
  local_reap(pub$listener[[1L]])
  expect_s3_class(pub, "nanoObject")
  sub <- nano("sub", dial = "inproc://ps", autostart = NA)
  local_reap(sub$socket)
  local_reap(sub$dialer[[1L]])
  expect_s3_class(sub, "nanoObject")
  expect_equal(cv_reset(cv), 0L)
  expect_equal(pipe_notify(pub$socket, cv, add = TRUE, remove = TRUE), 0L)
  expect_s3_class(sub$opt(name = "sub:prefnew", value = FALSE), "nano")
  expect_false(sub$opt(name = "sub:prefnew"))
  expect_snapshot(error = TRUE, sub$opt(name = "false", value = 100))
  expect_snapshot(error = TRUE, sub$opt(name = "false"))
  expect_snapshot(error = TRUE, sub$opt(name = "false", value = list()))
  expect_s3_class(sub$subscribe("test"), "nano")
  expect_s3_class(subscribe(sub$socket, NULL), "nano")
  expect_s3_class(sub$unsubscribe("test"), "nano")
  sub_ctx_open <- sub$context_open()
  local_reap(sub$context)
  expect_type(sub_ctx_open, "externalptr")
  expect_s3_class(sub$context, "nanoContext")
  expect_s3_class(sub$subscribe(12), "nano")
  expect_s3_class(sub$unsubscribe(12), "nano")
  expect_s3_class(sub$subscribe(NULL), "nano")
  expect_equal(sub$context_close(), 0L)
  expect_null(sub$context)
  expect_equal(sub$close(), 0L)
  expect_equal(pub$close(), 0L)
  expect_true(wait(cv))
  expect_type(cv2 <- cv(), "externalptr")
  expect_type(cv3 <- cv(), "externalptr")
  expect_type(cv %~>% cv2 %~>% cv3, "externalptr")
  expect_equal(cv_signal(cv), 0L)
  expect_equal(cv_value(cv), 1L)
  expect_true(wait_(cv3))
  expect_type(cv %~>% cv3, "externalptr")
  expect_snapshot(error = TRUE, "a" %~>% cv3)
  expect_snapshot(error = TRUE, cv3 %~>% "a")
})

test_that("serial receives recover invalid payloads and preserve edge values", {
  url <- sprintf("inproc://%s", basename(tempfile()))
  sender <- socket("pair", listen = url)
  local_reap(sender)
  receiver <- socket("pair", dial = url)
  local_reap(receiver)
  payload <- as.raw(c(1L, 2L, 3L, 0L, 255L))
  expect_equal(send(sender, payload, mode = "raw", block = 5000L), 0L)
  warning <- NULL
  value <- withCallingHandlers(
    recv(receiver, mode = "serial", block = 5000L),
    warning = function(cnd) {
      warning <<- cnd
      invokeRestart("muffleWarning")
    }
  )
  expect_s3_class(warning, "warning")
  expect_identical(conditionMessage(warning), "received data could not be unserialized")
  expect_identical(value, payload)

  values <- list(
    NULL,
    raw(),
    integer(),
    double(),
    character(),
    logical(),
    complex(),
    list(),
    c(NA_real_, NaN, Inf, -Inf),
    c("", NA_character_)
  )
  for (value in values) {
    expect_equal(send(sender, value, block = 5000L), 0L)
    expect_identical(recv(receiver, block = 5000L), value)
  }
})

test_that("RPC distinguishes execution errors, NULL, and converted results", {
  url <- sprintf("inproc://%s", basename(tempfile()))
  req <- socket("req", listen = url)
  local_reap(req)
  rep <- socket("rep", dial = url)
  local_reap(rep)
  client <- context(req)
  local_reap(client)
  server <- context(rep)
  local_reap(server)

  aio <- request(client, 8, send_mode = "raw", recv_mode = "double", timeout = 5000L)
  expect_equal(
    reply(
      server,
      function(x, add) x + add,
      recv_mode = "double",
      send_mode = "raw",
      timeout = 5000L,
      add = 2
    ),
    0L
  )
  expect_identical(call_aio(aio)$data, 10)

  aio <- request(client, "boom", timeout = 5000L)
  messages <- capture.output(
    result <- reply(server, function(x) stop("boom"), timeout = 5000L),
    type = "message"
  )
  expect_equal(result, 0L)
  expect_match(messages, "boom", fixed = TRUE)
  expect_identical(call_aio(aio)$data, as.raw(0L))

  aio <- request(client, "null", timeout = 5000L)
  expect_equal(reply(server, function(x) NULL, timeout = 5000L), 0L)
  expect_null(call_aio(aio)$data)
})
