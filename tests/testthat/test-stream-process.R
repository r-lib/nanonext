local_stream_process_close <- function(x, env = parent.frame()) {
  force(x)
  defer(suppressWarnings(try(close(x), silent = TRUE)), env)
}
local_stream_process_unlink <- function(x, env = parent.frame()) {
  force(x)
  defer(unlink(x), env)
}
local_stream_process_kill <- function(pidfile, env = parent.frame()) {
  force(pidfile)
  defer(
    {
      if (file.exists(pidfile)) {
        pid <- tryCatch(as.integer(readLines(pidfile, n = 1L, warn = FALSE)), error = function(e) {
          NA_integer_
        })
        if (length(pid) == 1L && !is.na(pid)) {
          try(suppressWarnings(tools::pskill(pid)), silent = TRUE)
        }
      }
    },
    env
  )
}
test_that("child process echoes over TCP and accepts a secure stream", {
  skip_on_cran()
  cert <- if (has_tls()) write_cert(cn = "127.0.0.1")
  certfile <- tempfile()
  cat(cert$server, file = certfile, sep = "\n")
  certfile <- gsub("\\", "/", certfile, fixed = TRUE)
  local_stream_process_unlink(certfile)
  pidfile <- tempfile()
  pidfile <- gsub("\\", "/", pidfile, fixed = TRUE)
  local_stream_process_unlink(pidfile)
  stream_code <- sprintf(
    "\n    library(nanonext)\n    writeLines(as.character(Sys.getpid()), \"%s\")\n    s <- stream(listen = \"tcp://127.0.0.1:25555\")\n    msg <- recv(s, mode = \"character\", block = 2000)\n    send(s, paste0(\"reply:\", msg), block = 2000)\n    msg2 <- recv(s, mode = \"character\", block = 2000)\n    send(s, paste0(\"async:\", msg2), block = 2000)\n    Sys.sleep(0.1)\n    close(s)\n    tls <- tls_config(server = \"%s\")\n    s <- stream(listen = \"wss://127.0.0.1:25555/secure\", tls = tls, textframes = TRUE)\n    Sys.sleep(0.1)\n    close(s)\n  ",
    pidfile,
    certfile
  )
  script <- tempfile(fileext = ".R")
  writeLines(stream_code, script)
  local_stream_process_unlink(script)
  Rscript <- file.path(
    R.home("bin"),
    if (.Platform$OS.type == "windows") {
      "Rscript.exe"
    } else {
      "Rscript"
    }
  )
  system2(Rscript, script, wait = FALSE, stdout = FALSE, stderr = FALSE)
  local_stream_process_kill(pidfile)
  Sys.sleep(0.5)
  s <- tryCatch(stream(dial = "tcp://127.0.0.1:25555", buffer = 1024L), error = identity)
  if (is_nano(s)) {
    local_stream_process_close(s)
    expect_s3_class(s, "nanoStream")
    expect_equal(send(s, "test", block = 2000), 0L)
    expect_equal(recv(s, mode = "character"), "reply:test")
    expect_s3_class(sa <- send_aio(s, "async_test", timeout = 2000), "sendAio")
    expect_equal(call_aio(sa)$result, 0L)
    expect_s3_class(ra <- recv_aio(s, mode = "character", timeout = 2000), "recvAio")
    expect_equal(call_aio(ra)$data, "async:async_test")
    Sys.sleep(0.1)
    expect_equal(close(s), 0L)
    expect_equal(as.integer(close(s)), 7L)
    skip_if_no_tls()
    Sys.sleep(0.3)
    tls <- tls_config(client = cert$client)
    s <- tryCatch(
      stream(dial = "wss://127.0.0.1:25555/secure", tls = tls, textframes = TRUE),
      error = identity
    )
    if (is_nano(s)) {
      local_stream_process_close(s)
      expect_s3_class(s, "nanoStream")
      Sys.sleep(0.1)
      expect_equal(close(s), 0L)
      expect_equal(as.integer(close(s)), 7L)
    }
  }
})
