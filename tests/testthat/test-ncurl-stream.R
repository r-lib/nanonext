test_that("HTTP clients, sessions, and stream constructors handle responses and errors", {
  skip_if_no_tls()
  expect_type(ncurl("http://www.cam.ac.uk/"), "list")
  expect_type(res <- ncurl("http://www.cam.ac.uk/", follow = FALSE, response = TRUE), "list")
  if (res$status == 301L) {
    expect_true(length(res$headers) > 1L)
  }
  expect_type(ncurl("http://www.cam.ac.uk/", follow = TRUE), "list")
  expect_type(
    ncurl(
      "https://postman-echo.com/post",
      convert = FALSE,
      method = "POST",
      headers = c(`Content-Type` = "application/octet-stream"),
      data = as.raw(1L),
      response = c("Date", "Server"),
      timeout = 3000
    ),
    "list"
  )
  expect_s3_class(ncurl("http")$data, "errorValue")
  expect_s3_class(haio <- ncurl_aio("http://www.cam.ac.uk/", timeout = 3000L), "recvAio")
  expect_true(is_aio(haio))
  expect_type(call_aio(haio)$status, "integer")
  expect_s3_class(
    haio <- ncurl_aio(
      "https://www.cam.ac.uk/",
      convert = FALSE,
      response = "server",
      timeout = 3000L
    ),
    "ncurlAio"
  )
  expect_false(is.null(haio$status))
  if (call_aio(haio)$status == 200L) {
    expect_false(is.null(haio$headers))
  }
  expect_s3_class(
    put1 <- ncurl_aio(
      "https://postman-echo.com/put",
      method = "PUT",
      headers = list(`Content-Type` = "text/plain", Authorization = "Bearer token"),
      data = "test",
      response = TRUE,
      timeout = 3000L
    ),
    "ncurlAio"
  )
  expect_type(capture.output(print(put1)), "character")
  expect_type(call_aio_(put1)$status, "integer")
  if (put1$status == 200L) {
    expect_false(is.null(put1$headers))
  }
  if (put1$status == 200L) {
    expect_false(is.null(put1$data))
  }
  expect_null(stop_aio(put1))
  expect_false(stop_request(put1))
  expect_s3_class(haio <- ncurl_aio("https://i.i"), "ncurlAio")
  expect_s3_class(call_aio(haio)$data, "errorValue")
  expect_type(capture.output(print(haio$data)), "character")
  expect_s3_class(
    ncaio <- ncurl_aio("https://nanonext.r-lib.org/reference/figures/logo.png"),
    "ncurlAio"
  )
  if (suppressWarnings(call_aio(ncaio)$status == 200L)) {
    expect_type(ncaio$data, "raw")
  }
  expect_s3_class(ncurl_aio("http")$data, "errorValue")
  sess <- ncurl_session(
    "https://postman-echo.com/post",
    method = "POST",
    headers = c(`Content-Type` = "text/plain"),
    data = "test",
    response = c("date", "Server"),
    timeout = 3000L
  )
  if (is_ncurl_session(sess)) {
    sess_cleanup <- sess
    defer(suppressWarnings(try(close(sess_cleanup), silent = TRUE)), envir = environment())
  }
  expect_true(is_ncurl_session(sess) || is_error_value(sess))
  if (is_ncurl_session(sess)) {
    expect_equal(length(transact(sess)), 3L)
  }
  if (is_ncurl_session(sess)) {
    expect_equal(close(sess), 0L)
  }
  if (is_ncurl_session(sess)) {
    expect_equal(as.integer(suppressWarnings(close(sess))), 7L)
  }
  sess <- ncurl_session(
    "https://postman-echo.com/post",
    convert = FALSE,
    method = "POST",
    headers = c(`Content-Type` = "text/plain"),
    timeout = 3000
  )
  if (is_ncurl_session(sess)) {
    sess_cleanup2 <- sess
    defer(suppressWarnings(try(close(sess_cleanup2), silent = TRUE)), envir = environment())
  }
  expect_true(is_ncurl_session(sess) || is_error_value(sess))
  if (is_ncurl_session(sess)) {
    expect_equal(length(transact(sess)), 3L)
  }
  if (is_ncurl_session(sess)) {
    expect_equal(close(sess), 0L)
  }
  if (is_ncurl_session(sess)) {
    expect_equal(as.integer(transact(sess)$data), 7L)
  }
  sess_all <- ncurl_session("https://postman-echo.com/get", response = TRUE, timeout = 3000L)
  if (is_ncurl_session(sess_all)) {
    sess_all_cleanup <- sess_all
    defer(suppressWarnings(try(close(sess_all_cleanup), silent = TRUE)), envir = environment())
  }
  expect_true(is_ncurl_session(sess_all) || is_error_value(sess_all))
  if (is_ncurl_session(sess_all)) {
    trans_all <- transact(sess_all)
    expect_true(length(trans_all$headers) > 0L)
    expect_equal(close(sess_all), 0L)
  }
  expect_s3_class(suppressWarnings(ncurl_session("https://i")), "errorValue")
  expect_snapshot(error = TRUE, ncurl_aio("https://", tls = "wrong"))
  expect_snapshot(error = TRUE, ncurl("https://www.cam.ac.uk/", tls = "wrong"))
  expect_type(etls <- tls_config(), "externalptr")
  expect_snapshot(
    error = TRUE,
    stream(dial = "wss://127.0.0.1:5555", textframes = TRUE, tls = etls)
  )
  expect_snapshot(error = TRUE, stream(dial = "wss://127.0.0.1:5555"))
  expect_snapshot(error = TRUE, stream(dial = "wss://127.0.0.1:5555", tls = "wrong"))
  expect_snapshot(error = TRUE, stream(listen = "errorValue3", tls = "wrong"))
})
test_that("stream() errors for invalid and unsupported URLs", {
  expect_snapshot(error = TRUE, stream(dial = "errorValue3"))
  expect_snapshot(error = TRUE, stream(dial = "inproc://notsup"))
  expect_snapshot(error = TRUE, stream(listen = "errorValue3"))
  expect_snapshot(error = TRUE, stream(listen = "inproc://notsup"))
  expect_snapshot(error = TRUE, stream())
})
test_that("version, error, timing, URL, random, and status utilities retain their contracts", {
  expect_type(ver <- nng_version(), "character")
  expect_equal(length(ver), 2L)
  expect_equal(nng_error(5L), "5 | Timed out")
  expect_equal(nng_error(8), "8 | Try again")
  expect_equal(nng_error(0L), "0 | Hunky dory")
  expect_true(is_nul_byte(as.raw(0L)))
  expect_false(is_nul_byte(NULL))
  expect_false(is_error_value(1L))
  expect_type(mclock(), "double")
  expect_null(msleep(1L))
  expect_null(msleep(1))
  expect_null(msleep("a"))
  expect_null(msleep(-1L))
  expect_null(msleep(TRUE))
  expect_null(msleep(FALSE))
  expect_type(urlp <- parse_url("://"), "character")
  expect_equal(length(urlp), 7L)
  expect_true(all(nzchar(parse_url("wss://use:r@[::1]/path?q=1#name"))))
  expect_type(random(), "character")
  local_preserve_seed()
  set.seed(42L)
  seed <- .Random.seed
  expect_length(random(c(4L, 1024L), convert = FALSE), 4L)
  expect_identical(.Random.seed, seed)
  expect_equal(nchar(random(1)), 2L)
  expect_equal(nchar(random(1024)), 2048L)
  expect_equal(length(random(4L, convert = FALSE)), 4L)
  expect_snapshot(error = TRUE, random(1025))
  expect_snapshot(error = TRUE, random(0))
  expect_snapshot(error = TRUE, random(-1))
  expect_snapshot(error = TRUE, random("test"))
  expect_snapshot(error = TRUE, parse_url("tcp:/"))
  expect_identical(
    parse_url("wss://use:r@[::1]:444/path?q=1#name"),
    c(
      scheme = "wss",
      userinfo = "use:r",
      hostname = "::1",
      port = "444",
      path = "/path",
      query = "q=1",
      fragment = "name"
    )
  )
  expect_snapshot(error = TRUE, parse_url("WSS://host/"))
  expect_snapshot(error = TRUE, parse_url("unknown://host/"))
  expect_equal(unname(parse_url("://missing/scheme")["scheme"]), "http")
  expect_equal(unname(parse_url("://")["scheme"]), "http")
  expect_equal(unname(parse_url("t://host:1")["scheme"]), "tcp")
  expect_equal(unname(parse_url("tcp://")["port"]), "")
  expect_equal(unname(parse_url("tcp://host")["port"]), "")
  expect_equal(unname(parse_url("tcp://host:0")["port"]), "0")
  expect_equal(unname(parse_url("http://host/")["port"]), "80")
  expect_identical(status_code(200L), "200 | OK")
  expect_identical(status_code(418L), "418 | I'm a teapot")
  expect_identical(status_code(599L), "599 | Unknown HTTP Status")
  for (i in c(100:103, 200:208, 226, 300:308, 400:426, 428:431, 451, 500:511, 600)) {
    expect_type(status_code(i), "character")
  }
})
test_that("external echo WebSocket supports synchronous and asynchronous messaging", {
  s <- tryCatch(stream(dial = "wss://echo.websocket.org/", textframes = TRUE), error = function(e) {
    NULL
  })
  skip_if(!is_nano(s), "external echo WebSocket is unavailable")
  s_cleanup <- s
  defer(suppressWarnings(try(close(s_cleanup), silent = TRUE)), envir = environment())
  cv <- cv()
  expect_false(is.null(recv(s, block = 500L)))
  expect_snapshot(error = TRUE, opt(s, "ws:response-headers"))
  expect_snapshot(error = TRUE, opt(s, "ws:request-headers") <- "test\n")
  expect_type(send(s, c("message1", "test"), block = 500L), "integer")
  expect_false(is.null(recv(s, block = FALSE)))
  expect_type(send(s, "message2", block = FALSE), "integer")
  expect_false(is.null(suppressWarnings(recv(s, mode = 9L, block = 100))))
  expect_type(send(s, 2L, block = 500), "integer")
  expect_s3_class(sr <- recv_aio(s, mode = "integer", timeout = 500L), "recvAio")
  expect_false(is.null(suppressWarnings(call_aio(sr)[["data"]])))
  expect_null(stop_aio(sr))
  expect_s3_class(ss <- send_aio(s, "async", timeout = 500L), "sendAio")
  expect_type(ss[], "integer")
  expect_null(stop_aio(ss))
  expect_type(send(s, 12.56, mode = "raw", block = 500L), "integer")
  expect_s3_class(sr <- recv_aio(s, mode = "double", timeout = 500L, cv = cv), "recvAio")
  expect_false(is.null(suppressWarnings(call_aio_(sr)[["data"]])))
  expect_true(cv_value(cv) > 0L)
  expect_snapshot(error = TRUE, opt(s, "ws:request-headers"))
  expect_snapshot(error = TRUE, opt(s, "tcp-nodelay") <- FALSE)
  expect_snapshot(error = TRUE, opt(s, "none"))
  expect_snapshot(error = TRUE, `opt<-`(s, "none", list()))
  expect_type(capture.output(print(s)), "character")
  expect_type(close(s), "integer")
})
test_that("Aio and nano completion methods return matching field names", {
  expect_equal(nanonext:::.DollarNames.ncurlAio(NULL, "sta"), "status")
  expect_equal(nanonext:::.DollarNames.recvAio(NULL, "dat"), "data")
  expect_equal(nanonext:::.DollarNames.sendAio(NULL, "r"), "result")
  expect_identical(nanonext:::.DollarNames.recvAio(NULL, "x"), character())
  expect_identical(nanonext:::.DollarNames.sendAio(NULL, "x"), character())
  expect_equal(length(nanonext:::.DollarNames.nano(NULL)), 0L)
})

