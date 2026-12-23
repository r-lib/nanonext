# write_cert() rejects invalid input

    Code
      write_cert(cn = "")
    Condition
      Error in `write_cert()`:
      ! `cn` must not be an empty string

---

    Code
      write_cert(valid = "2030")
    Condition
      Error in `write_cert()`:
      ! `valid` must be a date-time in 'yyyymmddhhmmss' format

---

    Code
      write_cert(valid = "20301331235959")
    Condition
      Error in `write_cert()`:
      ! `valid` must be a date-time in 'yyyymmddhhmmss' format

# invalid `version` values are errors

    Code
      tls_config(version = "1.1")
    Condition
      Error in `tls_config()`:
      ! `version` must be "1.2", "1.3", or c("1.2", "1.3")

