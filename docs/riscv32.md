# Building for bare-metal 32-bit RISC-V (`riscv32imac` & `riscv32imafc`)

Blood supports cross-compiling bare-metal 32-bit RISC-V ELF executables and C-linkable static archives from macOS and Linux hosts with no external cross-GCC toolchain, using Blood's LLVM backend and LLVM `ld.lld`.

## Supported targets

| Short name | Canonical triple | ISA & ABI | ELF flags | Typical hardware |
| --- | --- | --- | --- | --- |
| `riscv32imac` | `riscv32imac-unknown-none-elf` | `RV32IMAC` / `ilp32` (soft-float) | `0x1` (`RVC`) | ESP32-C6, ESP32-C5, ESP32-H2, ESP32-C3, RP2350 (Hazard3) |
| `riscv32imafc` | `riscv32imafc-unknown-none-elf` | `RV32IMAFC` / `ilp32f` (hard-float `f32`) | `0x3` (`RVC`, single-float ABI) | ESP32-P4, CH32V307, GD32VF103, QEMU `virt` |

Both short names (`riscv32imac`, `riscv32imafc`), 3-part triples (`riscv32imac-none-elf`, `riscv32imafc-none-elf`), and canonical 4-part triples (`riscv32imac-unknown-none-elf`, `riscv32imafc-unknown-none-elf`) are accepted by `blood build --target`.

## Host prerequisites

- **Linux:** LLVM 18+ `libLLVM` (or `clang`) and `ld.lld` (`sudo apt install lld clang`, plus `qemu-system-riscv32` for emulation).
- **macOS:** `brew install llvm lld` (and `brew install qemu` for emulation). Apple's Xcode `clang` and `ld64` omit the RISC-V backend and `ld.lld`; put Homebrew's LLVM/lld on `PATH` or set `BLOOD_LD=/path/to/ld.lld`.

## Building and running in QEMU

```sh
# Soft-float (RV32IMAC / ilp32)
blood build --target riscv32imac -o app-imac.elf
qemu-system-riscv32 -M virt -bios none -nographic -kernel app-imac.elf

# Hard-float (RV32IMAFC / ilp32f)
blood build --target riscv32imafc -o app-imafc.elf
qemu-system-riscv32 -M virt -bios none -nographic -kernel app-imafc.elf
```

Omitting `-o` writes `<entry>.elf` for executables and `lib<entry>.a` for `--emit staticlib`.
`blood run --target riscv32imac` (or `riscv32imafc`) is refused with guidance to build and run in `qemu-system-riscv32` or flash to hardware.

See [`examples/riscv32/`](../examples/riscv32/README.md) for a complete runnable QEMU `virt` firmware example (exercising heap/`Vec`/`str`, 64-bit integer div/mod, `f32`/`f64` math, and 64-bit atomics) and a `--emit staticlib --emit-header` C ABI interop example.

## Linker scripts (`--linker-script PATH`)

Executable links invoke `ld.lld --gc-sections -T <script>` directly. When neither `--linker-script PATH` nor a package `-T`/`--script` linker flag is given, Blood uses its built-in QEMU `virt` RAM linker script (`ORIGIN = 0x80000000`, `LENGTH = 128M`, 64 KiB stack).

To target real flash/SRAM board memory maps (such as ESP32-C6 or RP2350), pass your own script:

```sh
blood build --target riscv32imac --linker-script board.ld -o firmware.elf
```

Blood's default startup (`_start`) and freestanding allocator expect these linker symbols:

- `__global_pointer$` — RISC-V `gp` relaxation anchor (`.sdata + 0x800`)
- `__stack_top` — initial stack pointer (`sp`, 16-byte aligned)
- `__data_load`, `__data_start`, `__data_end` — `.data` LMA and VMA (copied when LMA != VMA for flash-to-RAM boot)
- `__tdata_load`, `__tdata_start`, `__tdata_end` — `.tdata` LMA and VMA (`tp` initialized to `__tdata_start`)
- `__tbss_start`, `__tbss_end` — `.tbss` VMA (zeroed at boot)
- `__bss_start`, `__bss_end` — `.bss` VMA (zeroed at boot)
- `__blood_heap_start`, `__blood_heap_end` — RAM bounds for Blood's freestanding segregated-fit allocator

## Runtime hooks and standalone builtins

- **Weak `_start`** (`.text.init`, executable builds only): initializes `gp`, `sp`, `tp`, copies `.data`/`.tdata`, zeroes `.tbss`/`.bss`, enables the hardware FPU (`mstatus.FS` + `fscsr zero`) on `riscv32imafc`, calls `main(0, null)`, and hands the exit code to `__blood_bare_metal_exit`. Board HALs or RTOS shims can supply a strong `_start` to take over reset initialization.
- **Weak `__blood_bare_metal_exit(int32_t code)`**: defaults to a `wfi` halt loop. Define a strong `__blood_bare_metal_exit` in a C board-support file (`c_sources`) to reset, enter deep sleep, or signal an emulator (e.g. QEMU's SiFive Test Finisher at `0x00100000`).
- **Standalone compiler-rt builtins (`weak hidden`)**: Blood emits pure-integer 64/128-bit div/mod, 64-bit atomics, IEEE-754 `f32`/`f64` soft-float arithmetic/conversions/`sqrt`/`trunc`/`floor`/`ceil`/`round`, and non-recursive byte-loop `memcpy`/`memmove`/`memset`. Standalone `ld.lld` links require zero external `libgcc.a`/`libm.a`/`libc.a`, while `weak hidden` linkage lets external C/RTOS libraries override any primitive and `--gc-sections` discards unused builtins.
- **64-bit atomics note:** RV32A provides hardware 32-bit atomics (`amo*.w`, `lr.w`/`sc.w`) but no 64-bit atomic instructions. Blood's built-in `__atomic_*_8` helpers use fenced single-hart sequences (`weak hidden`), matching single-core RV32 microcontrollers; SMP RV32 firmware can override them with a spinlock-guarded strong implementation.

## Embedding Blood in C/ESP-IDF/Pico-SDK firmware (`--emit staticlib`)

```sh
blood build --target riscv32imac --emit staticlib --emit-header mylib.h mylib -o libmylib.a
```

- Static archives (`RtMode.Library`) omit `_start` so the host C/RTOS startup owns the reset vector.
- `--emit-header PATH` emits a freestanding C11 header with exact `_Static_assert` size/alignment checks and no host runtime init hooks.
- Both `ilp32` (`riscv32imac`) and `ilp32f` (`riscv32imafc`) C aggregate calling conventions are implemented to match Clang/LLVM, including hardware FP register passing for 1-float, 2-float, and float+integer structs and 8-FPR/8-GPR exhaustion fallback on `ilp32f`.
