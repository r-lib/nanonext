leaf_server <- function(...) {
  tls_config(server = c(tls_pem("leaf.crt"), tls_pem("leaf.key")), ...)
}

chain_server <- function(...) {
  tls_config(server = c(tls_pem("leaf-inter.crt", "inter.crt"), tls_pem("leaf.key")), ...)
}

root_client <- function(crl = NULL, ca = "root.crt", ...) {
  tls_config(client = c(tls_pem(ca), if (is.null(crl)) "" else tls_pem(crl)), ...)
}

test_that("nng_version() reports the TLS engine", {
  version <- nng_version()
  expect_length(version, 2L)
  expect_match(version[1L], "^2\\.[0-9]+\\.[0-9]+")
  if (version[2L] != "none (built without TLS)") {
    expect_match(version[2L], "^OpenSSL (3\\.([5-9]|[1-9][0-9])|[4-9]\\.[0-9]+)\\.[0-9]+")
  }
})

test_that("the build has the TLS engine expected by CI", {
  expected <- Sys.getenv("NANONEXT_EXPECT_TLS")
  skip_if(expected == "", "NANONEXT_EXPECT_TLS is not set")
  expect_true(startsWith(nng_version()[2L], expected))
})

test_that("random() generates the requested number of bytes", {
  for (n in c(1L, 2L, 3L, 4L, 5L, 7L, 1023L, 1024L)) {
    expect_length(random(n, convert = FALSE), n)
    expect_match(random(n), "^[0-9a-f]+$")
    expect_identical(nchar(random(n)), 2L * n)
  }
  expect_type(random(4L, convert = FALSE), "raw")
  expect_length(random(c(2, 5), convert = FALSE), 2L)
  expect_length(random(TRUE, convert = FALSE), 1L)
  expect_false(identical(random(32L), random(32L)))
  expect_gt(length(unique(random(1024L, convert = FALSE))), 200L)
  for (n in list(0L, -1L, 1025L, NA, NA_real_, integer(), "1", NULL)) {
    expect_error(random(n), "must be an integer value between 1 and 1024", fixed = TRUE)
  }
})

test_that("random() does not use or create the R random seed", {
  local_preserve_seed()
  set.seed(1L)
  seed <- .GlobalEnv$.Random.seed
  random(1024L)
  expect_identical(.GlobalEnv$.Random.seed, seed)
  rm(list = ".Random.seed", envir = .GlobalEnv)
  random()
  expect_false(exists(".Random.seed", envir = .GlobalEnv, inherits = FALSE))
})

test_that("write_cert() creates a self-signed CA certificate", {
  skip_if_no_tls()
  pem_hex <- function(pem) {
    lines <- grep("^-----|^$", strsplit(pem, "\n", fixed = TRUE)[[1L]], value = TRUE, invert = TRUE)
    chars <- strsplit(paste0(lines, collapse = ""), "", fixed = TRUE)[[1L]]
    pad <- sum(chars == "=")
    chars[chars == "="] <- "A"
    values <- match(chars, c(LETTERS, letters, 0:9, "+", "/")) - 1L
    groups <- colSums(matrix(values, 4L) * 64^(3:0))
    bytes <- rbind(groups %/% 65536, groups %/% 256 %% 256, groups %% 256)
    paste0(sprintf("%02x", as.integer(head(c(bytes), length(bytes) - pad))), collapse = "")
  }
  text_hex <- function(x) paste0(charToRaw(x), collapse = "")
  expect_field <- function(der, ...) {
    expect_true(grepl(paste0(..., collapse = ""), der, fixed = TRUE))
  }

  cert <- write_cert(cn = "127.0.0.1", valid = "20401231235959")
  expect_named(cert, c("server", "client"))
  expect_length(cert$server, 2L)
  expect_identical(cert$client, c(cert$server[1L], ""))
  expect_match(cert$server[1L], "^-----BEGIN CERTIFICATE-----\n.*\n-----END CERTIFICATE-----\n$")
  expect_match(
    cert$server[2L],
    "^-----BEGIN RSA PRIVATE KEY-----\n.*\n-----END RSA PRIVATE KEY-----\n$"
  )

  der <- pem_hex(cert$server[1L])
  sha256_rsa <- "300d06092a864886f70d01010b0500"
  name <- paste0(
    "3034",
    "3112301006035504030c09",
    text_hex("127.0.0.1"),
    "3111300f060355040a0c08",
    text_hex("Nanonext"),
    "310b300906035504061302",
    text_hex("JP")
  )
  validity <- paste0("301e170d", text_hex("010101000000Z"), "170d", text_hex("401231235959Z"))
  expect_field(der, "a003020102", "020101", sha256_rsa, name, validity, name)
  modulus <- regmatches(der, regexpr("0282020100[0-9a-f]{1024}0203010001", der, perl = TRUE))
  expect_length(modulus, 1L)
  expect_field(pem_hex(cert$server[2L]), "020100", modulus)
  expect_field(der, "0603551d130101ff040830060101ff020100")
  key_id <- sub(".*0603551d0e04160414([0-9a-f]{40}).*", "\\1", der)
  expect_field(der, "0603551d23041830168014", key_id)
  expect_field(der, "0603551d1104083006", "8704", "7f000001")

  expect_field(
    pem_hex(write_cert(cn = "::1", valid = "20601231235959")$server[1L]),
    "0603551d11041430128710",
    strrep("00", 15L),
    "01"
  )
  dns <- pem_hex(write_cert(cn = "a.example,IP:10.0.0.1", valid = "20601231235959")$server[1L])
  expect_field(dns, "0603551d11041930178215", text_hex("a.example,IP:10.0.0.1"))
  expect_field(dns, "180f", text_hex("20601231235959Z"))
})

