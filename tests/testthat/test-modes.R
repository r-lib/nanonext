test_that("RNG advancement preserves external state after the test", {
  local_preserve_seed()
  rng_kind <- RNGkind()
  defer(do.call(RNGkind, as.list(rng_kind)))
  expect_null(write_stdout(""))
  expect_false(identical(get0(".Random.seed"), {
    .advance()
    .Random.seed
  }))
  expect_type(.Call(nanonext:::rnng_traverse_precious), "integer")
})
test_that("string receive mode handles text and embedded null bytes", {
  s_str <- socket("pair", listen = "inproc://string_mode_test")
  local_reap(s_str)
  s_str1 <- socket("pair", dial = "inproc://string_mode_test")
  local_reap(s_str1)
  expect_equal(as.integer(send(s_str, "string mode", mode = "raw", block = 100)), 0L)
  expect_s3_class(raio_str <- recv_aio(s_str1, mode = "string", timeout = 500), "recvAio")
  expect_equal(call_aio(raio_str)$data, "string mode")
  expect_equal(as.integer(send(s_str, as.raw(c(65, 0, 66)), mode = "raw", block = 100)), 0L)
  expect_s3_class(raio_str <- recv_aio(s_str1, mode = "string", timeout = 500), "recvAio")
  expect_type(suppressWarnings(call_aio(raio_str)$data), "raw")
  expect_equal(as.integer(close(s_str)), 0L)
  expect_equal(as.integer(close(s_str1)), 0L)
})
test_that("synchronous dialing completes before socket closure", {
  s_sync <- socket("rep", listen = "inproc://sync_dial_test")
  local_reap(s_sync)
  s_sync1 <- socket("req")
  local_reap(s_sync1)
  expect_equal(as.integer(dial(s_sync1, "inproc://sync_dial_test", autostart = NA)), 0L)
  expect_equal(as.integer(close(s_sync)), 0L)
  expect_equal(as.integer(close(s_sync1)), 0L)
})
test_that("raw and serialized messages round-trip intact across transports", {
  ipc_url <- if (.Platform$OS.type == "windows") {
    sprintf("winpipe://nanonext-msg-%s", random(8))
  } else {
    sprintf("ipc://%s", tempfile())
  }
  urls <- c(sprintf("inproc://%s", random(8)), ipc_url, "tcp://127.0.0.1:0")
  payloads <- list(
    raw(0L),
    as.raw(0:255),
    serialize(rnorm(1e4), NULL),
    as.raw(sample.int(256L, 5e6, replace = TRUE) - 1L)
  )
  objects <- list(NULL, list(a = 1:3, b = "x"), rnorm(1e5), as.list(seq_len(2e4)))
  for (url in urls) {
    s1 <- socket("pair", listen = url)
    local_reap(s1)
    s2 <- socket("pair", dial = attr(s1$listener[[1]], "url"))
    local_reap(s2)
    for (p in payloads) {
      expect_equal(send(s1, p, mode = "raw", block = 2000), 0L)
      expect_identical(recv(s2, mode = "raw", block = 2000), p)
      r <- recv_aio(s1, mode = "raw", timeout = 2000)
      expect_equal(call_aio(send_aio(s2, p, mode = "raw", timeout = 2000))$result, 0L)
      expect_identical(call_aio(r)$data, p)
    }
    for (o in objects) {
      expect_equal(send(s1, o, mode = "serial", block = 2000), 0L)
      expect_identical(recv(s2, mode = "serial", block = 2000), o)
      r <- recv_aio(s1, mode = "serial", timeout = 2000)
      expect_equal(call_aio(send_aio(s2, o, mode = "serial", timeout = 2000))$result, 0L)
      expect_identical(call_aio(r)$data, o)
    }
  }
})
test_that("ipc:// and winpipe:// share named pipes on Windows", {
  if (.Platform$OS.type != "windows") {
    sock <- socket("pair")
    local_reap(sock)
    expect_equal(listen(sock, "winpipe://nanonext", fail = "none"), 9L)
    skip("named pipes are Windows only")
  }
  for (schemes in list(c("ipc", "ipc"), c("ipc", "winpipe"), c("winpipe", "ipc"))) {
    name <- sprintf("nanonext-pipe-%s", random(8))
    s1 <- socket("pair", listen = sprintf("%s://%s", schemes[1L], name))
    local_reap(s1)
    s2 <- socket("pair")
    local_reap(s2)
    expect_equal(dial(s2, sprintf("%s://%s", schemes[2L], name), autostart = NA), 0L)
    expect_equal(send(s1, schemes, block = 2000), 0L)
    expect_identical(recv(s2, block = 2000), schemes)
    expect_equal(send(s2, name, block = 2000), 0L)
    expect_identical(recv(s1, block = 2000), name)
    expect_identical(opt(s1$listener[[1L]], "url"), sprintf("%s://%s", schemes[1L], name))
  }
})
test_that("unix:// uses UNIX domain sockets where the build supports them", {
  url <- sprintf("unix://%s", tempfile())
  s1 <- socket("pair")
  local_reap(s1)
  res <- listen(s1, url, fail = "none")
  if (.Platform$OS.type == "windows" && res == 9L) {
    skip("AF_UNIX unavailable")
  }
  expect_equal(res, 0L)
  s2 <- socket("pair")
  local_reap(s2)
  expect_equal(dial(s2, url, autostart = NA), 0L)
  expect_equal(send(s1, "unix", block = 2000), 0L)
  expect_identical(recv(s2, block = 2000), "unix")
})
test_that("serialized requests carry the context header and payload intact", {
  url <- sprintf("inproc://%s", random(8))
  rep <- socket("rep", listen = url)
  local_reap(rep)
  req <- socket("req", dial = url)
  local_reap(req)
  ctx <- context(req)
  big <- rnorm(5e5)
  aio <- request(ctx, big, send_mode = "serial", recv_mode = "serial", timeout = 2000)
  got <- recv(rep, mode = "serial", block = 2000)
  expect_identical(got, big)
  expect_equal(send(rep, got[1:10], mode = "serial", block = 2000), 0L)
  expect_identical(call_aio(aio)$data, big[1:10])
})
test_that("compact sequences serialize without materializing their length", {
  url <- sprintf("inproc://%s", random(8))
  s1 <- socket("pair", listen = url)
  local_reap(s1)
  s2 <- socket("pair", dial = url)
  local_reap(s2)
  x <- seq_len(2e9)
  expect_equal(send(s1, x, mode = "serial", block = 2000), 0L)
  y <- recv(s2, mode = "serial", block = 2000)
  expect_type(y, "integer")
  expect_identical(length(y), length(x))
  expect_identical(y[c(1, 2, 2e9)], x[c(1, 2, 2e9)])
})

