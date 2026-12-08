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
      ! 3 | Invalid argument

---

    Code
      dial(bus, url = "test", fail = 2L)
    Condition
      Error in `dial()`:
      ! 3 | Invalid argument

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
      ! 3 | Invalid argument

---

    Code
      socket(listen = "test")
    Condition
      Error in `socket()`:
      ! 3 | Invalid argument

# pub/sub filters messages throughout the subscription lifecycle

    Code
      unsubscribe(sub, "missing")
    Condition
      Error in `unsubscribe()`:
      ! 12 | Entry not found

