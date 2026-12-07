local({
  test_env <- parent.env(environment())
  on.exit(
    if (Sys.info()[["sysname"]] == "Linux") {
      .Call(nanonext:::rnng_fini_priors)
      Sys.sleep(1L)
      .Call(nanonext:::rnng_fini)
    },
    add = TRUE
  )
  if (requireNamespace("later", quietly = TRUE)) {
    nanonext:::run_event_loop(100L)
  }
  rm(list = ls(envir = test_env), envir = test_env)
  gc()
})
