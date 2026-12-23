skip_if(has_tls(), "Built with TLS")

expect_no_tls <- function(expr) {
  expect_no_warning(expect_error(expr, "^nanonext was built without TLS support"))
}

secure_urls <- sprintf(
  "%s://127.0.0.1:5555",
  c("tls+tcp", "tls+tcp4", "tls+tcp6", "wss", "wss4", "wss6")
)
plain_url <- "tcp://127.0.0.1:0"

test_that("the error explains how to enable TLS", {
  message <- conditionMessage(expect_error(tls_config()))
  expect_match(message, "\nThe [^\n]+\\.\n|\nOpenSSL [0-9.]+ [^\n]+\\.\n")
  expect_match(message, "reinstall nanonext from source\\.$")
  expect_lt(nchar(message), 1000L)
})

test_that("TLS configurations and certificates are errors before arguments are evaluated", {
  expect_no_tls(tls_config())
  expect_no_tls(tls_config(client = stop("evaluated")))
  expect_no_tls(tls_config(server = "missing", pass = stop("evaluated")))
  expect_no_tls(tls_config(version = "invalid"))
  expect_no_tls(write_cert())
})

test_that("secure URLs and `tls` are errors for sockets", {
  for (url in secure_urls) {
    expect_no_tls(socket("pair", dial = url))
    expect_no_tls(socket("pair", listen = url))
    expect_no_tls(nano("pair", dial = url))
    expect_no_tls(nano("pair", listen = url))
  }
  expect_no_tls(socket("pair", dial = "tls://127.0.0.1:5555"))
  expect_no_tls(socket("pair", listen = secure_urls[1L], autostart = FALSE))
  expect_no_tls(socket("pair", dial = plain_url, listen = secure_urls[1L]))
  expect_no_tls(socket("pair", listen = plain_url, tls = "any"))
  expect_no_tls(nano("pair", listen = plain_url, tls = "any"))
  expect_no_tls(nano("invalid", listen = secure_urls[1L]))
})

test_that("secure URLs and `tls` are errors for dialers and listeners in every failure mode", {
  s <- socket("pair")
  local_reap(s)
  n <- nano("pair")
  defer(n$close())
  for (f in list(dial, listen)) {
    for (url in secure_urls) {
      expect_no_tls(f(s, url = url))
    }
    for (fail in list("warn", "error", "none", 1L, 2L, 3L)) {
      expect_no_tls(f(s, url = secure_urls[1L], fail = fail))
      expect_no_tls(f(s, url = plain_url, tls = "any", fail = fail))
    }
    expect_no_tls(f(s, url = secure_urls[1L], autostart = FALSE))
  }
  expect_no_tls(n$dial(secure_urls[1L]))
  expect_no_tls(n$listen(secure_urls[1L], autostart = FALSE))
  expect_null(s$dialer)
  expect_null(s$listener)
  expect_null(n$dialer)
  expect_null(n$listener)
})

test_that("secure URLs and `tls` are errors for HTTP clients", {
  for (f in list(ncurl, ncurl_aio, ncurl_session)) {
    expect_no_tls(f("https://127.0.0.1:5555/"))
    expect_no_tls(f("http://127.0.0.1:5555/", tls = "any"))
  }
})

test_that("only the active stream() endpoint can request TLS", {
  for (url in secure_urls) {
    expect_no_tls(stream(dial = url))
    expect_no_tls(stream(listen = url))
  }
  expect_no_tls(stream(dial = "tcp://127.0.0.1:5555", tls = "any"))
  expect_no_tls(stream(dial = secure_urls[1L], listen = "inproc://notsup"))
  expect_error(stream(dial = "inproc://notsup", listen = secure_urls[1L]), "Not supported")
})

test_that("secure URLs and `tls` are errors for servers before handlers are evaluated", {
  expect_no_tls(http_server("https://127.0.0.1:0", handlers = stop("evaluated")))
  expect_no_tls(http_server("wss://127.0.0.1:0", handlers = stop("evaluated")))
  expect_no_tls(http_server("http://127.0.0.1:0", handlers = stop("evaluated"), tls = "any"))
})

test_that("secure URLs and `tls` are errors for dispatchers", {
  disp_url <- sprintf("inproc://%s", random(8))
  expect_no_tls(.dispatcher_start(secure_urls[1L], disp_url, NULL, NULL, NULL, NULL))
  expect_no_tls(.dispatcher_start(plain_url, disp_url, "any", NULL, NULL, NULL))
})

test_that("launch_server() errors before evaluating the constructor", {
  skip_if_not_installed("later")
  skip_if_not_installed("secretbase", minimum_version = "1.4.0")
  dir <- tempfile()
  dir.create(dir)
  defer(unlink(dir, recursive = TRUE))
  settings <- file.path(dir, "_server.yml")
  writeLines("stop('evaluated')", file.path(dir, "server.R"))
  writeLines(
    c("engine: nanonext", "constructor: server.R", "options:", "  tls:", "    server: cert.pem"),
    settings
  )
  expect_no_tls(nanonext:::launch_server(settings))
})

test_that("ncurl() errors only when following a redirect to HTTPS", {
  skip_on_cran()
  skip_if_not_installed("later")
  location <- "https://127.0.0.1:5555/"
  server <- http_server(
    "http://127.0.0.1:0",
    list(
      handler_redirect("/secure", location),
      handler_redirect("/plain", "/target"),
      handler_inline("/target", "ok", content_type = "text/plain")
    )
  )
  local_server_test_close(server)
  expect_equal(server$start(), 0L)
  url <- paste0(server$url, "/secure")
  expect_no_tls(ncurl(url, follow = TRUE, timeout = 5000L))
  res <- ncurl(url, follow = FALSE, timeout = 5000L)
  expect_identical(res$status, 302L)
  expect_identical(res$headers, list(Location = location))
  aio <- call_aio(ncurl_aio(url, timeout = 5000L))
  expect_identical(aio$status, 302L)
  expect_identical(ncurl(paste0(server$url, "/target"), timeout = 5000L)$data, "ok")
})
