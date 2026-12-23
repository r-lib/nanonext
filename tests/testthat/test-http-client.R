local_echo_server <- function(env = parent.frame()) {
  pidfile <- gsub("\\", "/", tempfile(), fixed = TRUE)
  urlfile <- gsub("\\", "/", tempfile(), fixed = TRUE)
  script <- tempfile(fileext = ".R")
  writeLines(
    sprintf(
      '
      library(nanonext)
      writeLines(as.character(Sys.getpid()), "%s")
      echo <- function(req) {
        test <- req$headers[["X-Test"]]
        body <- paste(req$method, req$uri, if (is.null(test)) "-" else test, rawToChar(req$body), sep = "|")
        list(status = 200L, body = body)
      }
      srv <- http_server(
        "http://127.0.0.1:0",
        list(
          handler("/echo", echo, method = "*", prefix = TRUE),
          handler("/slow", function(req) {
            Sys.sleep(1.5)
            list(status = 200L, body = "slow")
          }, method = "*")
        )
      )
      srv$start()
      writeLines(srv$url, "%s.tmp")
      file.rename("%s.tmp", "%s")
      end <- Sys.time() + 60
      while (Sys.time() < end) later::run_now(1)
      ',
      pidfile, urlfile, urlfile, urlfile
    ),
    script
  )
  Rscript <- file.path(R.home("bin"), if (.Platform$OS.type == "windows") "Rscript.exe" else "Rscript")
  system2(Rscript, script, wait = FALSE, stdout = FALSE, stderr = FALSE)
  defer(
    {
      if (file.exists(pidfile)) {
        pid <- suppressWarnings(as.integer(readLines(pidfile, warn = FALSE)))
        if (length(pid) == 1L && !is.na(pid)) try(tools::pskill(pid), silent = TRUE)
      }
      unlink(c(pidfile, urlfile, script))
    },
    env
  )
  for (i in seq_len(100L)) {
    if (file.exists(urlfile)) break
    Sys.sleep(0.1)
  }
  if (!file.exists(urlfile)) skip("child HTTP server unavailable")
  readLines(urlfile, warn = FALSE)
}

test_that("sessions reapply their request template and reconnect after failure", {
  skip_on_cran()
  skip_if_not_installed("later")
  url <- local_echo_server()
  sess <- ncurl_session(
    paste0(url, "/echo"),
    method = "PUT",
    headers = c(`X-Test` = "one"),
    data = "payload",
    timeout = 750L
  )
  expect_s3_class(sess, "ncurlSession")
  expect_identical(transact(sess)$data, "PUT|/echo|one|payload")
  expect_identical(transact(sess)$data, "PUT|/echo|one|payload")
  expect_identical(test_hook(5L, sess, list("/echo/two", NULL, NULL, NULL)), 0L)
  expect_identical(transact(sess)$data, "PUT|/echo/two|one|payload")
  expect_identical(test_hook(5L, sess, list(NULL, "PATCH", NULL, NULL)), 0L)
  expect_identical(transact(sess)$data, "PATCH|/echo/two|one|payload")
  expect_identical(test_hook(5L, sess, list(NULL, NULL, c(`X-Test` = "three"), NULL)), 0L)
  expect_identical(transact(sess)$data, "PATCH|/echo/two|three|payload")
  expect_identical(test_hook(5L, sess, list(NULL, NULL, NULL, "changed")), 0L)
  expect_identical(transact(sess)$data, "PATCH|/echo/two|three|changed")
  expect_identical(test_hook(5L, sess, list("/slow", NULL, NULL, NULL)), 0L)
  failed <- transact(sess)
  expect_equal(as.integer(failed$status), 5L)
  Sys.sleep(1.5)
  expect_identical(test_hook(5L, sess, list("/echo/again", "POST", NULL, NULL)), 0L)
  expect_identical(transact(sess)$data, "POST|/echo/again|three|changed")
  expect_identical(transact(sess)$data, "POST|/echo/again|three|changed")
  expect_equal(close(sess), 0L)
  expect_equal(as.integer(transact(sess)$status), 7L)
})

