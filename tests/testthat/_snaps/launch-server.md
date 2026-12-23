# launch_server validates YAML configuration and serves from child processes

    Code
      nanonext:::launch_server(1L)
    Condition
      Error in `nanonext:::launch_server()`:
      ! `settings` must be a path to a `_server.yml` file.

---

    Code
      nanonext:::launch_server(c("a", "b"))
    Condition
      Error in `nanonext:::launch_server()`:
      ! `settings` must be a scalar string.

---

    Code
      nanonext:::launch_server(tempfile())
    Condition
      Error in `nanonext:::launch_server()`:
      ! the file `<tempfile>` does not exist.

---

    Code
      nanonext:::launch_server(file.path(srv_yml_dir, "malformed.yml"))
    Condition
      Error in `nanonext:::launch_server()`:
      ! `settings` must contain a valid, non-empty YAML mapping.

---

    Code
      nanonext:::launch_server(file.path(srv_yml_dir, "engine.yml"))
    Condition
      Error in `nanonext:::launch_server()`:
      ! `engine` must be "nanonext", not `plumber2`.

---

    Code
      nanonext:::launch_server(file.path(srv_yml_dir, "noctor.yml"))
    Condition
      Error in `nanonext:::launch_server()`:
      ! `settings` must specify a `constructor`.

---

    Code
      nanonext:::launch_server(file.path(srv_yml_dir, "badpath.yml"))
    Condition
      Error in `constructor_handlers()`:
      ! the constructor `missing.R` does not exist.

---

    Code
      nanonext:::launch_server(file.path(srv_yml_dir, "atomic.yml"))
    Condition
      Error in `constructor_handlers()`:
      ! the constructor `atomic.R` must evaluate to a handler or list of handlers.

---

    Code
      nanonext:::launch_server(file.path(srv_yml_dir, "listatomic.yml"))
    Condition
      Error in `constructor_handlers()`:
      ! the constructor `listatomic.R` must evaluate to a handler or list of handlers.

---

    Code
      nanonext:::launch_server(file.path(srv_yml_dir, "badport.yml"))
    Condition
      Error in `nanonext:::launch_server()`:
      ! `port` must be a scalar integer between 0 and 65535.

---

    Code
      nanonext:::launch_server(file.path(srv_yml_dir, "host.yml"), host = "http://127.0.0.1")
    Condition
      Error in `nanonext:::launch_server()`:
      ! `host` must not include a URL scheme, found `http://127.0.0.1`.

---

    Code
      nanonext:::launch_server(file.path(srv_yml_dir, "ctorint.yml"))
    Condition
      Error in `constructor_handlers()`:
      ! `constructor` must be a path to an R file.

---

    Code
      nanonext:::launch_server(file.path(srv_yml_dir, "ctorvec.yml"))
    Condition
      Error in `constructor_handlers()`:
      ! `constructor` must be a path to an R file.

---

    Code
      nanonext:::launch_server(file.path(srv_yml_dir, "empty.yml"))
    Condition
      Error in `nanonext:::launch_server()`:
      ! `settings` did not produce any handlers.

---

    Code
      nanonext:::launch_server(file.path(srv_yml_dir, "hosttype.yml"))
    Condition
      Error in `nanonext:::launch_server()`:
      ! `host` must be a scalar string.

---

    Code
      nanonext:::launch_server(file.path(srv_yml_dir, "hostparse.yml"))
    Condition
      Error in `value[[3L]]()`:
      ! unable to parse `http://[::1:8080` as a valid url.

---

    Code
      nanonext:::launch_server(file.path(srv_yml_dir, "badport.yml"))
    Condition
      Error in `nanonext:::launch_server()`:
      ! `port` must be a scalar integer between 0 and 65535.

---

    Code
      nanonext:::launch_server(file.path(srv_yml_dir, "host.yml"))
    Condition
      Error in `nanonext:::launch_server()`:
      ! `port` must be a scalar integer between 0 and 65535.

# launch_server validates and serves a TLS configuration

    Code
      nanonext:::launch_server(file.path(srv_yml_dir, "badtls.yml"))
    Condition
      Error in `tls_args()`:
      ! `options$tls` does not accept: bogus.

---

    Code
      nanonext:::launch_server(file.path(srv_yml_dir, "tlsstr.yml"))
    Condition
      Error in `tls_args()`:
      ! `options$tls` must be a list of arguments to `tls_config()`.

---

    Code
      nanonext:::launch_server(file.path(srv_yml_dir, "tlsbadport.yml"))
    Condition
      Error in `nanonext:::launch_server()`:
      ! `port` must be a scalar integer between 0 and 65535.

