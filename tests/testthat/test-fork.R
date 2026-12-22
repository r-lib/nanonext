test_that("objects are safely garbage collected in a forked process", {
  skip_on_cran()
  skip_on_os("windows")

  collect_in_fork <- function(create) {
    create()
    job <- parallel::mcparallel({
      gc()
      "collected"
    })
    parallel::mccollect(job)[[1L]]
  }
  url <- function() sprintf("inproc://%s", random(8))

  expect_equal(collect_in_fork(function() close(socket("pair", listen = url()))), "collected")
  expect_equal(collect_in_fork(function() context(socket("rep", listen = url()))), "collected")
  expect_equal(collect_in_fork(function() send_aio(socket("pair", listen = url()), "test", timeout = 100L)), "collected")
  expect_equal(collect_in_fork(function() cv() %~>% cv()), "collected")
})