test_that("HTTP client hostnames and URL hostnames have separate length limits", {
  host <- function(n) strrep("a", n)
  expect_identical(test_hook(6L, paste0("http://", host(253L), "/")), 0L)
  expect_identical(test_hook(6L, paste0("http://", host(254L), "/")), 15L)
  expect_identical(test_hook(6L, "http:///"), 15L)
  expect_identical(unname(parse_url(paste0("http://", host(255L), "/"))["hostname"]), host(255L))
  expect_snapshot(error = TRUE, parse_url(paste0("http://", host(256L), "/")))
})

test_that("HTTP aio cancellation returns error 20 unless completion wins", {
  skip_on_cran()
  skip_if_not_installed("later")
  srv <- http_server(
    "http://127.0.0.1:0",
    handler("/", function(req) list(status = 200L, body = "done"))
  )
  local_server_test_close(srv)
  expect_equal(srv$start(), 0L)
  pending <- ncurl_aio(srv$url, timeout = 5000L)
  expect_true(unresolved(pending))
  expect_null(stop_aio(pending))
  expect_equal(as.integer(pending$status), 20L)
  expect_null(stop_aio(pending))
  expect_equal(as.integer(pending$status), 20L)
  run_event_loop(100L)
  done <- ncurl_aio(srv$url, timeout = 5000L)
  run_until(\() !unresolved(done))
  expect_equal(done$status, 200L)
  expect_null(stop_aio(done))
  expect_equal(done$status, 200L)
  expect_identical(done$data, "done")
  expect_equal(srv$close(), 0L)
})

test_that("HTTP aio cancellation between transaction stages does not hang", {
  skip_on_cran()
  skip_if_not_installed("later")
  srv <- http_server("http://127.0.0.1:0", handler("/", function(req) list(status = 200L)))
  local_server_test_close(srv)
  expect_equal(srv$start(), 0L)
  cancelled <- logical(5000L)
  for (i in seq_along(cancelled)) {
    aio <- ncurl_aio(srv$url, timeout = 5000L)
    for (j in seq_len(i %% 4000L)) NULL
    stop_aio(aio)
    cancelled[i] <- identical(as.integer(aio$status), 20L)
    if (i %% 100L == 0L) run_event_loop(0L)
  }
  expect_true(all(cancelled))
  expect_equal(srv$close(), 0L)
})

