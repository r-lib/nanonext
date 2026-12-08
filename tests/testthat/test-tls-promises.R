test_that("invalid PEM inputs produce TLS configuration errors", {
  pem <- "-----BEGIN CERTIFICATE----- -----END CERTIFICATE-----"
  file <- tempfile()
  defer(unlink(file))
  cat(pem, file = file)
  expect_snapshot(tls_config(client = file), error = TRUE)
  expect_snapshot(tls_config(server = file), error = TRUE)
  expect_snapshot(tls_config(client = c(pem, pem)), error = TRUE)
  expect_snapshot(tls_config(server = c(pem, pem)), error = TRUE)
})
test_that("TLS certificates support network clients and local sockets", {
  local_close <- function(x, env = parent.frame()) {
    force(x)
    defer(suppressWarnings(try(close(x), silent = TRUE)), env)
  }
  expect_type(cert <- write_cert(cn = "127.0.0.1"), "list")
  expect_equal(length(cert), 2L)
  expect_type(cert[[1L]], "character")
  expect_identical(names(cert), c("server", "client"))
  expect_type(tls_config(auth = FALSE), "externalptr")
  expect_type(tls_config(auth = TRUE), "externalptr")
  expect_type(tls <- tls_config(client = cert$client), "externalptr")
  expect_s3_class(tls, "tlsConfig")
  expect_type(capture.output(print(tls)), "character")
  expect_s3_class(ncurl("https://www.cam.ac.uk/", tls = tls)$status, "errorValue")
  expect_s3_class(call_aio(ncurl_aio("https://www.cam.ac.uk/", tls = tls))$data, "errorValue")
  expect_snapshot(ncurl_session("https://www.cam.ac.uk/", tls = cert$client), error = TRUE)
  sess <- ncurl_session("https://www.cam.ac.uk/", tls = tls)
  if (is_ncurl_session(sess)) {
    local_close(sess)
  }
  expect_true(is_ncurl_session(sess) || is_error_value(sess))
  if (is_ncurl_session(sess)) {
    expect_s3_class(transact(sess)[["headers"]], "errorValue")
  }
  expect_type(
    s <- socket(listen = "tls+tcp://127.0.0.1:0", tls = tls_config(server = cert$server)),
    "externalptr"
  )
  local_reap(s)
  expect_true(parse_url(s$listener[[1]]$url)[["port"]] > 0L)
  expect_type(s1 <- socket(dial = s$listener[[1]]$url, tls = tls), "externalptr")
  local_reap(s1)
  expect_true(suppressWarnings(dial(s, url = "tls+tcp://.", tls = tls)) > 0)
  expect_true(suppressWarnings(listen(s, url = "tls+tcp://.", tls = tls)) > 0)
  expect_equal(as.integer(close(s1)), 0L)
  expect_equal(as.integer(close(s)), 0L)
  expect_type(s <- socket(listen = "tcp://127.0.0.1:0", autostart = FALSE), "externalptr")
  local_reap(s)
  expect_equal(parse_url(s$listener[[1]]$url)[["port"]], "0")
  expect_equal(as.integer(start(s$listener[[1]])), 0L)
  expect_true(parse_url(s$listener[[1]]$url)[["port"]] > 0L)
  expect_equal(as.integer(close(s)), 0L)
})
test_that("Aio objects integrate with promises", {
  skip_if_not_installed("promises")
  expect_s3_class(s <- socket(listen = "inproc://nanonext"), "nano")
  local_reap(s)
  expect_s3_class(s1 <- socket(dial = "inproc://nanonext"), "nano")
  local_reap(s1)
  expect_s3_class(r <- recv_aio(s, timeout = 500L), "recvAio")
  expect_true(promises::is.promise(promises::then(r, identity, identity)))
  expect_type(send(s1, "promises test\n", block = 500L), "integer")
  expect_s3_class(r2 <- recv_aio(s, timeout = 1L), "recvAio")
  expect_true(promises::is.promising(call_aio(r2)))
  expect_true(promises::is.promise(promises::then(r2, identity, identity)))
  expect_true(promises::is.promising(call_aio(r)))
  expect_type(send(s1, "promises test2\n", block = 500L), "integer")
  expect_true(promises::is.promise(promises::then(
    call_aio(recv_aio(s, timeout = 500L)),
    identity,
    identity
  )))
  expect_true(is_aio(n <- ncurl_aio("https://www.cam.ac.uk/", timeout = 3000L)))
  expect_true(promises::is.promise(promises::then(n, identity, identity)))
  expect_true(promises::is.promising(call_aio(n)))
  expect_true(promises::is.promise(promises::as.promise(call_aio(ncurl_aio(
    "https://www.cam.ac.uk/",
    timeout = 3000L
  )))))
  run_event_loop(1000)
  later::run_now()
  expect_equal(as.integer(close(s1)), 0L)
  expect_equal(as.integer(close(s)), 0L)
  run_event_loop(1000)
  later::run_now()
})
test_that("IP addresses are character values", {
  expect_type(ip_addr(), "character")
  expect_type(names(ip_addr()), "character")
})

