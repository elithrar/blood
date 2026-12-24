# Build targets

Pass a short name or target triple to `--target` on `blood build`, `blood run` or `blood profile`.
LLVM targets are defined in `TARGET_PROFILES` in
[`compiler/codegen/target_profile.blood`](../compiler/codegen/target_profile.blood) and unified with
direct backends (such as `mcs51`) through `BuildTarget` and `TargetCapabilities` in
[`compiler/drive_core/target.blood`](../compiler/drive_core/target.blood).

## Supported targets

| Short name | Canonical target / triple | Outputs (`--emit`) | Status |
| --- | --- | --- | --- |
| `macos-arm64` | `aarch64-apple-darwin` | `exe`, `cdylib`, `staticlib`, `dylib`, `ir` | Tested in CI (macOS 15); release binary |
| `macos-x64` | `x86_64-apple-darwin` | `exe`, `cdylib`, `dylib`, `ir` | Cross-compile only (no `staticlib`, no CI runner) |
| `linux-x64` | `x86_64-unknown-linux-gnu` | `exe`, `cdylib`, `staticlib`, `dylib`, `ir` | Tested in CI (Ubuntu 24.04); release binary |
| `linux-arm64` | `aarch64-unknown-linux-gnu` | `exe`, `cdylib`, `staticlib`, `dylib`, `ir` | Release CI (cross-built and QEMU-smoked) |
| *(triple only)* | `x86_64-unknown-linux-musl` | `exe`, `cdylib`, `staticlib`, `dylib`, `ir` | Cross-compile (needs `musl-dev` or `BLOOD_MUSL_SYSROOT`) |
| *(triple only)* | `aarch64-unknown-linux-musl` | `exe`, `cdylib`, `staticlib`, `dylib`, `ir` | Cross-compile (needs `musl-dev` or `BLOOD_MUSL_SYSROOT`) |
| `windows-x64` | `x86_64-pc-windows-msvc` | `exe`, `cdylib`, `dylib`, `ir` | Experimental; tested in CI (`windows.yml`) |
| `windows-arm64` | `aarch64-pc-windows-msvc` | `exe`, `cdylib`, `dylib`, `ir` | Experimental, cross-compile only (ABI checks only) |
| `wasm32-unknown` | `wasm32-unknown-unknown` | `exe`, `cdylib`, `ir` | Tested in CI (`ui-preview`); needs `wasm-ld` |
| `wasm32-wasi` | `wasm32-wasip1` | `exe`, `cdylib`, `ir` | Cross-compile (no syscalls linked); needs `wasm-ld` |
| `ios-arm64` | `arm64-apple-ios17.0` | `staticlib`, `ir` | Cross-compile on macOS (Xcode SDK) |
| `ios-sim-arm64` | `arm64-apple-ios17.0-simulator` | `staticlib`, `ir` | Cross-compile on macOS (Xcode SDK) |
| `maccatalyst-arm64` | `arm64-apple-ios17.0-macabi` | `staticlib`, `ir` | Cross-compile on macOS (Xcode SDK) |
| `tvos-arm64` | `arm64-apple-tvos17.0` | `staticlib`, `ir` | Cross-compile on macOS (Xcode SDK) |
| `tvos-sim-arm64` | `arm64-apple-tvos17.0-simulator` | `staticlib`, `ir` | Cross-compile on macOS (Xcode SDK) |
| `visionos-arm64` | `arm64-apple-xros1.0` | `staticlib`, `ir` | Cross-compile on macOS (Xcode SDK) |
| `visionos-sim-arm64` | `arm64-apple-xros1.0-simulator` | `staticlib`, `ir` | Cross-compile on macOS (Xcode SDK) |
| `watchos-arm64` | `arm64-apple-watchos26.0` | `staticlib`, `ir` | Cross-compile on macOS (Xcode SDK; 26.0+ only) |
| `watchos-sim-arm64` | `arm64-apple-watchos10.0-simulator` | `staticlib`, `ir` | Cross-compile on macOS (Xcode SDK) |
| `android-arm64` | `aarch64-unknown-linux-android28` | `exe`, `cdylib`, `dylib`, `ir` | Cross-compile (Android NDK API 28+, no `staticlib`) |
| `riscv32imac` | `riscv32imac-unknown-none-elf` | `exe`, `staticlib`, `ir` | Bare-metal RV32IMAC (`ilp32` soft-float); needs `ld.lld`; see [`riscv32.md`](riscv32.md) |
| `riscv32imafc` | `riscv32imafc-unknown-none-elf` | `exe`, `staticlib`, `ir` | Bare-metal RV32IMAFC (`ilp32f` hard-float `f32`); needs `ld.lld`; see [`riscv32.md`](riscv32.md) |
| `mcs51` | `mcs51` *(direct backend)* | `exe` (`.bin` / `.hex`) | Bare-metal 8051/8052 firmware; zero external tools; see [`mcs51.md`](mcs51.md) |

## Other accepted spellings

- **WebAssembly aliases:** `wasm32` maps to `wasm32-unknown-unknown`; `wasi` and `wasip1` map to `wasm32-wasip1`.
- **RISC-V bare-metal aliases:** `riscv32imac-none-elf` maps to `riscv32imac-unknown-none-elf`; `riscv32imafc-none-elf` maps to `riscv32imafc-unknown-none-elf`.
- **Linux triples:** Distribution vendor tokens from `clang -dumpmachine` (such as `x86_64-redhat-linux-gnu` or `x86_64-alpine-linux-musl`) are accepted, as are `amd64` and `arm64`.
- **Apple triples:** Omitting the OS version selects the floor shown above; versions below the floor are refused. `arm64_32`, `arm64e` and 32-bit Apple targets are not supported.
- **Android triples:** `android` defaults to API 28; `android<N>` is accepted for `N >= 28`. Set `ANDROID_NDK_HOME`, `ANDROID_HOME` or `BLOOD_CC` when linking.

## Notes

- `staticlib` is supported for arm64 Apple slices, Linux ELF (glibc and musl), and bare-metal ELF (`riscv32imac`, `riscv32imafc`) targets; Windows, WebAssembly, Android and `mcs51` do not build static archives.
- Bare-metal ELF executables (`riscv32imac`, `riscv32imafc`) accept `--linker-script PATH` to override Blood's built-in QEMU `virt` RAM script and link directly via LLVM `ld.lld` (set `BLOOD_LD` if `ld.lld` is not on `PATH`).
- Apple app targets (iOS, Mac Catalyst, tvOS, visionOS and watchOS) build static archives only when linking (`--emit staticlib`); `--emit ir` also works.
- `dylib` is a hot-reload image paired with a native host built with `--export-rt`.
- See [`riscv32.md`](riscv32.md) for bare-metal RISC-V, [`mcs51.md`](mcs51.md) for MCS-51 (8051), [`guide/ffi.md`](guide/ffi.md) for C library, Apple SDK and WebAssembly details, and [`windows-bootstrap.md`](windows-bootstrap.md) for building on Windows.
