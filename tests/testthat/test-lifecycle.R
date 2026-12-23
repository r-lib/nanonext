test_that("initialization references pair on the external-configuration path", {
  lib <- function(mode) .Call(nanonext:::rnng_test_hook, 4L, mode, NULL)
  fields <- c("state", "own_config", "holds_ref", "result", "probe_config", "probe_held", "probe_after")
  acquired <- setNames(lib(1L), fields)
  expect_identical(acquired[["state"]], 1L)
  expect_identical(acquired[["own_config"]], 1L)
  expect_identical(acquired[["holds_ref"]], 1L)
  expect_identical(acquired[["result"]], 0L)
  expect_identical(acquired[["probe_config"]], 0L)
  expect_identical(acquired[["probe_held"]], 1L)
  expect_identical(acquired[["probe_after"]], 0L)
  unwound <- setNames(lib(2L), fields)
  expect_identical(unwound[["result"]], 2L)
  expect_identical(unwound[["probe_held"]], 0L)
  expect_identical(unwound[["probe_after"]], 0L)
  expect_identical(setNames(lib(1L), fields), acquired)
})

test_that("live objects of every class survive explicit finalization and GC", {
  skip_on_cran()
  skip_if(Sys.info()[["sysname"]] != "Linux", "explicit finalization is supported on Linux only")
  skip_if_not_installed("later")
  script <- tempfile(fileext = ".R")
  defer(unlink(script))
  writeLines(
    c(
      "library(nanonext)",
      "url <- sprintf('inproc://%s', random(8))",
      "rep <- socket('rep', listen = url)",
      "req <- socket('req', dial = url)",
      "ctx <- context(req)",
      "pending <- recv_aio(rep, timeout = 60000L)",
      "sent <- send_aio(socket('pair'), 'x', timeout = 60000L)",
      "q <- request(context(req), 'question', timeout = 60000L)",
      "cv <- cv()",
      "pipe_notify(rep, cv, add = TRUE, remove = TRUE)",
      "mon <- monitor(rep, cv)",
      "d1 <- socket('pair', raw = TRUE, listen = sprintf('inproc://%s', random(8)))",
      "d2 <- socket('pair', raw = TRUE, listen = sprintf('inproc://%s', random(8)))",
      "dev <- device_aio(d1, d2)",
      "tcp <- socket('pair', listen = 'tcp://127.0.0.1:0')",
      "lis <- tcp$listener[[1L]]",
      "dia <- dial(tcp, url = opt(lis, 'url'), autostart = FALSE)",
      "st <- stream(dial = opt(lis, 'url'))",
      if (has_tls()) "tls <- tls_config(client = write_cert(cn = '127.0.0.1')$client)",
      "srv <- http_server('http://127.0.0.1:0', list(handler('/', function(req) NULL), handler_ws('/ws', function(ws, data) NULL)))",
      "srv$start()",
      "h <- ncurl_aio(srv$url, timeout = 60000L)",
      "sess <- ncurl_session(srv$url, timeout = 100L)",
      # nng_fini() does not tolerate connections still being accepted
      "msleep(500L)",
      "invisible(.Call(nanonext:::rnng_fini_priors))",
      "invisible(.Call(nanonext:::rnng_fini_priors))",
      "invisible(.Call(nanonext:::rnng_fini))",
      "invisible(.Call(nanonext:::rnng_fini))",
      "rm(list = ls())",
      "invisible(gc())",
      "invisible(gc())",
      "cat('finalized\\n')"
    ),
    script
  )
  out <- suppressWarnings(
    system2(file.path(R.home("bin"), "Rscript"), script, stdout = TRUE, stderr = TRUE)
  )
  expect_identical(attr(out, "status"), NULL)
  expect_identical(out[length(out)], "finalized")
})
