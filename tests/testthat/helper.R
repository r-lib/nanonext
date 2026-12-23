defer <- function(expr, envir = parent.frame(), priority = c("first", "last")) {
  priority <- match.arg(priority)
  thunk <- as.call(list(function() expr))
  do.call(base::on.exit, list(thunk, add = TRUE, after = priority == "last"), envir = envir)
}

local_preserve_seed <- function(envir = parent.frame()) {
  old_seed <- if (exists(".Random.seed", envir = .GlobalEnv, inherits = FALSE)) {
    get(".Random.seed", envir = .GlobalEnv)
  }
  defer(
    if (is.null(old_seed)) {
      if (exists(".Random.seed", envir = .GlobalEnv, inherits = FALSE)) {
        rm(list = ".Random.seed", envir = .GlobalEnv)
      }
    } else {
      assign(".Random.seed", old_seed, envir = .GlobalEnv)
    },
    envir = envir
  )
  invisible(old_seed)
}

test_hook <- function(what, x = NULL, y = NULL) .Call(nanonext:::rnng_test_hook, what, x, y)

skip_if_system_nng <- function() {
  skip_if_not(test_hook(8L), "Fix is in the bundled NNG only (tools/patch_nng.sh)")
}

local_reap <- function(x, env = parent.frame()) {
  force(x)
  defer(reap(x), env)
}

local_server_test_close <- function(x, env = parent.frame()) {
  force(x)
  defer(suppressWarnings(try(close(x), silent = TRUE)), env)
}

run_until <- function(condition) {
  for (i in seq_len(10000L)) {
    if (condition()) {
      break
    }
    run_event_loop(1L)
  }
}

snapshot_transform <- function(x) {
  path <- tempdir()
  x <- gsub(path, "<tempdir>", x, fixed = TRUE)
  x <- gsub(gsub("/", "\\\\", path, fixed = TRUE), "<tempdir>", x, fixed = TRUE)
  x <- gsub("\\", "/", x, fixed = TRUE)
  gsub("<tempdir>/file[[:xdigit:]]+", "<tempfile>", x)
}

has_tls <- function() nng_version()[2L] != "none (built without TLS)"

skip_if_no_tls <- function() skip_if_not(has_tls(), "Built without TLS")

# credentials in fixtures/tls, concatenated into a single PEM string
tls_pem <- function(...) {
  files <- test_path("fixtures", "tls", c(...))
  paste0(unlist(lapply(files, readLines)), "\n", collapse = "")
}

# whether a message crosses a TLS connection between the two configurations
tls_connects <- function(server, client, url = "tls+tcp://127.0.0.1:0", host = NULL) {
  listener <- socket("pair", listen = url, tls = server)
  on.exit(close(listener))
  dialer <- socket("pair")
  on.exit(close(dialer), add = TRUE)
  target <- listener$listener[[1L]]$url
  if (!is.null(host)) {
    target <- sub("//[^/]*:", sprintf("//%s:", host), target)
  }
  if (dial(dialer, url = target, tls = client, autostart = NA, fail = "none") != 0L) {
    return(FALSE)
  }
  send(dialer, "hello", mode = "raw", block = 5000L)
  identical(recv(listener, mode = "character", block = 5000L), "hello")
}