test_that("recvAio promises fulfill, reject, resolve cached values, and cache promises", {
  skip_on_cran()
  skip_if_not_installed("later")
  skip_if_not_installed("promises")
  url <- sprintf("inproc://%s", basename(tempfile()))
  receiver <- socket("pair", listen = url)
  local_reap(receiver)
  sender <- socket("pair", dial = url)
  local_reap(sender)

  aio <- recv_aio(receiver, "character", timeout = 5000L)
  promise <- promises::as.promise(aio)
  expect_identical(promises::as.promise(aio), promise)
  fulfilled <- NULL
  rejected <- NULL
  promises::then(promise, function(value) fulfilled <<- value, function(error) {
    rejected <<- conditionMessage(error)
  })
  expect_equal(send(sender, "fulfilled", mode = "raw", block = 5000L), 0L)
  for (i in seq_len(10000L)) {
    if (!is.null(fulfilled) || !is.null(rejected)) {
      break
    }
    run_event_loop(1L)
  }
  expect_identical(fulfilled, "fulfilled")
  expect_null(rejected)

  aio <- recv_aio(receiver, "character", timeout = 5000L)
  expect_equal(send(sender, "already resolved", mode = "raw", block = 5000L), 0L)
  call_aio(aio)
  fulfilled <- NULL
  promises::then(promises::as.promise(aio), function(value) fulfilled <<- value)
  for (i in seq_len(10000L)) {
    if (!is.null(fulfilled)) {
      break
    }
    run_event_loop(1L)
  }
  expect_identical(fulfilled, "already resolved")

  aio <- recv_aio(receiver, timeout = 10L)
  fulfilled <- NULL
  promises::then(promises::as.promise(aio), function(value) fulfilled <<- value, function(error) {
    rejected <<- conditionMessage(error)
  })
  for (i in seq_len(10000L)) {
    if (!is.null(fulfilled) || !is.null(rejected)) {
      break
    }
    run_event_loop(1L)
  }
  expect_null(fulfilled)
  expect_identical(rejected, "5 | Timed out")
})

test_that("ncurlAio promises resolve response lists and reject transport errors", {
  skip_on_cran()
  skip_if_not_installed("later")
  skip_if_not_installed("promises")
  server <- http_server(
    "http://127.0.0.1:0",
    handler_inline("/ok", "static body", content_type = "text/plain")
  )
  defer(suppressWarnings(try(server$close(), silent = TRUE)))
  expect_equal(server$start(), 0L)
  aio <- ncurl_aio(paste0(server$url, "/ok"), response = "content-type", timeout = 5000L)
  promise <- promises::as.promise(aio)
  expect_identical(promises::as.promise(aio), promise)
  fulfilled <- NULL
  rejected <- NULL
  promises::then(promise, function(value) fulfilled <<- value, function(error) {
    rejected <<- conditionMessage(error)
  })
  for (i in seq_len(10000L)) {
    if (!is.null(fulfilled) || !is.null(rejected)) {
      break
    }
    run_event_loop(1L)
  }
  expect_null(rejected)
  expect_identical(names(fulfilled), c("status", "headers", "data"))
  expect_equal(fulfilled$status, 200L)
  expect_identical(fulfilled$headers, list(`content-type` = "text/plain"))
  expect_identical(fulfilled$data, "static body")

  aio <- ncurl_aio("http")
  fulfilled <- NULL
  promises::then(promises::as.promise(aio), function(value) fulfilled <<- value, function(error) {
    rejected <<- conditionMessage(error)
  })
  for (i in seq_len(10000L)) {
    if (!is.null(fulfilled) || !is.null(rejected)) {
      break
    }
    run_event_loop(1L)
  }
  expect_null(fulfilled)
  expect_match(rejected, "Invalid argument", fixed = TRUE)
})
