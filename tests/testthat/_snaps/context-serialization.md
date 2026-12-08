# condition variables, contexts, serialization, and pub/sub work together

    Code
      req$opt("none")
    Condition
      Error in `opt()`:
      ! 9 | Not supported

---

    Code
      req$opt("false", 100)
    Condition
      Error in `opt<-`:
      ! 9 | Not supported

---

    Code
      req$opt("false")
    Condition
      Error in `opt()`:
      ! 9 | Not supported

---

    Code
      req$opt("false", "false")
    Condition
      Error in `opt<-`:
      ! 9 | Not supported

---

    Code
      req$opt("false", NULL)
    Condition
      Error in `opt<-`:
      ! 9 | Not supported

---

    Code
      req$opt("false", TRUE)
    Condition
      Error in `opt<-`:
      ! 9 | Not supported

---

    Code
      req$opt("false", list())
    Condition
      Error in `opt<-`:
      ! type of `value` not supported

---

    Code
      send(req$socket, `class<-`(new.env(), "error_env"), block = 500)
    Condition
      Error:
      ! serialization failue

---

    Code
      send(req$socket, `class<-`(new.env(), "string_class"), block = 500)
    Condition
      Error in `send()`:
      ! Serialization function for `string_class` did not return a raw vector

---

    Code
      serial_config(1L, identity, identity)
    Condition
      Error in `serial_config()`:
      ! `class` must be a character vector

---

    Code
      serial_config(c("custom", "custom2"), list(identity), list(identity))
    Condition
      Error in `serial_config()`:
      ! `class`, `sfunc` and `ufunc` must all be the same length

---

    Code
      serial_config("custom", "func1", "func2")
    Condition
      Error in `serial_config()`:
      ! `sfunc` must be a function or list of functions

---

    Code
      serial_config("custom", identity, "func2")
    Condition
      Error in `serial_config()`:
      ! `ufunc` must be a function or list of functions

---

    Code
      opt(rep, "wrong") <- cfg
    Condition
      Error in `opt<-`:
      ! type of `value` not supported

---

    Code
      opt(rep, "serial") <- pairlist(a = 1L)
    Condition
      Error in `opt<-`:
      ! type of `value` not supported

---

    Code
      request(err, "test", cv = cv)
    Condition
      Error in `request()`:
      ! `con` is not a valid Context

---

    Code
      recv_aio(err, cv = cv, timeout = 500)
    Condition
      Error in `recv_aio()`:
      ! `con` is not a valid Socket, Context or Stream

---

    Code
      wait(err)
    Condition
      Error in `wait()`:
      ! `cv` is not a valid Condition Variable

---

    Code
      wait_(err)
    Condition
      Error in `wait_()`:
      ! `cv` is not a valid Condition Variable

---

    Code
      until(err, 10)
    Condition
      Error in `until()`:
      ! `cv` is not a valid Condition Variable

---

    Code
      until_(err, 10)
    Condition
      Error in `until_()`:
      ! `cv` is not a valid Condition Variable

---

    Code
      cv_value(err)
    Condition
      Error in `cv_value()`:
      ! `cv` is not a valid Condition Variable

---

    Code
      cv_reset(err)
    Condition
      Error in `cv_reset()`:
      ! `cv` is not a valid Condition Variable

---

    Code
      cv_signal(err)
    Condition
      Error in `cv_signal()`:
      ! `cv` is not a valid Condition Variable

---

    Code
      pipe_notify(err, cv)
    Condition
      Error in `pipe_notify()`:
      ! `socket` is not a valid Socket

---

    Code
      pipe_notify(rep, err)
    Condition
      Error in `pipe_notify()`:
      ! `cv` is not a valid Condition Variable

---

    Code
      sub$opt(name = "false", value = 100)
    Condition
      Error in `opt<-`:
      ! 9 | Not supported

---

    Code
      sub$opt(name = "false")
    Condition
      Error in `opt()`:
      ! 9 | Not supported

---

    Code
      sub$opt(name = "false", value = list())
    Condition
      Error in `opt<-`:
      ! type of `value` not supported

---

    Code
      "a" %~>% cv3
    Condition
      Error in `"a" %~>% cv3`:
      ! `cv` is not a valid Condition Variable

---

    Code
      cv3 %~>% "a"
    Condition
      Error in `cv3 %~>% "a"`:
      ! `cv2` is not a valid Condition Variable

# serial receives recover invalid payloads and preserve edge values

    Code
      value <- recv(receiver, mode = "serial", block = 5000L)
    Condition
      Warning:
      received data could not be unserialized

