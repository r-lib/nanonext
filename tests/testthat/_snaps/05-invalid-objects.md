# fake sockets and contexts are rejected

    Code
      dial(fakesock)
    Condition
      Error in `dial()`:
      ! `socket` is not a valid Socket

---

    Code
      dial(fakesock, autostart = FALSE)
    Condition
      Error in `dial()`:
      ! `socket` is not a valid Socket

---

    Code
      listen(fakesock)
    Condition
      Error in `listen()`:
      ! `socket` is not a valid Socket

---

    Code
      listen(fakesock, autostart = FALSE)
    Condition
      Error in `listen()`:
      ! `socket` is not a valid Socket

---

    Code
      context(fakesock)
    Condition
      Error in `context()`:
      ! `socket` is not a valid Socket

---

    Code
      .context(fakesock)
    Condition
      Error in `.context()`:
      ! `socket` is not a valid Socket

---

    Code
      stat(fakesock, "pipes")
    Condition
      Error in `stat()`:
      ! `object` is not a valid Socket, Listener or Dialer

---

    Code
      close(fakesock)
    Condition
      Error in `close.nanoSocket()`:
      ! `socket` is not a valid Socket

---

    Code
      request(fakectx, data = "test")
    Condition
      Error in `request()`:
      ! `con` is not a valid Context

---

    Code
      subscribe(fakectx, NULL)
    Condition
      Error in `subscribe()`:
      ! `object` is not a valid Socket or Context

---

    Code
      close(fakectx)
    Condition
      Error in `close.nanoContext()`:
      ! `context` is not a valid Context

# fake streams sessions dialers and listeners are rejected

    Code
      transact(fakesession)
    Condition
      Error in `transact()`:
      ! `session` is not a valid or active ncurlSession

---

    Code
      close(fakesession)
    Condition
      Error in `close.ncurlSession()`:
      ! `session` is not a valid or active ncurlSession

---

    Code
      send(fakestream, "test")
    Condition
      Error in `send()`:
      ! `con` is not a valid Socket, Context or Stream

---

    Code
      send_aio(fakestream, "test")
    Condition
      Error in `send_aio()`:
      ! `con` is not a valid Socket, Context, or Stream

---

    Code
      recv(fakestream)
    Condition
      Error in `recv()`:
      ! `con` is not a valid Socket, Context or Stream

---

    Code
      recv_aio(fakestream)
    Condition
      Error in `recv_aio()`:
      ! `con` is not a valid Socket, Context or Stream

---

    Code
      opt(fakestream, name = "test") <- "test"
    Condition
      Error in `opt<-`:
      ! `object` is not a valid Socket, Context, Stream, Listener or Dialer

---

    Code
      opt(fakestream, name = "test")
    Condition
      Error in `opt()`:
      ! `object` is not a valid Socket, Context, Stream, Listener, or Dialer

---

    Code
      start(fakedial)
    Condition
      Error in `start.nanoDialer()`:
      ! `dialer` is not a valid Dialer

---

    Code
      close(fakedial)
    Condition
      Error in `close.nanoDialer()`:
      ! `dialer` is not a valid Dialer

---

    Code
      start(fakelist)
    Condition
      Error in `start.nanoListener()`:
      ! `listener` is not a valid Listener

---

    Code
      close(fakelist)
    Condition
      Error in `close.nanoListener()`:
      ! `listener` is not a valid Listener

# invalid and unresolved Aio inputs retain edge case behavior

    Code
      collect_aio_("a")
    Condition
      Error in `collect_aio_()`:
      ! object is not an Aio or list of Aios

---

    Code
      collect_aio_(list("a"))
    Condition
      Error in `collect_aio_()`:
      ! object is not an Aio or list of Aios

---

    Code
      collect_aio(list(fakesock))
    Condition
      Error in `collect_aio()`:
      ! object is not an Aio or list of Aios

