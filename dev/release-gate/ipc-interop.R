# Exchanges messages over ipc with a helper process running nanonext 1.x / NNG 1.
# Usage: Rscript ipc-interop.R OLD_LIB, where OLD_LIB contains nanonext 1.x

args <- commandArgs(TRUE)

if (identical(args[1L], "helper")) {
  library(nanonext, lib.loc = args[2L])
  stopifnot(startsWith(nng_version()[1L], "1."))
  s <- if (args[3L] == "listen") socket("pair", listen = args[4L]) else socket("pair", dial = args[4L])
  stopifnot(send(s, nng_version()[1L], mode = "raw", block = 20000L) == 0L)
  for (i in 1:2) {
    stopifnot(send(s, recv(s, mode = "raw", block = 20000L), mode = "raw", block = 20000L) == 0L)
  }
  recv(s, mode = "raw", block = 20000L)
  quit("no")
}

library(nanonext)
stopifnot(startsWith(nng_version()[1L], "2."))
self <- normalizePath(sub("^--file=", "", grep("^--file=", commandArgs(), value = TRUE)))
old_lib <- normalizePath(args[1L])
windows <- .Platform$OS.type == "windows"
rscript <- file.path(R.home("bin"), if (windows) "Rscript.exe" else "Rscript")

exchange <- function(scheme, role) {
  name <- if (windows) paste0("nanonext-interop-", random(8)) else tempfile("ipc")
  url <- paste0(scheme, "://", name)
  s <- if (role == "dial") socket("pair", listen = url) else socket("pair")
  on.exit(close(s))
  log <- tempfile()
  system2(
    rscript,
    shQuote(c(self, "helper", old_lib, role, paste0("ipc://", name))),
    wait = FALSE, stdout = log, stderr = log
  )
  if (role == "listen") dial(s, url = url)
  version <- recv(s, mode = "character", block = 20000L)
  if (is_error_value(version)) stop(url, ": ", nng_error(version), "\n", paste(readLines(log), collapse = "\n"))
  payload <- as.raw(seq_len(1e6) %% 256)
  for (x in list(charToRaw("small"), payload)) {
    stopifnot(send(s, x, mode = "raw", block = 20000L) == 0L)
    stopifnot(identical(recv(s, mode = "raw", block = 20000L), x))
  }
  send(s, raw(1L), mode = "raw", block = 20000L)
  msleep(200L)
  cat(sprintf("OK  NNG %s %s://  <->  NNG %s ipc:// (%s)\n", nng_version()[1L], scheme, version, role))
}

for (scheme in c("ipc", if (windows) "winpipe")) {
  for (role in c("listen", "dial")) exchange(scheme, role)
}
