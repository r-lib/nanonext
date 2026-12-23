# nanonext - TLS Configuration -------------------------------------------------

#' Create TLS Configuration
#'
#' Create a TLS configuration object to be used for secure connections. Specify
#' `client` to create a client configuration or `server` to create a server
#' configuration.
#'
#' Specify one of `client` or `server` only, or neither (in which case an empty
#' client configuration is created), as a configuration can only be of one type.
#'
#' @section Public Internet HTTPS:
#'
#' When making HTTPS requests over the public internet, you should supply a TLS
#' configuration to validate server certificates.
#'
#' Root CA certificates in PEM format may be found at:
#'
#' - Linux: \file{/etc/ssl/certs/ca-certificates.crt} or
#'   \file{/etc/pki/tls/certs/ca-bundle.crt}
#' - macOS: \file{/etc/ssl/cert.pem}
#' - Windows: download from the Common CA Database site run by Mozilla:
#'   <https://www.ccadb.org/resources> (select the Server Authentication SSL/TLS
#'   certificates text file). *This link is not endorsed; use at your own risk.*
#'
#' @section Builds without TLS:
#'
#' TLS support requires OpenSSL 3.5 or newer (including 4.x) when nanonext is
#' installed from source. Otherwise, nanonext is built without TLS. In that case,
#' requesting TLS is always an immediate error which explains how to enable it.
#' This applies to a secure URL (such as 'https://', 'wss://' or 'tls+tcp://'),
#' any value supplied to a `tls` argument, `tls_config()` and [write_cert()]. Use
#' [nng_version()] to check whether TLS is available.
#'
#' @param client **either** the character path to a file containing X.509
#'   certificate(s) in PEM format, comprising the certificate authority
#'   certificate chain (and revocation list if present), used to validate
#'   certificates presented by peers,\cr
#'   **or** a length 2 character vector comprising \[i\] the certificate
#'   authority certificate chain and \[ii\] the certificate revocation list, or
#'   empty string `""` if not applicable.
#' @param server **either** the character path to a file containing the
#'   PEM-encoded TLS certificate and associated private key (may contain
#'   additional certificates leading to a validation chain, with the leaf
#'   certificate first),\cr
#'   **or** a length 2 character vector comprising \[i\] the TLS certificate
#'   (optionally certificate chain) and \[ii\] the associated private key.
#' @param pass (optional) required only if the secret key supplied to `server`
#'   is encrypted with a password. For security, consider providing through a
#'   function that returns this value, rather than directly.
#' @param auth logical value whether to require authentication - by default TRUE
#'   for client and FALSE for server configurations. If TRUE, the session is
#'   only allowed to proceed if the peer has presented a certificate and it has
#'   been validated. If FALSE, authentication is optional, whereby a certificate
#'   is validated if presented by the peer, but the session allowed to proceed
#'   otherwise. If neither `client` nor `server` are supplied, then no
#'   authentication is performed and this argument has no effect.
#' @param version \[default c("1.2", "1.3")\] character TLS protocol versions to
#'   allow. By default, the highest version supported by both peers is
#'   negotiated. Specify `"1.2"` or `"1.3"` to require that exact version. TLS 1.0
#'   and 1.1 are not available.
#'
#' @return A 'tlsConfig' object.
#'
#' @examplesIf !startsWith(nng_version()[2L], "none")
#' tls <- tls_config()
#' tls
#' ncurl("https://postman-echo.com/get", timeout = 1000L, tls = tls)
#'
#' # require TLS 1.3
#' tls_config(version = "1.3")
#'
#' # client TLS configuration for public internet HTTPS on Linux
#' # tls <- tls_config(client = "/etc/ssl/certs/ca-certificates.crt")
#'
#' @export
#'
tls_config <- function(
  client = NULL,
  server = NULL,
  pass = NULL,
  auth = is.null(server),
  version = c("1.2", "1.3")
) {
  .Call(rnng_tls_guard, NULL, TRUE)
  minor <- match(version, c("1.2", "1.3")) + 1L
  if (
    !is.character(version) || !length(minor) || anyNA(minor) || is.unsorted(minor, strictly = TRUE)
  ) {
    stop("`version` must be \"1.2\", \"1.3\", or c(\"1.2\", \"1.3\")")
  }
  .Call(rnng_tls_config, client, server, pass, auth, minor)
}

# nanonext - Key Gen and Certificates ------------------------------------------

#' Generate Self-Signed Certificate and Key
#'
#' Generate self-signed x509 certificate and 4096 bit RSA private/public key
#' pair for use with authenticated, encrypted TLS communications.
#'
#' Note that it can take a second or two for the key and certificate to be
#' generated.
#'
#' The certificate includes `cn` as its subject alternative name: an IP address
#' if `cn` is an IPv4 or IPv6 address, or else a DNS name. Certificates generated
#' by earlier versions do not have this, and those for an IP address must be generated
#' again, as authenticated connections to that address will otherwise fail.
#'
#' @param cn \[default '127.0.0.1'\] character issuer common name (CN) for the
#'   certificate. This can be either a hostname or an IP address, but must match
#'   the actual server URL as client authentication will depend on it.
#' @param valid \[default '20301231235959'\] character 'not after' date-time in
#'   'yyyymmddhhmmss' format. The certificate is not valid after this time.
#'
#' @return A list of length 2, comprising `$server` and `$client`. These may be
#'   passed directly to the relevant argument of [tls_config()].
#'
#' @inheritSection tls_config Builds without TLS
#'
#' @examplesIf interactive() && !startsWith(nng_version()[2L], "none")
#' cert <- write_cert(cn = "127.0.0.1")
#' ser <- tls_config(server = cert$server)
#' cli <- tls_config(client = cert$client)
#'
#' s <- socket(listen = "tls+tcp://127.0.0.1:5555", tls = ser)
#' s1 <- socket(dial = "tls+tcp://127.0.0.1:5555", tls = cli)
#'
#' # secure TLS connection established
#'
#' close(s1)
#' close(s)
#'
#' cert
#'
#' @export
#'
write_cert <- function(cn = "127.0.0.1", valid = "20301231235959") {
  .Call(rnng_write_cert, cn, valid)
}
