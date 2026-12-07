# devices relay messages and validate their sockets

    Code
      device_aio(1L, 1L)
    Condition
      Error in `device_aio()`:
      ! `s1` is not a valid Socket

---

    Code
      device_aio(ds1, 1L)
    Condition
      Error in `device_aio()`:
      ! `s2` is not a valid Socket

