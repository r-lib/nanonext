/*
 * Run by configure to decide whether a system libnng can replace the bundled
 * one. Exits with status 0 if so, otherwise prints the reason.
 *
 * Without NANONEXT_NO_TLS it requires the OpenSSL engine, built and running
 * against the same OpenSSL major version as nanonext itself, with the behavior
 * that tools/patch_nng.sh gives the bundled engine. With it, it requires an NNG
 * built without TLS. The argument is the OpenSSL_version() of the library that
 * configure selected.
 *
 * The credentials are for this test only: a root CA, an intermediate CA, and a
 * leaf for 127.0.0.1 that is revoked by the intermediate's CRL. The root's CRL
 * revokes nothing. All are valid until 2120.
 */

#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <nng/nng.h>
#ifndef NANONEXT_NO_TLS
#include <openssl/crypto.h>
#endif

#if NNG_MAJOR_VERSION < 2 || (NNG_MAJOR_VERSION == 2 && NNG_MINOR_VERSION < 2)
#error NNG >= 2.2.0 required
#endif

#define TIMEOUT_MS 5000
#define REQUIRE(x, msg) do { if (!(x)) { puts(msg); return 1; } } while (0)

static int check_version(void) {

  char ver[64];
  snprintf(ver, sizeof(ver), "%d.%d.%d%s", NNG_MAJOR_VERSION, NNG_MINOR_VERSION,
           NNG_PATCH_VERSION, NNG_RELEASE_SUFFIX);
  REQUIRE(strcmp(ver, nng_version()) == 0, "headers and library differ in version");
  return 0;

}

static int check_nonblocking_send(void) {

  nng_socket sock;
  int rv, x = 0;
  if ((rv = nng_bus0_open(&sock)) == 0) {
    rv = nng_send(sock, &x, sizeof(x), NNG_FLAG_NONBLOCK);
    nng_socket_close(sock);
  }
  REQUIRE(rv == 0, "non-blocking sends fail");
  return 0;

}

#ifdef NANONEXT_NO_TLS

static int check_tls(const char *runtime) {

  (void) runtime;
  REQUIRE(strcmp(nng_tls_engine_name(), "none") == 0, "built with TLS, but nanonext is not");
  return 0;

}

#else

static const char root_crt[] =
  "-----BEGIN CERTIFICATE-----\n"
  "MIIBUjCB+aADAgECAgEBMAoGCCqGSM49BAMCMBgxFjAUBgNVBAMMDW5hbm9uZXh0\n"
  "IHJvb3QwIBcNMjAwMTAxMDAwMDAwWhgPMjEyMDAxMDEwMDAwMDBaMBgxFjAUBgNV\n"
  "BAMMDW5hbm9uZXh0IHJvb3QwWTATBgcqhkjOPQIBBggqhkjOPQMBBwNCAASIUC2W\n"
  "Rv5ZPv3zgW9V9dpfCQKXXNoP0/w4OtE0AdCrSV1Qlg4XYLPlL6MYUry8hPqCvRoq\n"
  "qnmzdpZAk0ip6OK+ozIwMDAPBgNVHRMBAf8EBTADAQH/MB0GA1UdDgQWBBT3Gn+W\n"
  "S1tbaG99jlvwIF4HwKViyzAKBggqhkjOPQQDAgNIADBFAiBnm5iJb3coH/UHqRO2\n"
  "O0rKPTSltwDcdtWKs0z25ObnxgIhANSequaeuLBwyOmuheKt4JQeWDzxiFjWOheI\n"
  "tGCwUmSu\n"
  "-----END CERTIFICATE-----\n";

