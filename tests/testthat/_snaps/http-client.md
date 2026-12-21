# HTTP client hostnames and URL hostnames have separate length limits

    Code
      parse_url(paste0("http://", host(256L), "/"))
    Condition
      Error in `parse_url()`:
      ! 3 | Invalid argument

# HTTP fixed-size fields truncate and stored headers follow NNG semantics

    Code
      http_server("http://127.0.0.1:0", list(handler(paste0("/", strrep("q", 1023L)),
      function(req) NULL), handler(paste0("/", strrep("q", 1023L), "z"), function(req)
        NULL)))
    Condition
      Error in `http_server()`:
      ! 10 | Address in use

---

    Code
      http_server("http://127.0.0.1:0", list(handler("/m", function(req) NULL,
      method = strrep("M", 32L)), handler("/m", function(req) NULL, method = paste0(
        strrep("M", 31L), "N"))))
    Condition
      Error in `http_server()`:
      ! 10 | Address in use

