# nano objects support options, messaging, and asynchronous operations

    Code
      opt(n$socket, "recv-buffer") <- -1
    Condition
      Error in `opt<-`:
      ! 30 | Incorrect type

---

    Code
      n$opt("socket-name", NULL)
    Condition
      Error in `opt<-`:
      ! 3 | Invalid argument

---

    Code
      n$listener_opt("false", 100)
    Condition
      Error in `FUN()`:
      ! 9 | Not supported

---

    Code
      n$listener_opt("false")
    Condition
      Error in `FUN()`:
      ! 9 | Not supported

---

    Code
      n$listener_opt("false", "false")
    Condition
      Error in `FUN()`:
      ! 9 | Not supported

---

    Code
      n$listener_opt("false", NULL)
    Condition
      Error in `FUN()`:
      ! 9 | Not supported

---

    Code
      n$listener_opt("false", TRUE)
    Condition
      Error in `FUN()`:
      ! 9 | Not supported

---

    Code
      n$listener_opt("false", list())
    Condition
      Error in `FUN()`:
      ! type of `value` not supported

---

    Code
      n1$dialer_opt("false", 100)
    Condition
      Error in `FUN()`:
      ! 9 | Not supported

---

    Code
      n1$dialer_opt("false")
    Condition
      Error in `FUN()`:
      ! 9 | Not supported

---

    Code
      n1$dialer_opt("false", "false")
    Condition
      Error in `FUN()`:
      ! 9 | Not supported

---

    Code
      n1$dialer_opt("false", NULL)
    Condition
      Error in `FUN()`:
      ! 9 | Not supported

---

    Code
      n1$dialer_opt("false", TRUE)
    Condition
      Error in `FUN()`:
      ! 9 | Not supported

---

    Code
      n1$dialer_opt("false", list())
    Condition
      Error in `FUN()`:
      ! type of `value` not supported

---

    Code
      n$send(list(), mode = "raw")
    Condition
      Error in `send()`:
      ! `data` must be an atomic vector type or NULL to send in mode 'raw'

---

    Code
      n$recv(mode = "none")
    Condition
      Error in `recv()`:
      ! `mode` should be one of: serial, character, complex, double, integer, logical, numeric, raw, string

---

    Code
      n$recv(mode = "int")
    Condition
      Error in `recv()`:
      ! `mode` should be one of: serial, character, complex, double, integer, logical, numeric, raw, string

---

    Code
      n$recv(mode = "logica")
    Condition
      Error in `recv()`:
      ! `mode` should be one of: serial, character, complex, double, integer, logical, numeric, raw, string

---

    Code
      n$recv(mode = "charact")
    Condition
      Error in `recv()`:
      ! `mode` should be one of: serial, character, complex, double, integer, logical, numeric, raw, string

---

    Code
      n$recv(mode = "positrons")
    Condition
      Error in `recv()`:
      ! `mode` should be one of: serial, character, complex, double, integer, logical, numeric, raw, string

---

    Code
      n$send("wrong mode", mode = "none")
    Condition
      Error in `send()`:
      ! `mode` should be one of: serial, raw

---

    Code
      n$send("wrong mode", mode = "ser")
    Condition
      Error in `send()`:
      ! `mode` should be one of: serial, raw

---

    Code
      n$send("wrong mode", mode = "rawial")
    Condition
      Error in `send()`:
      ! `mode` should be one of: serial, raw

---

    Code
      opt(rraio[["aio"]], "false") <- 0L
    Condition
      Error in `opt<-`:
      ! `object` is not a valid Socket, Context, Stream, Listener or Dialer

---

    Code
      subscribe(rraio[["aio"]], "false")
    Condition
      Error in `subscribe()`:
      ! `object` is not a valid Socket or Context

---

    Code
      opt(rraio[["aio"]], "false")
    Condition
      Error in `opt()`:
      ! `object` is not a valid Socket, Context, Stream, Listener, or Dialer

---

    Code
      stat(rraio[["aio"]], "pipes")
    Condition
      Error in `stat()`:
      ! `object` is not a valid Socket, Listener or Dialer

