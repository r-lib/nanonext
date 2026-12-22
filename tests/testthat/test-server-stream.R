test_that("streaming handlers support SSE, methods, prefixes, and multiple chunks", {
  skip_on_cran()
  skip_if_not_installed("later")
  local_close <- function(x, env = parent.frame()) {
    force(x)
    defer(try(close(x), silent = TRUE), env)
  }
  local_connection_close <- function(x, env = parent.frame()) {
    force(x)
    defer(try(x$close(), silent = TRUE), env)
  }
  stream_conn <- NULL
  stream_closed <- FALSE
  received_methods <- character()
  expect_s3_class(
    stream_srv <- http_server(
      url = "http://127.0.0.1:0",
      handlers = list(
        handler_stream(
          "/events",
          on_request = function(conn, req) {
            stream_conn <<- conn
            conn$set_status(200L)
            conn$set_header("Content-Type", "text/event-stream")
            conn$set_header("Cache-Control", "no-cache")
            conn$send(format_sse(data = "connected"))
          },
          on_close = function(conn) {
            stream_closed <<- TRUE
          }
        ),
        handler_stream("/stream", on_request = function(conn, req) {
          received_methods <<- c(received_methods, req$method)
          conn$set_header("Content-Type", "text/plain")
          conn$send(paste0("method:", req$method))
          conn$close()
        }),
        handler_stream(
          "/prefix-stream",
          on_request = function(conn, req) {
            conn$set_header("Content-Type", "text/plain")
            conn$send(paste0("prefix:", req$uri))
            conn$close()
          },
          prefix = TRUE
        ),
        handler_stream("/multi", on_request = function(conn, req) {
          conn$set_header("Content-Type", "text/plain")
          conn$send("chunk1")
          conn$send("chunk2")
          conn$send("chunk3")
          conn$close()
        })
      )
    ),
    "nanoServer"
  )
  local_close(stream_srv)
  expect_equal(stream_srv$start(), 0L)
  base_url <- stream_srv$url
  Sys.sleep(0.1)
  sse_client <- tryCatch(
    stream(dial = paste0("tcp://", sub("^http://", "", base_url), "/events")),
    error = identity
  )
  sse_available <- is_nano(sse_client)
  if (sse_available) {
    local_close(sse_client)
    http_req <- "GET /events HTTP/1.1\r\nHost: 127.0.0.1\r\nAccept: text/event-stream\r\n\r\n"
    expect_equal(send(sse_client, http_req, block = 500), 0L)
    while (is.null(stream_conn)) {
      run_event_loop(1000)
    }
    local_connection_close(stream_conn)
    expect_s3_class(stream_conn, "nanoStreamConn")
    expect_type(capture.output(print(stream_conn)), "character")
    expect_type(stream_conn$id, "integer")
    expect_type(stream_conn$send, "closure")
    expect_type(stream_conn$close, "closure")
    expect_type(stream_conn$set_status, "closure")
    expect_type(stream_conn$set_header, "closure")
    expect_null(stream_conn$nonexistent)
    expect_snapshot(stream_conn$set_status(201L), error = TRUE)
    expect_snapshot(stream_conn$set_header("X-Test", "value"), error = TRUE)
    expect_equal(stream_conn$send(format_sse(data = "update")), 0L)
    expect_equal(stream_conn$send(charToRaw("raw-chunk")), 0L)
    expect_snapshot(stream_conn$send(123L), error = TRUE)
    expect_snapshot(stream_conn$send(list()), error = TRUE)
    expect_equal(stream_conn$close(), 0L)
    while (!stream_closed) {
      run_event_loop(1000)
    }
    expect_true(stream_closed)
    expect_snapshot(stream_conn$send("after close"), error = TRUE)
    expect_s3_class(stream_conn$close(), "errorValue")
    close(sse_client)
  }
  get_aio <- ncurl_aio(paste0(base_url, "/stream"))
  while (unresolved(get_aio)) {
    run_event_loop(1000)
  }
  expect_equal(call_aio(get_aio)$status, 200L)
  post_aio <- ncurl_aio(paste0(base_url, "/stream"), method = "POST", data = "test")
  while (unresolved(post_aio)) {
    run_event_loop(1000)
  }
  expect_equal(call_aio(post_aio)$status, 200L)
  expect_true("GET" %in% received_methods)
  expect_true("POST" %in% received_methods)
  prefix_aio <- ncurl_aio(paste0(base_url, "/prefix-stream/sub/path"), timeout = 2000)
  while (unresolved(prefix_aio)) {
    run_event_loop(1000)
  }
  expect_equal(call_aio(prefix_aio)$status, 200L)
  multi_aio <- ncurl_aio(paste0(base_url, "/multi"), timeout = 2000)
  while (unresolved(multi_aio)) {
    run_event_loop(1000)
  }
  expect_equal(call_aio(multi_aio)$status, 200L)
  expect_equal(call_aio(multi_aio)$data, "chunk1chunk2chunk3")
  expect_equal(as.integer(stream_srv$close()), 0L)
  if (!sse_available) {
    skip("SSE stream is unavailable")
  }
})

