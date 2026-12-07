# HTTP handlers process requests and canonicalize request paths

    Code
      http_server("http://127.0.0.1:0", handlers = list(list(type = 99L, path = "/")))
    Condition
      Error in `http_server()`:
      ! 3 | Invalid argument

