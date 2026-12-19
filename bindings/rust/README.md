# Kinetic Rust FFI Bindings

Safe Rust bindings wrapping the clean-room `kinetic_c.h` C99 ABI (`kinetic_core` / `kinetic_shared`).

## Linking

Build Kinetic first via CMake:

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Then pass the library search path when building a downstream binary crate that depends on `kinetic-board`:

```bash
RUSTFLAGS="-L /path/to/kinetic/build -l kinetic" cargo test
```