test_that("non-blocking sends and receives complete when possible", {
  skip_if_system_nng()
  for (proto in c("pair", "poly", "bus")) {
    for (raw in c(FALSE, if (proto == "bus") TRUE)) {
      url <- sprintf("inproc://%s", random(8))
      a <- socket(proto, listen = url, raw = raw)
      local_reap(a)
      b <- socket(proto, dial = url, autostart = NA, raw = raw)
      local_reap(b)
      msleep(50L)
      expect_equal(recv(b, mode = "raw", block = FALSE), 8L, ignore_attr = TRUE)
      expect_equal(send(a, "default", mode = "raw"), 0L)
      expect_identical(recv(b, mode = "character", block = 5000L), "default")
      expect_equal(send(b, "nonblock", mode = "raw", block = FALSE), 0L)
      msleep(50L)
      expect_identical(recv(a, mode = "character", block = FALSE), "nonblock")
      expect_equal(call_aio(send_aio(a, "zero", mode = "raw", timeout = 0L))$result, 0L)
      msleep(50L)
      expect_identical(call_aio(recv_aio(b, mode = "character", timeout = 0L))$data, "zero")
    }
  }
})

test_that("non-blocking respondent replies complete on an idle pipe", {
  skip_if_system_nng()
  url <- sprintf("inproc://%s", random(8))
  surveyor <- socket("surveyor", listen = url)
  local_reap(surveyor)
  connected <- cv()
  pipe_notify(surveyor, connected, add = TRUE)
  respondent <- socket("respondent", dial = url, autostart = NA)
  local_reap(respondent)
  expect_true(until(connected, 5000L))
  expect_equal(send(surveyor, "question", block = 5000L), 0L)
  expect_identical(recv(respondent, block = 5000L), "question")
  reply <- send_aio(respondent, "answer", timeout = 0L)
  expect_equal(call_aio(reply)$result, 0L)
  expect_identical(recv(surveyor, block = 5000L), "answer")
})
