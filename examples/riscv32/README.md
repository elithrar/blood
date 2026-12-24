# Bare-metal 32-bit RISC-V (`riscv32imac` & `riscv32imafc`)

This folder shows two ways to target bare-metal 32-bit RISC-V microcontrollers and SoCs (ESP32-C6, ESP32-C5, ESP32-H2, ESP32-C3, RP2350 Hazard3, GD32VF103, CH32V307, ESP32-P4) from macOS or Linux with no cross-GCC toolchain:

1. **Standalone bare-metal executable** (`main.blood` + `bsp_virt.c`) linked directly with `ld.lld` using Blood's built-in QEMU `virt` RAM linker script (or your own board script via `--linker-script PATH`).
2. **Static library + generated C11 header** (`staticlib/lib.blood` + `staticlib/caller.c`) for embedding Blood modules inside an existing C/ESP-IDF/Pico-SDK/Zephyr firmware project.

## Prerequisites

- **Linux:** `clang` + `lld` + `qemu-system-riscv32` (for running locally in QEMU).
- **macOS:** `brew install llvm lld qemu` (Apple's Xcode `clang`/`ld64` does not include the RISC-V backend or `ld.lld`; put Homebrew LLVM/lld on `PATH` or set `BLOOD_LD`).

## 1. Build and run the bare-metal executable in QEMU

Soft-float (`RV32IMAC` / `ilp32` — ESP32-C6, ESP32-C5, ESP32-H2, ESP32-C3, RP2350 Hazard3):

```sh
blood build --target riscv32imac examples/riscv32/main.blood -o /tmp/rv32-imac.elf
qemu-system-riscv32 -M virt -bios none -nographic -kernel /tmp/rv32-imac.elf
```

Hard-float (`RV32IMAFC` / `ilp32f` — ESP32-P4, CH32V307, GD32VF103, QEMU `virt` with FPU):

```sh
blood build --target riscv32imafc examples/riscv32/main.blood -o /tmp/rv32-imafc.elf
qemu-system-riscv32 -M virt -bios none -nographic -kernel /tmp/rv32-imafc.elf
```

Pass `--linker-script path/to/board.ld` when linking for a real board's flash/SRAM map instead of the default QEMU `virt` RAM layout (`0x80000000`).

## 2. Build a static library (`--emit staticlib --emit-header`) and link from C

```sh
blood build --target riscv32imafc --emit staticlib --emit-header /tmp/rv32lib.h \
    examples/riscv32/staticlib/lib.blood -o /tmp/librv32lib.a
```

See [`docs/riscv32.md`](../../docs/riscv32.md) for the linker-script symbol contract, weak hook overrides (`_start`, `__blood_bare_metal_exit`), and ABI details.
