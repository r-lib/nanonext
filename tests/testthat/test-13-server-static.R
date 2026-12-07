test_that("static, directory, inline, and redirect handlers serve content safely", {
  skip_on_cran()
  skip_if_not_installed("later")
  local_close <- function(x, env = parent.frame()) {
    force(x)
    withr::defer(try(close(x), silent = TRUE), env)
  }
  local_unlink <- function(path, recursive = FALSE, env = parent.frame()) {
    force(path)
    force(recursive)
    withr::defer(unlink(path, recursive = recursive), env)
  }
  expect_true(inherits(
    suppressWarnings(handler_directory("/bad", "/nonexistent/directory")),
    "list"
  ))
  static_test_dir <- tempfile()
  dir.create(static_test_dir)
  local_unlink(static_test_dir, recursive = TRUE)
  writeLines("Hello from file", file.path(static_test_dir, "test.txt"))
  writeLines("<html><body>Index</body></html>", file.path(static_test_dir, "index.html"))
  secret_file <- tempfile()
  writeLines("top secret", secret_file)
  local_unlink(secret_file)
  expect_s3_class(
    static_srv <- http_server(
      url = "http://127.0.0.1:0",
      handlers = list(
        handler_file("/single.txt", file.path(static_test_dir, "test.txt")),
        handler_file("/tree-file", file.path(static_test_dir, "test.txt"), prefix = TRUE),
        handler_directory("/files", static_test_dir),
        handler_inline("/inline", "Inline content", content_type = "text/plain"),
        handler_inline("/tree-inline", "tree inline", content_type = "text/plain", prefix = TRUE),
        handler_inline("/binary", as.raw(c(137, 80, 78, 71))),
        handler_redirect("/r301", "/single.txt", status = 301L),
        handler_redirect("/r302", "/single.txt", status = 302L),
        handler_redirect("/r303", "/single.txt", status = 303L),
        handler_redirect("/r307", "/single.txt", status = 307L),
        handler_redirect("/r308", "/single.txt", status = 308L),
        handler_redirect("/tree-redir", "/single.txt", status = 302L, prefix = TRUE)
      )
    ),
    "nanoServer"
  )
  local_close(static_srv)
  expect_equal(static_srv$start(), 0L)
  base_url <- static_srv$url
  Sys.sleep(0.1)
  aio <- ncurl_aio(paste0(base_url, "/single.txt"), timeout = 2000)
  while (unresolved(aio)) {
    run_event_loop(1000)
  }
  expect_equal(aio$status, 200L)
  expect_equal(trimws(aio$data), "Hello from file")
  aio <- ncurl_aio(paste0(base_url, "/tree-file/extra"), timeout = 2000)
  while (unresolved(aio)) {
    run_event_loop(1000)
  }
  expect_equal(aio$status, 200L)
  aio <- ncurl_aio(paste0(base_url, "/files/test.txt"), timeout = 2000)
  while (unresolved(aio)) {
    run_event_loop(1000)
  }
  expect_equal(aio$status, 200L)
  aio <- ncurl_aio(paste0(base_url, "/inline"), timeout = 2000)
  while (unresolved(aio)) {
    run_event_loop(1000)
  }
  expect_equal(aio$status, 200L)
  expect_equal(aio$data, "Inline content")
  aio <- ncurl_aio(paste0(base_url, "/tree-inline/extra"), timeout = 2000)
  while (unresolved(aio)) {
    run_event_loop(1000)
  }
  expect_equal(aio$status, 200L)
  expect_equal(aio$data, "tree inline")
  aio <- ncurl_aio(paste0(base_url, "/binary"), timeout = 2000)
  while (unresolved(aio)) {
    run_event_loop(1000)
  }
  expect_equal(aio$status, 200L)
  for (code in c(301L, 302L, 303L, 307L, 308L)) {
    aio <- ncurl_aio(paste0(base_url, "/r", code), timeout = 2000)
    while (unresolved(aio)) {
      run_event_loop(1000)
    }
    expect_equal(aio$status, code)
  }
  aio <- ncurl_aio(paste0(base_url, "/tree-redir/extra"), timeout = 2000)
  while (unresolved(aio)) {
    run_event_loop(1000)
  }
  expect_equal(aio$status, 302L)
  raw_get <- function(target) {
    s <- stream(dial = paste0("tcp://", sub("^http://", "", base_url)), buffer = 4096L)
    local_close(s)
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
  secret_name <- basename(secret_file)
  resp <- raw_get(paste0("/files/../", secret_name))
  expect_true(grepl("^HTTP/1.1 404", resp))
  expect_false(grepl("top secret", resp, fixed = TRUE))
  resp <- raw_get(paste0("/files/%2e%2e/", secret_name))
  expect_true(grepl("^HTTP/1.1 404", resp))
  expect_false(grepl("top secret", resp, fixed = TRUE))
  expect_equal(as.integer(static_srv$close()), 0L)
  unlink(static_test_dir, recursive = TRUE)
  unlink(secret_file)
})
