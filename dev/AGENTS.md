# AGENTS.md

nanonext is an R package backed primarily by C. It wraps NNG for
messaging, asynchronous I/O, HTTP/WebSocket servers, and distributed
computing.

## Development

``` bash
# Install from source
R CMD INSTALL .

# Run tests against the installed package
Rscript -e 'testthat::test_local(load_package = "installed")'

# Run full CRAN checks
R CMD build . && R CMD check nanonext_*.tar.gz

# Generate roxygen2 documentation
Rscript -e 'devtools::document()'

# Precompile pkgdown articles
Rscript dev/vignettes/precompile.R
```

- After C or R changes, reinstall the package and restart the R session
  before tests. A loaded DLL masks source changes.
- If `NOT_CRAN` is unset, tests include child processes, fixed ports,
  and local servers. Set `NOT_CRAN=false` for the CRAN subset.
- Do not use `devtools::test()`. Its `load_all()` namespace can differ
  from the installed package loaded by child `Rscript` processes.
- Tests use testthat edition 3. Error snapshots live in
  `tests/testthat/_snaps/`, and CRAN does not compare messages.
- Edit article sources in `dev/vignettes/_*.Rmd`, never generated files
  in `vignettes/`. Precompile articles before building the pkgdown site.
  `vignettes/` is excluded from R package builds.

## Source Conventions

- Define the compilation-unit macro before including `src/nanonext.h`.
  Examples are `NANONEXT_PROTOCOLS`, `NANONEXT_HTTP`, and
  `NANONEXT_TLS`.
- Use `rnng_` for registered `.Call` functions and `nano_` for internal
  C functions and types.
- Use snake_case in R code and a leading dot for internal R functions.
- Return NNG errors as values unless an R error is required.
  `mk_error(xc)` creates an `errorValue`. `ERROR_RET(xc)` returns it,
  and `ERROR_OUT(xc)` raises an R error.

## Threading and Memory

- NNG callbacks run on background threads. Never call the R API from
  these threads.
- Schedule R callbacks on the main thread through `later`. The `eln2`
  pointer set by `nano_load_later()` is the bridge.
- This rule applies to promise resolution, WebSocket callbacks, and HTTP
  streaming callbacks.
- S3 objects store tagged external pointers in pairlists: `CAR` is the
  pointer, `CDR` is protected data, and `TAG` is the type symbol.
- Symbols are defined in `src/init.c`. Validate pointers with
  `NANO_PTR_CHECK(x, tag)` and release C resources in finalizers.
- Protect R objects referenced by C with `nano_PreserveObject()` and
  `nano_ReleaseObject()`. These functions use the `nano_precious`
  environment.

## Build System

- `configure` detects system `libnng` \>= 1.12.3 and `libmbedtls` \>=
  3.0.0. Otherwise, bundled sources compile directly into `nanonext.so`
  or `nanonext.dll`.
- Set `NANONEXT_LIBS=1` to force bundled libraries. `INCLUDE_DIR` and
  `LIB_DIR` control dependency paths.
- Do not add a cmake build dependency. The vendoring tools use cmake
  only to verify source lists.
- `tools/*.list` files are the authoritative object lists. Run
  `tools/generate_makevars.sh` after changing them.
- Never hand-edit generated `src/Makevars*` files or `src/stub.c`.
  Windows uses static Makevars files without a configure step.
- Use `tools/update_nng.sh` and `tools/update_mbedtls.sh` to re-vendor
  pinned releases. Their `--verify` option detects source-list drift.
- Keep `tools/patch_nng.sh` and `tools/patch_mbedtls.sh` idempotent.
  These patches suppress diagnostics that fail CRAN compiled-code
  checks.
- Keep bundled symbols hidden through `PKG_CFLAGS = $(C_VISIBILITY)` and
  `$(ALL_CFLAGS)`.

### Unsupported Platforms

- If bundled NNG is required on a non-POSIX target, `configure`
  generates a stub package. It installs and loads, but its functions
  raise R errors.
- The platform probe intentionally checks header compilation only.
  WebAssembly and Emscripten provide these headers and must use the real
  build.
- Do not broaden the stub probe. A broken compiler must fail the real
  build instead of silently producing a stub.
