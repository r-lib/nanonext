local_reap <- function(x, env = parent.frame()) {
  force(x)
  withr::defer(reap(x), env)
}

snapshot_transform <- function(x) {
  path <- tempdir()
  x <- gsub(path, "<tempdir>", x, fixed = TRUE)
  x <- gsub(gsub("/", "\\\\", path, fixed = TRUE), "<tempdir>", x, fixed = TRUE)
  x <- gsub("\\", "/", x, fixed = TRUE)
  gsub("<tempdir>/file[[:xdigit:]]+", "<tempfile>", x)
}
