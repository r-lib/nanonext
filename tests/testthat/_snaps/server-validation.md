# http_server() validates `tls`

    Code
      http_server("http://127.0.0.1:29995", tls = "invalid")
    Condition
      Error in `http_server()`:
      ! `tls` is not a valid TLS Configuration

# server constructors and connections validate their inputs

    Code
      close(fakeserver)
    Condition
      Error in `close.nanoServer()`:
      ! `server` is not a valid HTTP Server

---

    Code
      handler_redirect("/bad", "/good", status = 999L)
    Condition
      Error in `handler_redirect()`:
      ! redirect status must be 301, 302, 303, 307, or 308