static const char inter_crt[] =
  "-----BEGIN CERTIFICATE-----\n"
  "MIIBdjCCARugAwIBAgIBAjAKBggqhkjOPQQDAjAYMRYwFAYDVQQDDA1uYW5vbmV4\n"
  "dCByb290MCAXDTIwMDEwMTAwMDAwMFoYDzIxMjAwMTAxMDAwMDAwWjAZMRcwFQYD\n"
  "VQQDDA5uYW5vbmV4dCBpbnRlcjBZMBMGByqGSM49AgEGCCqGSM49AwEHA0IABK0c\n"
  "KiRYNH7wgNpa8yuJ7AJRGkhovVeI+5EqdO5oly4yNUqEGNzHM7FVXcRU8F9bdF5+\n"
  "KyncbUN7M3Kucg6Hc2SjUzBRMA8GA1UdEwEB/wQFMAMBAf8wHQYDVR0OBBYEFAfB\n"
  "SC0LsnpY3NVuK7Qbcou0qlBgMB8GA1UdIwQYMBaAFPcaf5ZLW1tob32OW/AgXgfA\n"
  "pWLLMAoGCCqGSM49BAMCA0kAMEYCIQCfBFNg3azJnH7vcVqHfJY6wNbuOkNjIbB5\n"
  "Z6VmkpTq9gIhAOyy6lswCBLpKQTp4IqYm3T79E9GrwwIRMC0eoxvJ+Cm\n"
  "-----END CERTIFICATE-----\n";

static const char leaf_crt[] =
  "-----BEGIN CERTIFICATE-----\n"
  "MIIBgDCCASagAwIBAgIBAzAKBggqhkjOPQQDAjAZMRcwFQYDVQQDDA5uYW5vbmV4\n"
  "dCBpbnRlcjAgFw0yMDAxMDEwMDAwMDBaGA8yMTIwMDEwMTAwMDAwMFowGDEWMBQG\n"
  "A1UEAwwNbmFub25leHQgbGVhZjBZMBMGByqGSM49AgEGCCqGSM49AwEHA0IABLtK\n"
  "1GsO5VDUw8vOdaRvGyJGQh2bhnGw+lDnYTBYbr/vkNm5bldR7j5zCbEaZa22GUob\n"
  "c6RMvMsMxwmXxE0k58KjXjBcMAkGA1UdEwQCMAAwDwYDVR0RBAgwBocEfwAAATAf\n"
  "BgNVHSMEGDAWgBQHwUgtC7J6WNzVbiu0G3KLtKpQYDAdBgNVHQ4EFgQU57LsTtJC\n"
  "pUVRHDDlBVCzSU429zwwCgYIKoZIzj0EAwIDSAAwRQIgMtfKmDhUsVPxQLUT2S4n\n"
  "5q5PLn8hZqW/JSisX8bGlCgCIQDwup4+n/ack1UX8+8ofLyI0AZL2b05uNmZqBql\n"
  "I7oZLA==\n"
  "-----END CERTIFICATE-----\n";

static const char leaf_key[] =
  "-----BEGIN PRIVATE KEY-----\n"
  "MIGHAgEAMBMGByqGSM49AgEGCCqGSM49AwEHBG0wawIBAQQgR3rRPlknTYphO1xT\n"
  "rVbBfPsOWC6HKLFXiI2uqL+pBMihRANCAAS7StRrDuVQ1MPLznWkbxsiRkIdm4Zx\n"
  "sPpQ52EwWG6/75DZuW5XUe4+cwmxGmWtthlKG3OkTLzLDMcJl8RNJOfC\n"
  "-----END PRIVATE KEY-----\n";

static const char other_crt[] =
  "-----BEGIN CERTIFICATE-----\n"
  "MIIBVDCB+6ADAgECAgEBMAoGCCqGSM49BAMCMBkxFzAVBgNVBAMMDm5hbm9uZXh0\n"
  "IG90aGVyMCAXDTIwMDEwMTAwMDAwMFoYDzIxMjAwMTAxMDAwMDAwWjAZMRcwFQYD\n"
  "VQQDDA5uYW5vbmV4dCBvdGhlcjBZMBMGByqGSM49AgEGCCqGSM49AwEHA0IABBB2\n"
  "DsllU3eqvRsmsUWF9f3Fdx/uNVwDFNButnn97urBRWE6ZaZc3W30bgJNXhXCROaZ\n"
  "fXKngQZqTBJbiVwTrh6jMjAwMA8GA1UdEwEB/wQFMAMBAf8wHQYDVR0OBBYEFArT\n"
  "y8hFkJtXsCUBcjqpl4gjwf6mMAoGCCqGSM49BAMCA0gAMEUCIQDvnqLSMlOodeFP\n"
  "+UWT1R2ATm3aG08bfhZvZkqoZ0dZXwIgPDnRG/OKi/FC44IjX6PdiQaqtjzW4PXn\n"
  "8idxcSALgEQ=\n"
  "-----END CERTIFICATE-----\n";