test_that("write_cert() rejects invalid input", {
  skip_if_no_tls()
  expect_snapshot(write_cert(cn = ""), error = TRUE)
  expect_snapshot(write_cert(valid = "2030"), error = TRUE)
  expect_snapshot(write_cert(valid = "20301331235959"), error = TRUE)
})

test_that("write_cert() certificates authenticate IP address and DNS hosts", {
  skip_if_no_tls()
  config <- function(cn) {
    cert <- write_cert(cn = cn)
    list(server = tls_config(server = cert$server), client = tls_config(client = cert$client))
  }
  ipv4 <- config("127.0.0.1")
  expect_true(tls_connects(ipv4$server, ipv4$client))
  dns <- config("localhost")
  expect_true(tls_connects(dns$server, dns$client, "tls+tcp4://127.0.0.1:0", host = "localhost"))
  expect_false(tls_connects(dns$server, tls_config(client = write_cert("127.0.0.1")$client)))
  probe <- socket("pair")
  local_reap(probe)
  skip_if(listen(probe, "tcp://[::1]:0", fail = "none") != 0L, "IPv6 is not available")
  ipv6 <- config("::1")
  expect_true(tls_connects(ipv6$server, ipv6$client, "tls+tcp://[::1]:0"))
})

test_that("the full certificate chain is sent", {
  skip_if_no_tls()
  expect_true(tls_connects(chain_server(), root_client()))
  incomplete <- tls_config(server = c(tls_pem("leaf-inter.crt"), tls_pem("leaf.key")))
  expect_false(tls_connects(incomplete, root_client()))

  file <- tempfile()
  defer(unlink(file))
  cat(tls_pem("leaf-inter.crt", "inter.crt", "leaf.key"), file = file)
  expect_true(tls_connects(tls_config(server = file), root_client()))
})

test_that("certificate bundles written with cat() are accepted", {
  skip_if_no_tls()
  cert <- write_cert(cn = "127.0.0.1")
  file <- tempfile()
  defer(unlink(file))
  cat(cert$server, file = file)
  expect_true(tls_connects(tls_config(server = file), tls_config(client = cert$client)))

  credentials <- c(tls_pem("leaf.crt"), tls_pem("leaf-encrypted.key"))
  cat(credentials, file = file)
  expect_true(tls_connects(tls_config(server = file, pass = "secret"), root_client()))
})

test_that("optional authentication continues when verification fails", {
  skip_if_no_tls()
  wrong_host <- c(tls_pem("leaf-wrong-host.crt"), tls_pem("leaf.key"))
  expect_true(tls_connects(leaf_server(), root_client(ca = "other.crt", auth = FALSE)))
  expect_true(tls_connects(tls_config(server = wrong_host), root_client(auth = FALSE)))
  expect_true(tls_connects(leaf_server(), root_client("root-leaf.crl", auth = FALSE)))
  expect_true(tls_connects(leaf_server(), tls_config()))
  expect_false(tls_connects(leaf_server(), root_client(ca = "other.crt")))
  expect_false(tls_connects(tls_config(server = wrong_host), root_client()))
})

test_that("certificate revocation lists are enforced", {
  skip_if_no_tls()
  expect_true(tls_connects(leaf_server(), root_client("root-none.crl")))
  expect_false(tls_connects(leaf_server(), root_client("root-leaf.crl")))
  expect_false(tls_connects(leaf_server(), root_client("root-expired.crl")))
  expect_true(tls_connects(leaf_server(), root_client(c("root-none.crl", "root-expired.crl"))))

  expect_true(tls_connects(leaf_server(), root_client("inter-none.crl")))
  expect_true(tls_connects(chain_server(), root_client("root-none.crl")))
  expect_true(tls_connects(chain_server(), root_client("inter-none.crl")))
  expect_false(tls_connects(chain_server(), root_client("root-inter.crl")))
  expect_false(tls_connects(chain_server(), root_client("inter-leaf.crl")))
  expect_false(tls_connects(chain_server(), root_client(c("root-none.crl", "inter-leaf.crl"))))

  file <- tempfile()
  defer(unlink(file))
  cat(tls_pem("root.crt", "root-leaf.crl"), file = file)
  expect_false(tls_connects(leaf_server(), tls_config(client = file)))
})

