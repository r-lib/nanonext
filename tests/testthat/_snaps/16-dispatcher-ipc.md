# IPC and TLS dispatchers route, cancel, queue, and stop cleanly

    Code
      .dispatcher_start("foobar://invalid", f_durld, NULL, NULL, stream, NULL)
    Condition
      Error in `.dispatcher_start()`:
      ! 9 | Not supported

---

    Code
      .dispatcher_start(sprintf("inproc://%s", random(8)), sprintf("inproc://%s",
        random(8)), NULL, NULL, stream, NULL)
    Condition
      Error in `.dispatcher_start()`:
      ! 6 | Connection refused