test_that("local HTTP clients honor redirects, headers, binary bodies, and sessions", {
  skip_on_cran()
  skip_if_not_installed("later")
  payload <- as.raw(c(65L, 0L, 66L, 255L))
  target <- http_server(
    "http://127.0.0.1:0",
    handler_inline("/target", payload, content_type = "application/octet-stream")
  )
  local_server_test_close(target)
  expect_equal(target$start(), 0L)
  target_url <- paste0(target$url, "/target")
  source <- http_server(
    "http://127.0.0.1:0",
    list(
      handler_inline("/text", "hello", content_type = "text/plain"),
      handler_redirect("/redirect", target_url, status = 302L)
    )
  )
  local_server_test_close(source)
  expect_equal(source$start(), 0L)

  plain <- ncurl(
    paste0(source$url, "/text"),
    response = c("content-type", "missing"),
    timeout = 5000L
  )
  expect_identical(
    plain,
    list(
      status = 200L,
      headers = list(`content-type` = "text/plain", missing = NULL),
      data = "hello"
    )
  )

  redirect <- ncurl(paste0(source$url, "/redirect"), timeout = 5000L)
  expect_equal(redirect$status, 302L)
  expect_identical(redirect$headers, list(Location = target_url))
  followed <- ncurl(
    paste0(source$url, "/redirect"),
    convert = FALSE,
    follow = TRUE,
    response = "content-type",
    timeout = 5000L
  )
  expect_identical(
    followed,
    list(status = 200L, headers = list(`content-type` = "application/octet-stream"), data = payload)
  )

  session <- ncurl_session(paste0(source$url, "/text"), response = "content-type", timeout = 5000L)
  expect_s3_class(session, "ncurlSession")
  defer(suppressWarnings(try(close(session), silent = TRUE)))
  first <- transact(session)
  second <- transact(session)
  expect_identical(
    first,
    list(status = 200L, headers = list(`content-type` = "text/plain"), data = "hello")
  )
  expect_identical(second, first)
  expect_equal(close(session), 0L)
  closed <- transact(session)
  expect_equal(vapply(closed, as.integer, integer(1L)), c(status = 7L, headers = 7L, data = 7L))
  expect_equal(as.integer(suppressWarnings(close(session))), 7L)
})
