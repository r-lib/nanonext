local_websocket_test_close <- function(x, env = parent.frame()) {
  force(x)
  defer(suppressWarnings(try(close(x), silent = TRUE)), env)
}
local_websocket_conn_close <- function(x, env = parent.frame()) {
  force(x)
  defer(suppressWarnings(try(x$close(), silent = TRUE)), env)
}
test_that("WebSocket handlers exchange messages and expose request metadata", {
  skip_on_cran()
  skip_if_not_installed("later")
  msgs <- list()
  ws_conn <- NULL
  ws_req <- NULL
  expect_s3_class(
    srv <- http_server(
      url = "http://127.0.0.1:0",
      handlers = list(
        handler("/", function(req) list(status = 200L, body = "index")),
        handler_ws(
          "/ws",
          on_message = function(ws, data) {
            msgs <<- c(msgs, list(data))
            ws$send(data)
          },
          on_open = function(ws, req) {
            ws_conn <<- ws
            ws_req <<- req
            msgs <<- c(msgs, list("open"))
          },
          on_close = function(ws) {
            msgs <<- c(msgs, list("close"))
          },
          textframes = TRUE
        ),
        handler_ws("/ws-reject", function(ws, data) ws$send(data), on_open = function(ws, req) {
          ws$close()
        })
      )
    ),
    "nanoServer"
  )
  local_websocket_test_close(srv)
  expect_equal(srv$start(), 0L)
  base_url <- srv$url
  ws_url <- sub("^http", "ws", base_url)
  Sys.sleep(0.1)
  aio <- ncurl_aio(paste0(base_url, "/"), timeout = 2000)
  while (unresolved(aio)) {
    run_event_loop(1000)
  }
  expect_equal(aio$status, 200L)
  expect_equal(aio$data, "index")
  ws <- tryCatch(stream(dial = paste0(ws_url, "/ws"), textframes = TRUE), error = identity)
  connected <- is_nano(ws)
  if (connected) {
    local_websocket_test_close(ws)
    while (is.null(ws_conn)) {
      run_event_loop(1000)
    }
    local_websocket_conn_close(ws_conn)
    expect_s3_class(ws_conn, "nanoWsConn")
    expect_type(capture.output(print(ws_conn)), "character")
    expect_type(ws_conn$id, "integer")
    expect_type(ws_conn$send, "closure")
    expect_type(ws_conn$close, "closure")
    expect_null(ws_conn$nonexistent)
    expect_type(ws_req, "list")
    expect_equal(ws_req$uri, "/ws")
    expect_type(ws_req$headers, "character")
    expect_false(is.null(names(ws_req$headers)))
    expect_equal(send(ws, "hello", block = 500), 0L)
    while (length(msgs) < 2L) {
      run_event_loop(1000)
    }
    reply <- recv(ws, block = 500, mode = "character")
    expect_equal(reply, "hello")
    expect_equal(ws_conn$send(charToRaw("raw-from-server")), 0L)
    raw_reply <- recv(ws, block = 500, mode = "raw")
    expect_type(raw_reply, "raw")
    expect_snapshot(error = TRUE, ws_conn$send(123L))
    expect_snapshot(error = TRUE, ws_conn$send(list(a = 1)))
    expect_equal(close(ws), 0L)
    while (length(msgs) < 3L) {
      run_event_loop(1000)
    }
    expect_equal(msgs[[1]], "open")
    expect_equal(msgs[[2]], "hello")
    expect_equal(as.integer(ws_conn$close()), 7L)
    expect_equal(as.integer(ws_conn$send("after close")), 7L)
    expect_equal(as.integer(ws_conn$send(charToRaw("raw after close"))), 7L)
  }
  ws_reject <- tryCatch(stream(dial = paste0(ws_url, "/ws-reject")), error = identity)
  if (is_nano(ws_reject)) {
    local_websocket_test_close(ws_reject)
    run_event_loop(1000)
    close(ws_reject)
  }
  ws_req <- NULL
  ws_h <- tryCatch(
    stream(
      dial = paste0(ws_url, "/ws"),
      textframes = TRUE,
      headers = c(Authorization = "Bearer testtoken", `X-Custom` = "value1")
    ),
    error = identity
  )
  if (is_nano(ws_h)) {
    local_websocket_test_close(ws_h)
    while (is.null(ws_req)) {
      run_event_loop(1000)
    }
    expect_equal(ws_req$headers[["Authorization"]], "Bearer testtoken")
    expect_equal(ws_req$headers[["X-Custom"]], "value1")
    n_msgs <- length(msgs)
    close(ws_h)
    while (length(msgs) == n_msgs) {
      run_event_loop(1000)
    }
  }
  expect_equal(srv$close(), 0L)
  if (!connected) {
    skip("WebSocket connection unavailable")
  }
})
test_that("WebSocket handler paths are validated", {
  skip_on_cran()
  skip_if_not_installed("later")
  expect_snapshot(
    error = TRUE,
    http_server(
      url = "http://127.0.0.1:0",
      handlers = list(handler_ws(paste0("/", strrep("x", 8180)), function(ws, data) ws$send(data)))
    )
  )
})
test_that("an unreferenced started server is garbage collected", {
  skip_on_cran()
  skip_if_not_installed("later")
  gc_srv <- http_server(
    url = "http://127.0.0.1:0",
    handlers = list(handler("/gc", function(req) list(status = 200L, body = "gc test")))
  )
  expect_equal(gc_srv$start(), 0L)
  Sys.sleep(0.1)
  rm(gc_srv)
  Sys.sleep(0.1)
  invisible(gc())
})
test_that("secure WebSocket handlers exchange messages", {
  skip_if_no_tls()
  skip_on_cran()
  skip_if_not_installed("later")
  wss_cert <- write_cert(cn = "127.0.0.1")
  wss_tls_server <- tls_config(server = wss_cert$server)
  wss_tls_client <- tls_config(client = wss_cert$client)
  wss_msgs <- list()
  expect_s3_class(
    wss_srv <- http_server(
      url = "https://127.0.0.1:0",
      handlers = list(
        handler("/secure", function(req) list(status = 200L, body = "secure")),
        handler_ws(
          "/wss",
          on_message = function(ws, data) {
            wss_msgs <<- c(wss_msgs, list(data))
            ws$send(paste0("wss:", data))
          },
          on_open = function(ws, req) {
            wss_msgs <<- c(wss_msgs, list("wss_open"))
          },
          on_close = function(ws) {
            wss_msgs <<- c(wss_msgs, list("wss_close"))
          },
          textframes = TRUE
        )
      ),
      tls = wss_tls_server
    ),
    "nanoServer"
  )
  local_websocket_test_close(wss_srv)
  expect_equal(wss_srv$start(), 0L)
  wss_base_url <- wss_srv$url
  wss_ws_url <- sub("^https", "wss", wss_base_url)
  Sys.sleep(1L)
  wss_aio <- ncurl_aio(paste0(wss_base_url, "/secure"), tls = wss_tls_client, timeout = 2000)
  while (unresolved(wss_aio)) {
    run_event_loop(1000)
  }
  if (wss_aio$status == 200L) {
    expect_equal(wss_aio$data, "secure")
  }
  wss_client <- tryCatch(
    stream(dial = paste0(wss_ws_url, "/wss"), tls = wss_tls_client, textframes = TRUE),
    error = identity
  )
  if (is_nano(wss_client)) {
    local_websocket_test_close(wss_client)
    while (length(wss_msgs) < 1L) {
      run_event_loop(1000)
    }
    expect_equal(send(wss_client, "secure_hello", block = 500), 0L)
    while (length(wss_msgs) < 2L) {
      run_event_loop(1000)
    }
    wss_reply <- recv(wss_client, block = 500, mode = "character")
    expect_equal(wss_reply, "wss:secure_hello")
    expect_equal(close(wss_client), 0L)
    run_event_loop(1000)
    expect_equal(wss_msgs[[1]], "wss_open")
    expect_equal(wss_msgs[[2]], "secure_hello")
  }
  expect_equal(wss_srv$close(), 0L)
})
test_that("server shutdown closes multiple WebSocket clients", {
  skip_on_cran()
  skip_if_not_installed("later")
  echo_msgs <- list()
  upper_msgs <- list()
  conn_ids <- c()
  ws_shutdown_closed <- 0L
  expect_s3_class(
    multi_ws_srv <- http_server(
      url = "http://127.0.0.1:0",
      handlers = list(
        handler_ws("/echo", function(ws, data) {
          echo_msgs <<- c(echo_msgs, list(data))
          ws$send(data)
        }),
        handler_ws(
          "/upper",
          function(ws, data) {
            upper_msgs <<- c(upper_msgs, list(data))
            ws$send(toupper(data))
          },
          on_open = function(ws, req) {
            conn_ids <<- c(conn_ids, ws$id)
          },
          on_close = function(ws) {
            ws_shutdown_closed <<- ws_shutdown_closed + 1L
          },
          textframes = TRUE
        )
      )
    ),
    "nanoServer"
  )
  local_websocket_test_close(multi_ws_srv)
  expect_equal(multi_ws_srv$start(), 0L)
  expect_equal(multi_ws_srv$start(), 0L)
  base_url <- multi_ws_srv$url
  ws_url <- sub("^http", "ws", base_url)
  Sys.sleep(0.1)
  ws_echo <- tryCatch(stream(dial = paste0(ws_url, "/echo")), error = identity)
  if (is_nano(ws_echo)) {
    local_websocket_test_close(ws_echo)
    run_event_loop(1000)
    expect_equal(send(ws_echo, charToRaw("binary_test"), block = 500), 0L)
    while (length(echo_msgs) < 1L) {
      run_event_loop(1000)
    }
    echo_reply <- recv(ws_echo, block = 500, mode = "raw")
    expect_equal(rawToChar(echo_reply), "binary_test")
    expect_equal(close(ws_echo), 0L)
    run_event_loop(1000)
  }
  ws_upper1 <- tryCatch(
    stream(dial = paste0(ws_url, "/upper"), textframes = TRUE),
    error = identity
  )
  if (is_nano(ws_upper1)) {
    local_websocket_test_close(ws_upper1)
  }
  ws_upper2 <- tryCatch(
    stream(dial = paste0(ws_url, "/upper"), textframes = TRUE),
    error = identity
  )
  if (is_nano(ws_upper2)) {
    local_websocket_test_close(ws_upper2)
  }
  if (is_nano(ws_upper1) && is_nano(ws_upper2)) {
    while (length(conn_ids) < 2L) {
      run_event_loop(1000)
    }
    expect_equal(length(conn_ids), 2L)
    expect_true(conn_ids[1] != conn_ids[2])
    expect_equal(send(ws_upper1, "hello", block = 500), 0L)
    expect_equal(send(ws_upper2, "world", block = 500), 0L)
    while (length(upper_msgs) < 2L) {
      run_event_loop(1000)
    }
    upper_reply1 <- recv(ws_upper1, block = 500, mode = "character")
    upper_reply2 <- recv(ws_upper2, block = 500, mode = "character")
    expect_equal(upper_reply1, "HELLO")
    expect_equal(upper_reply2, "WORLD")
    expect_equal(ws_shutdown_closed, 0L)
    expect_equal(multi_ws_srv$close(), 0L)
    while (ws_shutdown_closed < 2L) {
      run_event_loop(1000)
    }
    expect_equal(ws_shutdown_closed, 2L)
    close(ws_upper1)
    close(ws_upper2)
  } else {
    multi_ws_srv$close()
  }
  expect_snapshot(error = TRUE, multi_ws_srv$start())
})
test_that("WebSocket on_open receives the complete stored request headers", {
  skip_on_cran()
  skip_if_not_installed("later")
  ws_req <- NULL
  srv <- http_server(
    "http://127.0.0.1:0",
    handler_ws("/ws", function(ws, data) NULL, on_open = function(ws, req) ws_req <<- req)
  )
  local_websocket_test_close(srv)
  expect_equal(srv$start(), 0L)
  hostport <- sub("^http://", "", srv$url)
  s <- stream(dial = paste0("tcp://", hostport), buffer = 8192L)
  local_websocket_test_close(s)
  request <- c(
    "GET /ws HTTP/1.1", "Host: first", "Upgrade: websocket", "Connection: Upgrade",
    "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==", "Sec-WebSocket-Version: 13",
    "X-Dup: one", "X-Dup: two", "X-Empty:", paste("Host:", hostport)
  )
  expect_equal(send(s, paste0(paste(request, collapse = "\r\n"), "\r\n\r\n"), block = 2000L), 0L)
  run_until(\() !is.null(ws_req))
  expect_identical(ws_req$uri, "/ws")
  expect_identical(
    ws_req$headers,
    c(
      Host = hostport, Upgrade = "websocket", Connection = "Upgrade",
      `Sec-WebSocket-Key` = "dGhlIHNhbXBsZSBub25jZQ==", `Sec-WebSocket-Version` = "13",
      `X-Dup` = "one, two", `X-Empty` = ""
    )
  )
  expect_equal(srv$close(), 0L)
})
test_that("named header options apply to requests, responses and established streams", {
  skip_on_cran()
  skip_if_not_installed("later")
  requests <- list()
  srv <- http_server(
    "http://127.0.0.1:0",
    handler_ws("/ws", function(ws, data) NULL, on_open = function(ws, req) requests <<- c(requests, list(req)))
  )
  local_websocket_test_close(srv)
  expect_equal(srv$start(), 0L)
  url <- paste0(sub("^http", "ws", srv$url), "/ws")

  s <- stream(dial = url, headers = c(`X-Test` = "stream"))
  local_websocket_test_close(s)
  expect_identical(opt(s, "ws:header:upgrade"), "websocket")
  expect_error(opt(s, "ws:header:X-Test"), "Entry not found")
  expect_error(opt(s, "ws:response-headers"), "Not supported")
  run_until(\() length(requests) == 1L)
  expect_identical(requests[[1L]]$headers[["X-Test"]], "stream")

  sock <- socket("pair")
  local_reap(sock)
  expect_equal(listen(sock, "ws://127.0.0.1:0/sp", autostart = FALSE), 0L)
  lis <- sock$listener[[1L]]
  opt(lis, "ws:header:X-Test") <- "listener"
  expect_equal(start(lis), 0L)
  hostport <- sprintf("127.0.0.1:%d", opt(lis, "bound-port"))
  raw <- stream(dial = paste0("tcp://", hostport), buffer = 8192L)
  local_websocket_test_close(raw)
  request <- c(
    "GET /sp HTTP/1.1", paste("Host:", hostport), "Upgrade: websocket", "Connection: Upgrade",
    "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==", "Sec-WebSocket-Version: 13",
    "Sec-WebSocket-Protocol: pair.sp.nanomsg.org"
  )
  expect_equal(send(raw, paste0(paste(request, collapse = "\r\n"), "\r\n\r\n"), block = 2000L), 0L)
  response <- recv(raw, mode = "character", block = 2000L)
  expect_type(response, "character")
  expect_match(response, "\r\nX-Test: listener\r\n", fixed = TRUE)
  expect_equal(srv$close(), 0L)
})
