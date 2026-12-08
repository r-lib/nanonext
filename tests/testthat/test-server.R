local_server_test_close <- function(x, env = parent.frame()) {
  force(x)
  defer(suppressWarnings(try(close(x), silent = TRUE)), env)
}
test_that("HTTP handlers process requests and canonicalize request paths", {
  skip_on_cran()
  skip_if_not_installed("later")
  expect_snapshot(
    error = TRUE,
    http_server("http://127.0.0.1:0", handlers = list(list(type = 99L, path = "/")))
  )
  received_headers <- NULL
  expect_s3_class(
    srv <- http_server(
      url = "http://127.0.0.1:0",
      handlers = list(
        handler("/test", function(req) list(status = 200L, body = "OK")),
        handler("/api/data", function(req) {
          list(
            status = 200L,
            headers = c(`Content-Type` = "application/json"),
            body = "{\"value\":42}"
          )
        }),
        handler("/headers", function(req) {
          received_headers <<- req$headers
          list(status = 200L, body = paste(names(req$headers), collapse = ","))
        }),
        handler(
          "/echo-body",
          function(req) {
            list(status = 200L, body = req$body)
          },
          method = "POST"
        ),
        handler(
          "/patch",
          function(req) {
            list(status = 200L, body = paste0("patched:", rawToChar(req$body)))
          },
          method = "PATCH"
        ),
        handler("/error", function(req) stop(simpleError(""))),
        handler(
          "/api",
          function(req) list(status = 200L, body = paste("path:", req$uri)),
          prefix = TRUE
        ),
        handler("/any", function(req) list(status = 200L, body = req$method), method = "*"),
        handler("/put", function(req) list(status = 200L, body = "PUT OK"), method = "PUT"),
        handler(
          "/delete",
          function(req) list(status = 200L, body = "DELETE OK"),
          method = "DELETE"
        ),
        handler("/raw", function(req) list(status = 200L, body = charToRaw("raw response"))),
        handler("/default-status", function(req) list(body = "no status")),
        handler("/no-body", function(req) list(status = 204L))
      )
    ),
    "nanoServer"
  )
  local_server_test_close(srv)
  expect_type(capture.output(print(srv)), "character")
  expect_equal(srv$state, "not started")
  expect_equal(parse_url(srv$url)[["port"]], "0")
  expect_equal(srv$start(), 0L)
  expect_equal(srv$state, "started")
  expect_true(parse_url(srv$url)[["port"]] > 0L)
  base_url <- srv$url
  Sys.sleep(0.1)
  aio <- ncurl_aio(paste0(base_url, "/test"), timeout = 2000)
  while (unresolved(aio)) {
    run_event_loop(1000)
  }
  expect_equal(aio$status, 200L)
  expect_equal(aio$data, "OK")
  aio <- ncurl_aio(paste0(base_url, "/api/data"), timeout = 2000)
  while (unresolved(aio)) {
    run_event_loop(1000)
  }
  expect_equal(aio$status, 200L)
  expect_equal(aio$data, "{\"value\":42}")
  aio <- ncurl_aio(
    paste0(base_url, "/headers"),
    headers = c(`X-Custom-Header` = "test123", `X-Another-Header` = "value456"),
    timeout = 2000
  )
  while (unresolved(aio)) {
    run_event_loop(1000)
  }
  expect_equal(aio$status, 200L)
  expect_true("X-Custom-Header" %in% names(received_headers))
  expect_true("X-Another-Header" %in% names(received_headers))
  expect_equal(received_headers[["X-Custom-Header"]], "test123")
  expect_equal(received_headers[["X-Another-Header"]], "value456")
  received_headers <- NULL
  aio <- ncurl_aio(paste0(base_url, "/headers"), headers = list("ignored"), timeout = 2000)
  while (unresolved(aio)) {
    run_event_loop(1000)
  }
  expect_equal(sum(received_headers == "ignored"), 0L)
  aio <- ncurl_aio(paste0(base_url, "/error"), timeout = 2000)
  while (unresolved(aio)) {
    run_event_loop(1000)
  }
  expect_equal(aio$status, 500L)
  aio <- ncurl_aio(paste0(base_url, "/api/users/123"), timeout = 2000)
  while (unresolved(aio)) {
    run_event_loop(1000)
  }
  expect_equal(aio$status, 200L)
  expect_equal(aio$data, "path: /api/users/123")
  aio <- ncurl_aio(paste0(base_url, "/any"), timeout = 2000)
  while (unresolved(aio)) {
    run_event_loop(1000)
  }
  expect_equal(aio$status, 200L)
  expect_equal(aio$data, "GET")
  aio <- ncurl_aio(paste0(base_url, "/any"), method = "POST", timeout = 2000)
  while (unresolved(aio)) {
    run_event_loop(1000)
  }
  expect_equal(aio$status, 200L)
  expect_equal(aio$data, "POST")
  aio <- ncurl_aio(paste0(base_url, "/put"), method = "PUT", timeout = 2000)
  while (unresolved(aio)) {
    run_event_loop(1000)
  }
  expect_equal(aio$status, 200L)
  expect_equal(aio$data, "PUT OK")
  aio <- ncurl_aio(paste0(base_url, "/delete"), method = "DELETE", timeout = 2000)
  while (unresolved(aio)) {
    run_event_loop(1000)
  }
  expect_equal(aio$status, 200L)
  expect_equal(aio$data, "DELETE OK")
  aio <- ncurl_aio(paste0(base_url, "/raw"), timeout = 2000)
  while (unresolved(aio)) {
    run_event_loop(1000)
  }
  expect_equal(aio$status, 200L)
  expect_equal(aio$data, "raw response")
  aio <- ncurl_aio(paste0(base_url, "/default-status"), timeout = 2000)
  while (unresolved(aio)) {
    run_event_loop(1000)
  }
  expect_equal(aio$status, 200L)
  expect_equal(aio$data, "no status")
  aio <- ncurl_aio(paste0(base_url, "/no-body"), timeout = 2000)
  while (unresolved(aio)) {
    run_event_loop(1000)
  }
  expect_equal(aio$status, 204L)
  aio <- ncurl_aio(
    paste0(base_url, "/echo-body"),
    method = "POST",
    headers = c(`Content-Type` = "text/plain"),
    data = "post data",
    timeout = 2000
  )
  while (unresolved(aio)) {
    run_event_loop(1000)
  }
  expect_equal(aio$status, 200L)
  expect_equal(aio$data, "post data")
  aio <- ncurl_aio(
    paste0(base_url, "/patch"),
    method = "PATCH",
    headers = c(`Content-Type` = "text/plain"),
    data = "hello",
    timeout = 2000
  )
  while (unresolved(aio)) {
    run_event_loop(1000)
  }
  expect_equal(aio$status, 200L)
  expect_equal(aio$data, "patched:hello")
  aio <- ncurl_aio(paste0(base_url, "/nonexistent"), timeout = 2000)
  while (unresolved(aio)) {
    run_event_loop(1000)
  }
  expect_equal(aio$status, 404L)
  aio <- ncurl_aio(paste0(base_url, "/put"), timeout = 2000)
  while (unresolved(aio)) {
    run_event_loop(1000)
  }
  expect_equal(aio$status, 405L)
  raw_get <- function(target) {
    s <- stream(dial = paste0("tcp://", sub("^http://", "", base_url)), buffer = 4096L)
    local_server_test_close(s)
    send(
      s,
      paste0("GET ", target, " HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n"),
      block = 2000L
    )
    res <- character()
    repeat {
      ra <- recv_aio(s, mode = "character", timeout = 2000L)
      while (unresolved(ra)) {
        run_event_loop(1000)
      }
      chunk <- call_aio(ra)$data
      if (!is.character(chunk)) {
        break
      }
      res <- c(res, chunk)
    }
    close(s)
    paste(res, collapse = "")
  }
  expect_true(grepl("path: /api/canon", raw_get("/api/x/../canon"), fixed = TRUE))
  expect_true(grepl("path: /api/canon", raw_get("/api/x/%2e%2e/canon"), fixed = TRUE))
  expect_true(grepl("path: /api/canon", raw_get("/api//canon"), fixed = TRUE))
  expect_true(grepl("path: /api/x%2Fy", raw_get("/api/x%2fy"), fixed = TRUE))
  expect_true(grepl("^HTTP/1.1 404", raw_get("/../../outside.txt")))
  expect_equal(srv$close(), 0L)
})
test_that("a single HTTP handler serves requests", {
  skip_on_cran()
  skip_if_not_installed("later")
  expect_s3_class(
    srv <- http_server(
      url = "http://127.0.0.1:0",
      handlers = handler("/single", function(req) list(status = 200L, body = "single handler"))
    ),
    "nanoServer"
  )
  local_server_test_close(srv)
  expect_equal(srv$start(), 0L)
  Sys.sleep(0.1)
  aio <- ncurl_aio(paste0(srv$url, "/single"), timeout = 2000)
  while (unresolved(aio)) {
    run_event_loop(1000)
  }
  expect_equal(aio$status, 200L)
  expect_equal(aio$data, "single handler")
  expect_equal(srv$close(), 0L)
})

test_that("server shutdown cancels queued dynamic requests", {
  skip_on_cran()
  skip_if_not_installed("later")
  called <- 0L
  server <- http_server(
    "http://127.0.0.1:0",
    handler("/pending", function(req) {
      called <<- called + 1L
      list(status = 200L, body = "unexpected")
    })
  )
  defer(suppressWarnings(try(server$close(), silent = TRUE)))
  expect_equal(server$start(), 0L)
  aio <- ncurl_aio(paste0(server$url, "/pending"), timeout = 5000L)
  Sys.sleep(0.5)
  expect_equal(server$close(), 0L)
  for (i in seq_len(10000L)) {
    if (!unresolved(aio)) {
      break
    }
    run_event_loop(1L)
  }
  run_event_loop(100L)
  expect_identical(called, 0L)
  expect_identical(unresolved(aio), FALSE)
  expect_s3_class(aio$data, "errorValue")
})
