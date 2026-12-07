# WebSocket handlers exchange messages and expose request metadata

    Code
      ws_conn$send(123L)
    Condition
      Error in `ws_conn$send()`:
      ! `data` must be raw or character

---

    Code
      ws_conn$send(list(a = 1))
    Condition
      Error in `ws_conn$send()`:
      ! `data` must be raw or character

# WebSocket handler paths are validated

    Code
      http_server(url = "http://127.0.0.1:0", handlers = list(handler_ws(paste0("/",
        strrep("x", 8180)), function(ws, data) ws$send(data))))
    Condition
      Error in `http_server()`:
      ! 3 | Invalid argument

# server shutdown closes multiple WebSocket clients

    Code
      multi_ws_srv$start()
    Condition
      Error in `multi_ws_srv$start()`:
      ! `server` is not a valid HTTP Server

