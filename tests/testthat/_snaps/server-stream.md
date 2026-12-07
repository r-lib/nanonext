# streaming handlers support SSE, methods, prefixes, and multiple chunks

    Code
      stream_conn$set_status(201L)
    Condition
      Error in `stream_conn$set_status()`:
      ! cannot set status after headers have been sent

---

    Code
      stream_conn$set_header("X-Test", "value")
    Condition
      Error in `stream_conn$set_header()`:
      ! cannot set header after headers have been sent

---

    Code
      stream_conn$send(123L)
    Condition
      Error in `stream_conn$send()`:
      ! `data` must be raw or character

---

    Code
      stream_conn$send(list())
    Condition
      Error in `stream_conn$send()`:
      ! `data` must be raw or character

---

    Code
      stream_conn$send("after close")
    Condition
      Error in `stream_conn$send()`:
      ! `conn` is not a valid connection