test_that("malformed CA certificates and revocation lists are errors", {
  skip_if_no_tls()
  root <- tls_pem("root.crt")
  bad <- "-----BEGIN CERTIFICATE-----\nAAAA\n-----END CERTIFICATE-----\n"
  bad_crl <- "-----BEGIN X509 CRL-----\nAAAA\n-----END X509 CRL-----\n"
  for (client in list(
    c("not a certificate", ""),
    c(bad, ""),
    c(paste0(root, bad), ""),
    c(root, "not a revocation list"),
    c(root, bad_crl),
    c(root, paste0(tls_pem("root-none.crl"), bad_crl))
  )) {
    expect_error(tls_config(client = client), "26 | Cryptographic error", fixed = TRUE)
  }
})

test_that("an intermediate CA is accepted as the only trust anchor", {
  skip_if_no_tls()
  expect_true(tls_connects(chain_server(), root_client(ca = "inter.crt")))
  expect_true(tls_connects(chain_server(), root_client(ca = c("other.crt", "inter.crt"))))
})

test_that("TLS configurations are honored by secure WebSocket and HTTPS", {
  skip_if_no_tls()
  wss <- "wss://127.0.0.1:0/tls"
  expect_true(tls_connects(chain_server(), root_client("root-none.crl"), wss))
  expect_true(tls_connects(chain_server(), root_client(ca = "inter.crt"), wss))
  expect_true(tls_connects(leaf_server(), root_client(ca = "other.crt", auth = FALSE), wss))
  expect_false(tls_connects(leaf_server(), root_client(ca = "other.crt"), wss))
  expect_false(tls_connects(chain_server(), root_client("inter-leaf.crl"), wss))

  skip_if_not_installed("later")
  server <- http_server("https://127.0.0.1:0", handler_inline("/", "ok"), tls = chain_server())
  local_server_test_close(server)
  expect_equal(server$start(), 0L)
  get <- function(tls) ncurl(server$url, tls = tls, timeout = 5000L)$status
  expect_equal(get(root_client("root-none.crl")), 200L)
  expect_equal(get(root_client(ca = "inter.crt")), 200L)
  expect_equal(get(root_client(ca = "other.crt", auth = FALSE)), 200L)
  expect_s3_class(get(root_client(ca = "other.crt")), "errorValue")
  expect_s3_class(get(root_client("inter-leaf.crl")), "errorValue")
})

test_that("servers can require client certificates", {
  skip_if_no_tls()
  expect_false(tls_connects(leaf_server(auth = TRUE), root_client()))
  expect_true(tls_connects(leaf_server(auth = FALSE), root_client()))
})

test_that("encrypted keys require the password", {
  skip_if_no_tls()
  credentials <- c(tls_pem("leaf.crt"), tls_pem("leaf-encrypted.key"))
  expect_true(tls_connects(tls_config(server = credentials, pass = "secret"), root_client()))
  expect_error(tls_config(server = credentials, pass = "wrong"), "Cryptographic error")
  expect_error(tls_config(server = credentials), "Cryptographic error")
})

test_that("TLS configurations can be reused", {
  skip_if_no_tls()
  server <- leaf_server()
  client <- root_client()
  expect_true(tls_connects(server, client))
  expect_true(tls_connects(server, client))
})

test_that("`version` selects the TLS protocol versions", {
  skip_if_no_tls()
  versions <- list(c("1.2", "1.3"), "1.2", "1.3")
  for (server in versions) {
    for (client in versions) {
      expect_identical(
        tls_connects(leaf_server(version = server), root_client(version = client)),
        length(intersect(server, client)) > 0L
      )
    }
  }
  expect_false(tls_connects(leaf_server(version = "1.2"), tls_config(version = "1.3")))
  expect_true(tls_connects(leaf_server(version = "1.3"), tls_config(version = "1.3")))
})

test_that("`version` extends the original arguments of tls_config()", {
  skip_if_no_tls()
  expect_named(formals(tls_config), c("client", "server", "pass", "auth", "version"))
  credentials <- c(tls_pem("leaf.crt"), tls_pem("leaf-encrypted.key"))
  config <- tls_config(NULL, credentials, "secret", FALSE)
  expect_identical(attr(config, "spec"), "server")
  expect_identical(attr(config, "mode"), "optional")
  config <- tls_config(NULL, credentials, "secret", FALSE, "1.3")
  expect_false(tls_connects(config, root_client(version = "1.2")))
})

test_that("invalid `version` values are errors", {
  skip_if_no_tls()
  expect_snapshot(tls_config(version = "1.1"), error = TRUE)
  for (version in list(
    c("1.3", "1.2"),
    c("1.2", "1.2"),
    c("1.2", "1.3", "1.3"),
    "1.4",
    "",
    1.2,
    NA,
    NA_character_,
    c("1.2", NA),
    character(),
    NULL,
    factor("1.2"),
    list("1.2")
  )) {
    expect_error(tls_config(version = version), "`version` must be", fixed = TRUE)
  }
})
