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
  skip_on_cran()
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

test_that("winpipe URLs parse with IPC semantics", {
  expect_identical(
    parse_url("winpipe://nanonext"),
    c(
      scheme = "winpipe",
      userinfo = "",
      hostname = "",
      port = "",
      path = "nanonext",
      query = "",
      fragment = ""
    )
  )
})

test_that("winpipe URLs alias IPC named pipes on Windows", {
  if (.Platform$OS.type != "windows") {
    sock <- socket("pair")
    local_reap(sock)
    expect_true(is_error_value(listen(sock, "winpipe://nanonext", fail = "none")))
    skip("named pipes are Windows only")
  }
  for (schemes in list(
    c("ipc", "ipc"),
    c("ipc", "winpipe"),
    c("winpipe", "ipc"),
    c("winpipe", "winpipe")
  )) {
    name <- sprintf("nanonext-pipe-%s", random(8))
    s1 <- socket("pair", listen = sprintf("%s://%s", schemes[1L], name))
    local_reap(s1)
    s2 <- socket("pair")
    local_reap(s2)
    expect_equal(dial(s2, sprintf("%s://%s", schemes[2L], name), autostart = NA), 0L)
    expect_identical(attr(s1$listener[[1L]], "url"), sprintf("%s://%s", schemes[1L], name))
    expect_identical(attr(s2$dialer[[1L]], "url"), sprintf("%s://%s", schemes[2L], name))
    expect_identical(opt(s1$listener[[1L]], "url"), sprintf("%s://%s", schemes[1L], name))
    expect_identical(opt(s2$dialer[[1L]], "url"), sprintf("%s://%s", schemes[2L], name))
    expect_equal(send(s1, schemes, block = 2000), 0L)
    expect_identical(recv(s2, block = 2000), schemes)
    expect_equal(send(s2, name, block = 2000), 0L)
    expect_identical(recv(s1, block = 2000), name)
  }
})
