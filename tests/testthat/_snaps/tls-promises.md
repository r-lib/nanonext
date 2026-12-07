# invalid PEM inputs produce TLS configuration errors

    Code
      tls_config(client = file)
    Condition
      Error in `tls_config()`:
      ! 26 | Cryptographic error

---

    Code
      tls_config(server = file)
    Condition
      Error in `tls_config()`:
      ! 26 | Cryptographic error

---

    Code
      tls_config(client = c(pem, pem))
    Condition
      Error in `tls_config()`:
      ! 26 | Cryptographic error

---

    Code
      tls_config(server = c(pem, pem))
    Condition
      Error in `tls_config()`:
      ! 26 | Cryptographic error

# TLS certificates support network clients and local sockets

    Code
      ncurl_session("https://www.cam.ac.uk/", tls = cert$client)
    Condition
      Error in `ncurl_session()`:
      ! `tls` is not a valid TLS Configuration