test_that("HTTP fixed-size fields truncate and stored headers follow NNG semantics", {
  skip_on_cran()
  skip_if_not_installed("later")
  got <- NULL
  srv <- http_server(
    "http://127.0.0.1:0",
    list(
      handler("/echo", function(req) {
        got <<- req
        list(
          status = 200L,
          headers = c(`Content-Type` = strrep("c", 130L), `X-Empty` = "", `X-Dup` = "a", `X-Dup` = "b"),
          body = req$method
        )
      }, method = "*"),
      handler(paste0("/", strrep("p", 1022L)), function(req) list(status = 200L, body = "1023")),
      handler(paste0("/", strrep("q", 1023L)), function(req) list(status = 200L, body = "1024"))
    )
  )
  local_server_test_close(srv)
  expect_equal(srv$start(), 0L)
  url <- srv$url
  get <- function(path, ...) {
    aio <- ncurl_aio(paste0(url, path), timeout = 5000L, ...)
    run_until(\() !unresolved(aio))
    aio
  }
  aio <- get("/echo", method = strrep("M", 31L))
  expect_equal(aio$status, 200L)
  expect_identical(got$method, strrep("M", 31L))
  aio <- get("/echo", method = strrep("M", 32L))
  expect_equal(aio$status, 200L)
  expect_identical(got$method, strrep("M", 31L))
  aio <- get("/echo", headers = c(Host = strrep("h", 300L)), response = TRUE)
  expect_equal(aio$status, 200L)
  expect_identical(names(got$headers)[1L], "Host")
  expect_identical(got$headers[["Host"]], strrep("h", 259L))
  expect_identical(aio$headers[["Content-Type"]], strrep("c", 127L))
  expect_identical(aio$headers[["X-Empty"]], "")
  expect_identical(aio$headers[["X-Dup"]], "b")
  expect_identical(get(paste0("/", strrep("p", 1022L)))$data, "1023")
  expect_equal(get(paste0("/", strrep("q", 1023L)))$status, 404L)
  expect_identical(get(paste0("/", strrep("q", 1022L)))$data, "1024")
  raw_request <- function(lines) {
    s <- stream(dial = paste0("tcp://", sub("^http://", "", url)), buffer = 8192L)
    local_server_test_close(s)
    send(s, paste0(paste(lines, collapse = "\r\n"), "\r\n\r\n"), block = 2000L)
    res <- character()
    repeat {
      ra <- recv_aio(s, mode = "character", timeout = 2000L)
      run_until(\() !unresolved(ra))
      if (!is.character(ra$data)) break
      res <- c(res, ra$data)
    }
    paste(res, collapse = "")
  }
  got <- NULL
  res <- raw_request(c(
    "GET /echo HTTP/1.1", "X-Dup: one", "Host: first", "X-Dup: two",
    "X-Empty:", "Host: second", "Connection: close"
  ))
  expect_match(res, "^HTTP/1.1 200 OK")
  expect_identical(
    got$headers,
    c(Host = "second", `X-Dup` = "one, two", `X-Empty` = "", Connection = "close")
  )
  got <- NULL
  res <- raw_request(c(
    "POST /echo HTTP/1.1", "Host: h", paste0("Content-Length: ", strrep("0", 30L), "5"),
    "Connection: close", "", "hello"
  ))
  expect_identical(got$headers[["Content-Length"]], strrep("0", 23L))
  expect_identical(got$body, raw(0L))
  expect_equal(srv$close(), 0L)
  expect_snapshot(
    error = TRUE,
    http_server(
      "http://127.0.0.1:0",
      list(
        handler(paste0("/", strrep("q", 1023L)), function(req) NULL),
        handler(paste0("/", strrep("q", 1023L), "z"), function(req) NULL)
      )
    )
  )
  expect_snapshot(
    error = TRUE,
    http_server(
      "http://127.0.0.1:0",
      list(
        handler("/m", function(req) NULL, method = strrep("M", 32L)),
        handler("/m", function(req) NULL, method = paste0(strrep("M", 31L), "N"))
      )
    )
  )
})

test_that("streaming responses survive partial writes and use default reasons", {
  skip_on_cran()
  skip_if_not_installed("later")
  seen <- NULL
  srv <- http_server(
    "http://127.0.0.1:0",
    list(
      handler_stream("/multi", on_request = function(conn, req) {
        seen <<- req
        conn$set_status(418L)
        conn$set_header("Content-Type", "text/plain")
        conn$set_header("X-Order", "first")
        conn$set_header("x-order", "second")
        conn$send("chunk1")
        conn$send("chunk2")
        conn$close()
      }, method = "POST")
    )
  )
  local_server_test_close(srv)
  expect_equal(srv$start(), 0L)
  test_hook(3L, 1L)
  defer(test_hook(3L, 0L))
  s <- stream(dial = paste0("tcp://", sub("^http://", "", srv$url)), buffer = 8192L)
  local_server_test_close(s)
  send(
    s,
    "POST /multi HTTP/1.1\r\nHost: h\r\nX-Dup: a\r\nX-Dup: b\r\nContent-Length: 4\r\nConnection: close\r\n\r\nbody",
    block = 2000L
  )
  res <- character()
  repeat {
    ra <- recv_aio(s, mode = "character", timeout = 2000L)
    run_until(\() !unresolved(ra))
    if (!is.character(ra$data)) break
    res <- c(res, ra$data)
  }
  res <- paste(res, collapse = "")
  expect_match(res, "^HTTP/1.1 418 I'm a teapot\r\n")
  expect_match(res, "Transfer-Encoding: chunked\r\n", fixed = TRUE)
  expect_match(res, "X-Order: second\r\n", fixed = TRUE)
  expect_false(grepl("first", res, fixed = TRUE))
  expect_match(res, "\r\n\r\n6\r\nchunk1\r\n6\r\nchunk2\r\n0\r\n\r\n$")
  expect_identical(seen$method, "POST")
  expect_identical(seen$uri, "/multi")
  expect_identical(seen$headers[["X-Dup"]], "a, b")
  expect_identical(rawToChar(seen$body), "body")
  expect_equal(srv$close(), 0L)
})

