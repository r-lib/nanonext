# survey, poly, and monitor operations preserve event ordering

    Code
      read_monitor(poly)
    Condition
      Error in `read_monitor()`:
      ! `x` is not a valid Monitor

---

    Code
      monitor("socket", "cv")
    Condition
      Error in `monitor()`:
      ! `socket` is not a valid Socket

---

    Code
      monitor(poly, "cv")
    Condition
      Error in `monitor()`:
      ! `cv` is not a valid Condition Variable

# bus, push, pull, pair, and raw socket constructors validate inputs

    Code
      socket("nonsense")
    Condition
      Error in `socket()`:
      ! `protocol` should be one of: bus, pair, poly, push, pull, pub, sub, req, rep, surveyor, respondent

---

    Code
      context(bus)
    Condition
      Error in `context()`:
      ! 9 | Not supported

---

    Code
      context(push)
    Condition
      Error in `context()`:
      ! 9 | Not supported

---

    Code
      context(pull)
    Condition
      Error in `context()`:
      ! 9 | Not supported

---

    Code
      context(pair)
    Condition
      Error in `context()`:
      ! 9 | Not supported

---

    Code
      listen(bus, url = "test", fail = "error")
    Condition
      Error in `listen()`:
      ! 9 | Not supported

---

    Code
      dial(bus, url = "test", fail = 2L)
    Condition
      Error in `dial()`:
      ! 9 | Not supported

---

    Code
      listen(bus, url = "test", fail = "xyz")
    Condition
      Error in `listen()`:
      ! `fail` should be one of: warn, error, none

---

    Code
      listen(bus, url = "test", fail = "wxyz")
    Condition
      Error in `listen()`:
      ! `fail` should be one of: warn, error, none

---

    Code
      listen(bus, url = "test", fail = "abcde")
    Condition
      Error in `listen()`:
      ! `fail` should be one of: warn, error, none

---

    Code
      subscribe(bus, "topic")
    Condition
      Error in `subscribe()`:
      ! 9 | Not supported

---

    Code
      socket(protocol = "newprotocol")
    Condition
      Error in `socket()`:
      ! `protocol` should be one of: bus, pair, poly, push, pull, pub, sub, req, rep, surveyor, respondent

---

    Code
      socket(dial = "test")
    Condition
      Error in `socket()`:
      ! 9 | Not supported

---

    Code
      socket(listen = "test")
    Condition
      Error in `socket()`:
      ! 9 | Not supported

# pub/sub filters messages throughout the subscription lifecycle

    Code
      unsubscribe(sub, "missing")
    Condition
      Error in `unsubscribe()`:
      ! 12 | Entry not found

# socket and endpoint options map onto NNG 2 accessors

    Code
      opt(sock, "raw") <- TRUE
    Condition
      Error in `opt<-`:
      ! 24 | Read only resource

---

    Code
      opt(sock, "tcp-nodelay") <- TRUE
    Condition
      Error in `opt<-`:
      ! 9 | Not supported

---

    Code
      opt(lis, "url") <- "tcp://127.0.0.1:1"
    Condition
      Error in `opt<-`:
      ! 24 | Read only resource

# socket names are deprecated but preserved

    Code
      name <- opt(sock, "socket-name")
    Condition
      Warning:
      socket names (option 'socket-name' and statistic 'name') are deprecated and will be removed in a future major release: keep track of names in R instead

---

    Code
      opt(sock, "socket-name") <- strrep("n", 64L)
    Condition
      Error in `opt<-`:
      ! 3 | Invalid argument

---

    Code
      opt(sock, "socket-name") <- NULL
    Condition
      Error in `opt<-`:
      ! 3 | Invalid argument

# the legacy tcp-bound-port option warns once and maps to bound-port

    Code
      legacy <- opt(lis, "tcp-bound-port")
    Condition
      Warning:
      option 'tcp-bound-port' is deprecated and will be removed in a future major release: use 'bound-port' instead

# WebSocket endpoints use named headers and reject header blocks

    Code
      opt(lis, "ws:response-headers") <- "X-Named: value\r\n"
    Condition
      Error in `opt<-`:
      ! 9 | Not supported

---

    Code
      opt(lis, "ws:request-headers")
    Condition
      Error in `opt()`:
      ! 9 | Not supported

# dial() and listen() validate `tls`

    Code
      listen(bus, url = "tls+tcp://localhost/:0", tls = "wrong")
    Condition
      Error in `listen()`:
      ! `tls` is not a valid TLS Configuration

---

    Code
      dial(bus, url = "tls+tcp://localhost/:0", tls = "wrong")
    Condition
      Error in `dial()`:
      ! `tls` is not a valid TLS Configuration