test_that("server shutdown closes an active stream and runs on_close once", {
  skip_on_cran()
  skip_if_not_installed("later")
  connection <- NULL
  closed <- 0L
  server <- http_server(
    "http://127.0.0.1:0",
    handler_stream(
      "/stream",
      on_request = function(conn, req) {
        connection <<- conn
        conn$send("chunk")
      },
      on_close = function(conn) closed <<- closed + 1L
    )
  )
  local_server_test_close(server)
  expect_equal(server$start(), 0L)
  aio <- ncurl_aio(paste0(server$url, "/stream"), timeout = 5000L)
  run_until(\() !is.null(connection))
  expect_s3_class(connection, "nanoStreamConn")
  expect_identical(unresolved(aio), TRUE)
  expect_equal(server$close(), 0L)
  run_until(\() closed > 0L && !unresolved(aio))
  run_event_loop(100L)
  expect_identical(closed, 1L)
  expect_identical(unresolved(aio), FALSE)
  expect_s3_class(aio$data, "errorValue")
})

test_that("on_close runs for connections of a garbage collected server", {
  skip_on_cran()
  skip_if_not_installed("later")
  opened <- 0L
  closed <- character()
  start_server <- function() {
    server <- http_server(
      "http://127.0.0.1:0",
      list(
        handler_stream(
          "/stream",
          on_request = function(conn, req) opened <<- opened + 1L,
          on_close = function(conn) closed <<- c(closed, class(conn)[1L])
        ),
        handler_ws(
          "/ws",
          on_message = function(ws, data) NULL,
          on_open = function(ws, req) opened <<- opened + 1L,
          on_close = function(ws) closed <<- c(closed, class(ws)[1L])
        )
      )
    )
    server$start()
    server$url
  }
  url <- start_server()
  aio <- ncurl_aio(paste0(url, "/stream"), timeout = 5000L)
  ws <- stream(dial = paste0(sub("http", "ws", url), "/ws"))
  local_reap(ws)
  run_until(\() opened == 2L)
  # the first gc() runs the finalizer, the second frees the server's objects
  gc()
  gc()
  reuse <- lapply(seq_len(3e5L), function(i) c(i, i))
  run_until(\() length(closed) == 2L)
  expect_setequal(closed, c("nanoStreamConn", "nanoWsConn"))
})

test_that("SSE formatting handles empty, multiline, and metadata fields", {
  expect_identical(format_sse(""), "data: \n\n")
  expect_identical(
    format_sse("line 1\nline 2", event = "update", id = 2L, retry = "100"),
    "event: update\nid: 2\nretry: 100\ndata: line 1\ndata: line 2\n\n"
  )
})