test_that("HTTPS timeouts apply while the TLS handshake is stalled", {
  skip_on_cran()
  skip_if_system_nng()
  skip_if_no_tls()
  port <- 20000L + sample.int(20000L, 1L)
  readyfile <- gsub("\\", "/", tempfile(), fixed = TRUE)
  script <- tempfile(fileext = ".R")
  writeLines(
    sprintf(
      'library(nanonext); writeLines("ready", "%s"); s <- stream(listen = "tcp://127.0.0.1:%d"); Sys.sleep(20)',
      readyfile, port
    ),
    script
  )
  Rscript <- file.path(R.home("bin"), if (.Platform$OS.type == "windows") "Rscript.exe" else "Rscript")
  system2(Rscript, script, wait = FALSE, stdout = FALSE, stderr = FALSE)
  defer(unlink(c(readyfile, script)))
  for (i in seq_len(100L)) {
    if (file.exists(readyfile)) break
    Sys.sleep(0.1)
  }
  if (!file.exists(readyfile)) skip("child TCP listener unavailable")
  Sys.sleep(0.5)
  cfg <- tls_config(client = write_cert(cn = "127.0.0.1")$client)
  elapsed <- system.time(
    res <- ncurl(sprintf("https://127.0.0.1:%d/", port), tls = cfg, timeout = 300L)
  )[["elapsed"]]
  if (identical(as.integer(res$status), 6L)) skip("child TCP listener not reachable")
  expect_equal(as.integer(res$status), 5L)
  expect_lt(elapsed, 5)
})

test_that("HTTPS requests can be stopped at any point", {
  skip_on_cran()
  skip_if_system_nng()
  skip_if_no_tls()
  skip_if_not_installed("later")
  # TLS 1.3 session tickets arrive after the handshake and carry no response
  tls <- tls_config(server = c(tls_pem("leaf.crt"), tls_pem("leaf.key")), version = "1.3")
  server <- http_server("https://127.0.0.1:0", handler("/", function(req) NULL), tls = tls)
  local_server_test_close(server)
  expect_equal(server$start(), 0L)
  client <- tls_config(client = c(tls_pem("root.crt"), ""), version = "1.3")
  for (i in seq_len(200L)) {
    requests <- lapply(1:4, function(x) ncurl_aio(server$url, tls = client, timeout = 5000L))
    msleep(i %% 10L)
    lapply(requests, stop_aio)
  }
  expect_false(any(vapply(requests, unresolved, NA)))
})

test_that("HTTPS connections are released when the client leaves first", {
  skip_on_cran()
  skip_on_os("windows")
  skip_if_system_nng()
  skip_if_no_tls()
  skip_if_not_installed("later")
  tls <- tls_config(server = c(tls_pem("leaf.crt"), tls_pem("leaf.key")))
  handled <- 0L
  server <- http_server(
    "https://127.0.0.1:0",
    handler("/", function(req) {
      handled <<- handled + 1L
      NULL
    }),
    tls = tls
  )
  local_server_test_close(server)
  expect_equal(server$start(), 0L)
  client <- tls_config(client = c(tls_pem("root.crt"), ""))
  open_files <- function() length(list.files("/dev/fd"))
  for (i in seq_len(40L)) {
    request <- ncurl_aio(server$url, tls = client, timeout = 5000L)
    msleep(20L)
    stop_aio(request)
  }
  msleep(200L)
  pending <- open_files()
  for (i in seq_len(100L)) {
    later::run_now(0.05)
    if (handled > 0L && open_files() <= pending - handled + 5L) break
  }
  expect_gt(handled, 20L)
  expect_lte(open_files(), pending - handled + 5L)
})
