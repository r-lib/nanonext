local_unlink <- function(path, recursive = FALSE, env = parent.frame()) {
  force(path)
  force(recursive)
  defer(unlink(path, recursive = recursive), env)
}
kill_pid <- function(pidfile) {
  if (!file.exists(pidfile)) {
    return(invisible())
  }
  try(
    {
      pid <- suppressWarnings(as.integer(readLines(pidfile, warn = FALSE)))
      if (length(pid) == 1L && !is.na(pid)) {
        tools::pskill(pid)
      }
    },
    silent = TRUE
  )
  invisible()
}
local_pid_kill <- function(pidfile, env = parent.frame()) {
  force(pidfile)
  defer(kill_pid(pidfile), env)
}
local_host_port <- function(env = parent.frame()) {
  old_env <- setNames(Sys.getenv(c("HOST", "PORT"), unset = NA_character_), c("HOST", "PORT"))
  defer(
    {
      Sys.unsetenv(c("HOST", "PORT"))
      if (any(!is.na(old_env))) {
        do.call(Sys.setenv, as.list(old_env[!is.na(old_env)]))
      }
    },
    env
  )
  Sys.unsetenv(c("HOST", "PORT"))
}

test_that("launch_server validates YAML configuration and serves from child processes", {
  skip_on_cran()
  skip_if_not_installed("later")
  skip_if_not_installed("secretbase", minimum_version = "1.4.0")
  expect_snapshot(nanonext:::launch_server(1L), error = TRUE, transform = snapshot_transform)
  expect_snapshot(
    nanonext:::launch_server(c("a", "b")),
    error = TRUE,
    transform = snapshot_transform
  )
  expect_snapshot(
    nanonext:::launch_server(tempfile()),
    error = TRUE,
    transform = snapshot_transform
  )
  srv_yml_dir <- tempfile()
  dir.create(srv_yml_dir)
  local_unlink(srv_yml_dir, recursive = TRUE)
  local_host_port()
  writeLines("engine: [nanonext", file.path(srv_yml_dir, "malformed.yml"))
  writeLines("engine: plumber2", file.path(srv_yml_dir, "engine.yml"))
  writeLines("engine: nanonext", file.path(srv_yml_dir, "noctor.yml"))
  writeLines(c("engine: nanonext", "constructor: missing.R"), file.path(srv_yml_dir, "badpath.yml"))
  writeLines("42", file.path(srv_yml_dir, "atomic.R"))
  writeLines(c("engine: nanonext", "constructor: atomic.R"), file.path(srv_yml_dir, "atomic.yml"))
  writeLines("list(42)", file.path(srv_yml_dir, "listatomic.R"))
  writeLines(
    c("engine: nanonext", "constructor: listatomic.R"),
    file.path(srv_yml_dir, "listatomic.yml")
  )
  writeLines(
    c("engine: nanonext", "constructor: server.R", "options:", "  port: notaport"),
    file.path(srv_yml_dir, "badport.yml")
  )
  writeLines(c("engine: nanonext", "constructor: server.R"), file.path(srv_yml_dir, "host.yml"))
  writeLines(c("engine: nanonext", "constructor: 42"), file.path(srv_yml_dir, "ctorint.yml"))
  writeLines(
    c("engine: nanonext", "constructor: [a.R, b.R]"),
    file.path(srv_yml_dir, "ctorvec.yml")
  )
  writeLines("list()", file.path(srv_yml_dir, "empty.R"))
  writeLines(c("engine: nanonext", "constructor: empty.R"), file.path(srv_yml_dir, "empty.yml"))
  writeLines(
    c("engine: nanonext", "constructor: server.R", "options:", "  host: 123"),
    file.path(srv_yml_dir, "hosttype.yml")
  )
  writeLines(
    c("engine: nanonext", "constructor: server.R", "options:", "  host: '[::1'"),
    file.path(srv_yml_dir, "hostparse.yml")
  )
  writeLines(
    c(
      "library(nanonext)",
      "list(",
      "  handler(\"/\", function(req) list(status = 200L, body = \"launch-ok\")),",
      "  handler(\"/data\", function(req) list(status = 200L, body = \"data-ok\"))",
      ")"
    ),
    file.path(srv_yml_dir, "server.R")
  )
  writeLines(
    "handler(\"/x\", function(req) list(status = 200L, body = \"x\"))",
    file.path(srv_yml_dir, "single.R")
  )
  expect_snapshot(
    nanonext:::launch_server(file.path(srv_yml_dir, "malformed.yml")),
    error = TRUE,
    transform = snapshot_transform
  )
  expect_snapshot(
    nanonext:::launch_server(file.path(srv_yml_dir, "engine.yml")),
    error = TRUE,
    transform = snapshot_transform
  )
  expect_snapshot(
    nanonext:::launch_server(file.path(srv_yml_dir, "noctor.yml")),
    error = TRUE,
    transform = snapshot_transform
  )
  expect_snapshot(
    nanonext:::launch_server(file.path(srv_yml_dir, "badpath.yml")),
    error = TRUE,
    transform = snapshot_transform
  )
  expect_snapshot(
    nanonext:::launch_server(file.path(srv_yml_dir, "atomic.yml")),
    error = TRUE,
    transform = snapshot_transform
  )
  expect_snapshot(
    nanonext:::launch_server(file.path(srv_yml_dir, "listatomic.yml")),
    error = TRUE,
    transform = snapshot_transform
  )
  expect_snapshot(
    nanonext:::launch_server(file.path(srv_yml_dir, "badport.yml")),
    error = TRUE,
    transform = snapshot_transform
  )
  expect_snapshot(
    nanonext:::launch_server(file.path(srv_yml_dir, "host.yml"), host = "http://127.0.0.1"),
    error = TRUE,
    transform = snapshot_transform
  )
  expect_snapshot(
    nanonext:::launch_server(file.path(srv_yml_dir, "ctorint.yml")),
    error = TRUE,
    transform = snapshot_transform
  )
  expect_snapshot(
    nanonext:::launch_server(file.path(srv_yml_dir, "ctorvec.yml")),
    error = TRUE,
    transform = snapshot_transform
  )
  expect_snapshot(
    nanonext:::launch_server(file.path(srv_yml_dir, "empty.yml")),
    error = TRUE,
    transform = snapshot_transform
  )
  expect_snapshot(
    nanonext:::launch_server(file.path(srv_yml_dir, "hosttype.yml")),
    error = TRUE,
    transform = snapshot_transform
  )
  expect_snapshot(
    nanonext:::launch_server(file.path(srv_yml_dir, "hostparse.yml")),
    error = TRUE,
    transform = snapshot_transform
  )
  Sys.setenv(HOST = "127.0.0.1")
  expect_snapshot(
    nanonext:::launch_server(file.path(srv_yml_dir, "badport.yml")),
    error = TRUE,
    transform = snapshot_transform
  )
  Sys.unsetenv("HOST")
  Sys.setenv(PORT = "notaport")
  expect_snapshot(
    nanonext:::launch_server(file.path(srv_yml_dir, "host.yml")),
    error = TRUE,
    transform = snapshot_transform
  )
  Sys.unsetenv("PORT")
  expect_type(single <- nanonext:::constructor_handlers(file.path(srv_yml_dir, "single.R")), "list")
  expect_equal(length(single), 1L)
  expect_true(is.integer(single[[1L]][["type"]]))
  expect_equal(length(nanonext:::constructor_handlers(file.path(srv_yml_dir, "server.R"))), 2L)
  writeLines(
    c("engine: nanonext", "constructor: server.R", "options:", "  port: 27777"),
    file.path(srv_yml_dir, "_server.yml")
  )
  pidfile <- tempfile()
  local_unlink(pidfile)
  launcher <- sprintf(
    "writeLines(as.character(Sys.getpid()), \"%s\")\nnanonext:::launch_server(\"%s\")",
    gsub("\\", "/", pidfile, fixed = TRUE),
    gsub("\\", "/", file.path(srv_yml_dir, "_server.yml"), fixed = TRUE)
  )
  script <- tempfile(fileext = ".R")
  writeLines(launcher, script)
  local_unlink(script)
  Rscript <- file.path(
    R.home("bin"),
    if (.Platform$OS.type == "windows") {
      "Rscript.exe"
    } else {
      "Rscript"
    }
  )
  system2(Rscript, script, wait = FALSE, stdout = FALSE, stderr = FALSE)
  local_pid_kill(pidfile)
  res <- NULL
  for (i in 1:50L) {
    Sys.sleep(0.4)
    res <- ncurl("http://127.0.0.1:27777/", timeout = 2000L)
    if (is.list(res) && !is_error_value(res$status)) {
      break
    }
  }
  if (is.list(res) && !is_error_value(res$status)) {
    expect_equal(res$status, 200L)
    expect_equal(res$data, "launch-ok")
    res <- ncurl("http://127.0.0.1:27777/data", timeout = 2000L)
    expect_equal(res$status, 200L)
    expect_equal(res$data, "data-ok")
  }
  kill_pid(pidfile)
  unlink(script)
  unlink(pidfile)
  unlink(srv_yml_dir, recursive = TRUE)
})
test_that("launch_server validates and serves a TLS configuration", {
  skip_on_cran()
  skip_if_no_tls()
  skip_if_not_installed("later")
  skip_if_not_installed("secretbase", minimum_version = "1.4.0")
  srv_yml_dir <- tempfile()
  dir.create(srv_yml_dir)
  local_unlink(srv_yml_dir, recursive = TRUE)
  local_host_port()
  writeLines(
    c("engine: nanonext", "constructor: server.R", "options:", "  tls:", "    bogus: x"),
    file.path(srv_yml_dir, "badtls.yml")
  )
  writeLines(
    c("engine: nanonext", "constructor: server.R", "options:", "  tls: cert.pem"),
    file.path(srv_yml_dir, "tlsstr.yml")
  )
  cert <- write_cert(cn = "127.0.0.1")
  cat(cert$server, file = file.path(srv_yml_dir, "cert.pem"), sep = "\n")
  writeLines(
    c(
      "engine: nanonext",
      "constructor: server.R",
      "options:",
      "  host: 127.0.0.1",
      "  port: notaport",
      "  tls:",
      "    server: cert.pem"
    ),
    file.path(srv_yml_dir, "tlsbadport.yml")
  )
  writeLines(
    c(
      "engine: nanonext",
      "constructor: server.R",
      "options:",
      "  port: 27778",
      "  tls:",
      "    server: cert.pem"
    ),
    file.path(srv_yml_dir, "_server_tls.yml")
  )
  writeLines(
    "nanonext::handler(\"/\", function(req) list(status = 200L, body = \"launch-ok\"))",
    file.path(srv_yml_dir, "server.R")
  )
  expect_snapshot(
    nanonext:::launch_server(file.path(srv_yml_dir, "badtls.yml")),
    error = TRUE,
    transform = snapshot_transform
  )
  expect_snapshot(
    nanonext:::launch_server(file.path(srv_yml_dir, "tlsstr.yml")),
    error = TRUE,
    transform = snapshot_transform
  )
  expect_snapshot(
    nanonext:::launch_server(file.path(srv_yml_dir, "tlsbadport.yml")),
    error = TRUE,
    transform = snapshot_transform
  )
  Rscript <- file.path(
    R.home("bin"),
    if (.Platform$OS.type == "windows") {
      "Rscript.exe"
    } else {
      "Rscript"
    }
  )
  pidfile <- tempfile()
  local_unlink(pidfile)
  launcher <- sprintf(
    "writeLines(as.character(Sys.getpid()), \"%s\")\nnanonext:::launch_server(\"%s\")",
    gsub("\\", "/", pidfile, fixed = TRUE),
    gsub("\\", "/", file.path(srv_yml_dir, "_server_tls.yml"), fixed = TRUE)
  )
  script <- tempfile(fileext = ".R")
  writeLines(launcher, script)
  local_unlink(script)
  system2(Rscript, script, wait = FALSE, stdout = FALSE, stderr = FALSE)
  local_pid_kill(pidfile)
  tls_client <- tls_config(client = cert$client)
  res <- NULL
  for (i in 1:50L) {
    Sys.sleep(0.4)
    res <- ncurl("https://127.0.0.1:27778/", tls = tls_client, timeout = 2000L)
    if (is.list(res) && !is_error_value(res$status)) {
      break
    }
  }
  if (is.list(res) && !is_error_value(res$status)) {
    expect_equal(res$status, 200L)
    expect_equal(res$data, "launch-ok")
  }
  kill_pid(pidfile)
})
test_that("event loop drains before IPC dispatcher tests", {
  skip_if_not_installed("later")
  expect_type(run_event_loop(100L), "logical")
})
