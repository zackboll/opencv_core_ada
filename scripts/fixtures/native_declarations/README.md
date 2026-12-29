# Native declaration fixture

A small Ada 2022 project for the declaration forms that the public API of
`main` does not use yet: operator functions, renamings, formal packages and
subprograms, and nested packages.

- `src/` compiles without warnings with GNAT 16.1.0 (`-gnatwa -gnatwe`).
- `native/api/` and `native/gnatdoc.log` are the unmodified output of GNATdoc
  26.0.0 (20260415). A few declarations are left undocumented so that the log
  holds real diagnostics for each form.
- `native/ali/` holds the compiler's cross-reference files.

Never edit `native/` by hand. After changing `src/`, regenerate and review:

```sh
alr exec -- sh scripts/fixtures/native_declarations/regenerate.sh /tmp/fixture
```

Then replace `native/` with `/tmp/fixture/native`.
`scripts/test_native_declarations.py` repeats this whenever the pinned
GNATdoc is installed and compares the result byte for byte.

The fixture is not part of the library, its projects or the published site.