static const char root_crl[] =
  "-----BEGIN X509 CRL-----\n"
  "MIGyMFkCAQEwCgYIKoZIzj0EAwIwGDEWMBQGA1UEAwwNbmFub25leHQgcm9vdBcN\n"
  "MjAwMTAyMDAwMDAwWhgPMjEyMDAxMDEwMDAwMDBaoA4wDDAKBgNVHRQEAwIBATAK\n"
  "BggqhkjOPQQDAgNJADBGAiEAzKgcRxgHiTUlZpuR4sl3AGoHSfuaEdqIGNeTrD9s\n"
  "02UCIQDbr2Sri9elqXyhoGGY4lnVEGVaGXdeVqD+rvqYE4GT4g==\n"
  "-----END X509 CRL-----\n";

static const char inter_crl[] =
  "-----BEGIN X509 CRL-----\n"
  "MIHHMHACAQEwCgYIKoZIzj0EAwIwGTEXMBUGA1UEAwwObmFub25leHQgaW50ZXIX\n"
  "DTIwMDEwMjAwMDAwMFoYDzIxMjAwMTAxMDAwMDAwWjAUMBICAQMXDTIwMDEwMjAw\n"
  "MDAwMFqgDjAMMAoGA1UdFAQDAgEBMAoGCCqGSM49BAMCA0cAMEQCIDNDek1d1oxv\n"
  "WRmYVk7o2AJPk4c8f7+mlq3PEsuJqkFvAiAqD6T8zc1+ykSZHqMoCn32Zjrio7f8\n"
  "F1ubjMbqGjtjPA==\n"
  "-----END X509 CRL-----\n";

static int check_engine(const char *runtime) {

  int major = 0, minor = 0;
  REQUIRE(strcmp(nng_tls_engine_name(), "OpenSSL") == 0, "TLS engine is not OpenSSL");
  REQUIRE(sscanf(nng_tls_engine_description(), "OpenSSL %d.%d", &major, &minor) == 2,
          "OpenSSL version of the TLS engine is unknown");
  REQUIRE(major > 3 || (major == 3 && minor >= 5), "TLS engine was built with OpenSSL < 3.5");
  REQUIRE(major == OPENSSL_VERSION_MAJOR && major == (int) (OpenSSL_version_num() >> 28),
          "TLS engine was built with a different OpenSSL major version");
  REQUIRE(strcmp(OpenSSL_version(OPENSSL_VERSION), runtime) == 0,
          "linking libnng changes the OpenSSL library in use");
  return 0;

}

static int set_ca(const char *ca, const char *crl) {

  nng_tls_config *cfg;
  int rv = nng_tls_config_alloc(&cfg, NNG_TLS_MODE_CLIENT);
  if (rv == 0) {
    rv = nng_tls_config_ca_chain(cfg, ca, crl);
    nng_tls_config_free(cfg);
  }
  return rv;

}

