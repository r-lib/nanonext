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

local_reap <- function(x, env = parent.frame()) {
  force(x)
  defer(reap(x), env)
}

snapshot_transform <- function(x) {
  path <- tempdir()
  x <- gsub(path, "<tempdir>", x, fixed = TRUE)
  x <- gsub(gsub("/", "\\\\", path, fixed = TRUE), "<tempdir>", x, fixed = TRUE)
  x <- gsub("\\", "/", x, fixed = TRUE)
  gsub("<tempdir>/file[[:xdigit:]]+", "<tempfile>", x)
}
