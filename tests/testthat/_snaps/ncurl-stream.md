# HTTP clients, sessions, and stream constructors handle responses and errors

    Code
      ncurl_aio("https://", tls = "wrong")
    Condition
      Error in `ncurl_aio()`:
      ! `tls` is not a valid TLS Configuration

---

    Code
      ncurl("https://www.cam.ac.uk/", tls = "wrong")
    Condition
      Error in `ncurl()`:
      ! `tls` is not a valid TLS Configuration

---

    Code
      stream(dial = "wss://127.0.0.1:5555", textframes = TRUE, tls = etls)
    Condition
      Error in `stream()`:
      ! 6 | Connection refused

---

    Code
      stream(dial = "wss://127.0.0.1:5555")
    Condition
      Error in `stream()`:
      ! 6 | Connection refused

---

    Code
      stream(dial = "wss://127.0.0.1:5555", tls = "wrong")
    Condition
      Error in `stream()`:
      ! `tls` is not a valid TLS Configuration

---

    Code
      stream(listen = "errorValue3", tls = "wrong")
    Condition
      Error in `stream()`:
      ! `tls` is not a valid TLS Configuration

# stream() errors for invalid and unsupported URLs

    Code
      stream(dial = "errorValue3")
    Condition
      Error in `stream()`:
      ! 3 | Invalid argument

---

    Code
      stream(dial = "inproc://notsup")
    Condition
      Error in `stream()`:
      ! 9 | Not supported

---

    Code
      stream(listen = "errorValue3")
    Condition
      Error in `stream()`:
      ! 3 | Invalid argument

---

    Code
      stream(listen = "inproc://notsup")
    Condition
      Error in `stream()`:
      ! 9 | Not supported

---

    Code
      stream()
    Condition
      Error in `stream()`:
      ! specify a URL for either `dial` or `listen`

# version, error, timing, URL, random, and status utilities retain their contracts

    Code
      random(1025)
    Condition
      Error in `random()`:
      ! `n` must be an integer value between 1 and 1024

---

    Code
      random(0)
    Condition
      Error in `random()`:
      ! `n` must be an integer value between 1 and 1024

---

    Code
      random(-1)
    Condition
      Error in `random()`:
      ! `n` must be an integer value between 1 and 1024

---

    Code
      random("test")
    Condition
      Error in `random()`:
      ! `n` must be an integer value between 1 and 1024

---

    Code
      parse_url("tcp:/")
    Condition
      Error in `parse_url()`:
      ! 3 | Invalid argument

---

    Code
      parse_url("WSS://host/")
    Condition
      Error in `parse_url()`:
      ! 9 | Not supported

---

    Code
      parse_url("unknown://host/")
    Condition
      Error in `parse_url()`:
      ! 9 | Not supported

# external echo WebSocket supports synchronous and asynchronous messaging

    Code
      opt(s, "ws:response-headers")
    Condition
      Error in `opt()`:
      ! 9 | Not supported

---

    Code
      opt(s, "ws:request-headers") <- "test\n"
    Condition
      Error in `opt<-`:
      ! 9 | Not supported

---

    Code
      opt(s, "ws:request-headers")
    Condition
      Error in `opt()`:
      ! 9 | Not supported

---

    Code
      opt(s, "tcp-nodelay") <- FALSE
    Condition
      Error in `opt<-`:
      ! 9 | Not supported

---

    Code
      opt(s, "none")
    Condition
      Error in `opt()`:
      ! 9 | Not supported

---

    Code
      `opt<-`(s, "none", list())
    Condition
      Error in `opt<-`:
      ! type of `value` not supported