static int round_trip(nng_socket s, nng_socket c, nng_tls_config *server, nng_tls_config *client) {

  nng_listener l;
  nng_dialer d;
  int rv, port, x = 0;
  size_t sz = sizeof(x);
  char url[64];

  if ((rv = nng_socket_set_ms(s, NNG_OPT_RECVTIMEO, TIMEOUT_MS)) ||
      (rv = nng_socket_set_ms(c, NNG_OPT_SENDTIMEO, TIMEOUT_MS)) ||
      (rv = nng_listener_create(&l, s, "tls+tcp://127.0.0.1:0")) ||
      (rv = nng_listener_set_tls(l, server)) ||
      (rv = nng_listener_start(l, 0)) ||
      (rv = nng_listener_get_int(l, NNG_OPT_BOUND_PORT, &port)))
    return rv;
  snprintf(url, sizeof(url), "tls+tcp://127.0.0.1:%d", port);
  if ((rv = nng_dialer_create(&d, c, url)) ||
      (rv = nng_dialer_set_tls(d, client)) ||
      (rv = nng_dialer_start(d, 0)) ||
      (rv = nng_send(c, &x, sizeof(x), 0)))
    return rv;
  return nng_recv(s, &x, &sz, 0);

}

static int handshake(const char *ca, const char *crl, nng_tls_auth_mode mode) {

  nng_tls_config *server = NULL, *client = NULL;
  nng_socket s = NNG_SOCKET_INITIALIZER, c = NNG_SOCKET_INITIALIZER;
  char chain[sizeof(leaf_crt) + sizeof(inter_crt)];
  int rv;

  snprintf(chain, sizeof(chain), "%s%s", leaf_crt, inter_crt);
  if ((rv = nng_tls_config_alloc(&server, NNG_TLS_MODE_SERVER)) == 0 &&
      (rv = nng_tls_config_own_cert(server, chain, leaf_key, NULL)) == 0 &&
      (rv = nng_tls_config_alloc(&client, NNG_TLS_MODE_CLIENT)) == 0 &&
      (rv = nng_tls_config_ca_chain(client, ca, crl)) == 0 &&
      (rv = nng_tls_config_auth_mode(client, mode)) == 0 &&
      (rv = nng_tls_config_server_name(client, "127.0.0.1")) == 0 &&
      (rv = nng_pair0_open(&s)) == 0 &&
      (rv = nng_pair0_open(&c)) == 0)
    rv = round_trip(s, c, server, client);

  nng_socket_close(c);
  nng_socket_close(s);
  if (client != NULL)
    nng_tls_config_free(client);
  if (server != NULL)
    nng_tls_config_free(server);
  return rv;

}

static int check_tls(const char *runtime) {

  char bad[sizeof(root_crt) + 128];
  const nng_tls_auth_mode required = NNG_TLS_AUTH_MODE_REQUIRED;

  if (check_engine(runtime))
    return 1;

  snprintf(bad, sizeof(bad), "%s-----BEGIN CERTIFICATE-----\nAAAA\n-----END CERTIFICATE-----\n", root_crt);
  REQUIRE(handshake(root_crt, NULL, required) == 0, "certificate chains are not sent");
  REQUIRE(handshake(inter_crt, NULL, required) == 0, "intermediate CAs are not trusted");
  REQUIRE(handshake(other_crt, NULL, required) == NNG_ECRYPTO, "untrusted certificates are accepted");
  REQUIRE(handshake(other_crt, NULL, NNG_TLS_AUTH_MODE_OPTIONAL) == 0, "optional authentication fails");
  REQUIRE(handshake(root_crt, inter_crl, required) == NNG_ECRYPTO, "revoked certificates are accepted");
  REQUIRE(handshake(root_crt, root_crl, required) == 0, "a CRL is required for every issuer");
  REQUIRE(set_ca("invalid", NULL) == NNG_ECRYPTO && set_ca(bad, NULL) == NNG_ECRYPTO &&
          set_ca(root_crt, "invalid") == NNG_ECRYPTO, "invalid CA certificates or CRLs are accepted");
  return 0;

}

#endif

int main(int argc, char **argv) {

  int rv;
  alarm(60);
  REQUIRE(nng_init(NULL) == 0, "initialization fails");
  rv = check_version() || check_nonblocking_send() || check_tls(argc > 1 ? argv[1] : "");
  nng_fini();
  return rv;

}
