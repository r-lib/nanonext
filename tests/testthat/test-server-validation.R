test_that("http_server() validates `tls`", {
  skip_if_no_tls()
  expect_snapshot(error = TRUE, http_server("http://127.0.0.1:29995", tls = "invalid"))
})
test_that("server constructors and connections validate their inputs", {
  fakeserver <- `class<-`("test", "nanoServer")
  expect_snapshot(error = TRUE, close(fakeserver))
  expect_type(suppressWarnings(handler_file("/bad", "/nonexistent/file.txt")), "list")
  expect_snapshot(error = TRUE, handler_redirect("/bad", "/good", status = 999L))
  fakestream_conn <- `class<-`("test", "nanoStreamConn")
  expect_type(capture.output(print(fakestream_conn)), "character")
})
test_that("HTTP server teardown uses a compatible reaper callback", {
  skip_if_not_installed("later")
  srv <- http_server(
    url = "http://127.0.0.1:0",
    handlers = handler("/", function(req) list(status = 200L, body = "OK"))
  )
  expect_equal(srv$start(), 0L)
  expect_equal(srv$close(), 0L)
})
test_that("SSE messages include the requested fields and line breaks", {
  expect_equal(format_sse("Hello"), "data: Hello\n\n")
  expect_equal(format_sse("Hello", event = "msg"), "event: msg\ndata: Hello\n\n")
  expect_equal(format_sse("Hello", id = "1"), "id: 1\ndata: Hello\n\n")
  expect_equal(format_sse("Hello", retry = 1000), "retry: 1000\ndata: Hello\n\n")
  expect_equal(format_sse("Line1\nLine2"), "data: Line1\ndata: Line2\n\n")
  expect_equal(
    format_sse("test", event = "e", id = "2", retry = 500),
    "event: e\nid: 2\nretry: 500\ndata: test\n\n"
  )
})
