# Building for the MCS-51

This branch adds an experimental `mcs51` architecture to `blood build`. It
targets the classic 8051 instruction set and compatible parts with up to
64 KiB of code space. There is no operating system, runtime, assembler,
LLVM backend or C toolchain on the target. The host compiler is built in
the usual way.

## Build this compiler

Start with the [seed](../.github/release/seed.json) for your platform and
the [host build prerequisites](../README.md#get-started). From a fresh
checkout of this branch, create a compiler and standard library store that
belong to the same build. Use a new directory outside the checkout.

```sh
toolchain=$(mktemp -d)
blood load --stage-only .
blood build --dev blood.drive.main -o "$toolchain/blood"
"$toolchain/blood" build --std-store "$toolchain/std-store"
export BLOOD_STD_STORE="$toolchain/std-store"
export PATH="$toolchain:$PATH"
```

Use the [standalone UART example](../examples/mcs51/README.md) to try it.
Copy the example outside the compiler workspace so it has its own package
and store.

```sh
cp -R examples/mcs51 "$toolchain/demo"
cd "$toolchain/demo"
blood load .
blood build --target mcs51 hello.blood -o hello.hex
blood build --target mcs51 hello.blood -o hello.bin
```

Each build emits a complete image, including erased bytes (`FF`), plus a
text map beside it. The output extensions `.hex` and `.ihx` select Intel
HEX with checksums. Other extensions select raw bytes. Omit `-o` for
`hello.bin` in the current directory. Code starts at address 0. A map entry records the PC, bytes,
target if any, and 1-based line number. Line 0 indicates compiler startup
or a vector. A single statement can own several instructions.

## Writing a program

```blood
namespace blink;

pub struct Device {
    pub port: u8
    pub ticks: u8
}

pub const SFR_port: u8 = 0x90
pub const IRAM_ticks: u8 = 0x21
pub const MCS51_ROM_SIZE: u32 = 4096

pub fn main(mut hw: Device) {
    hw.ticks = 0
    hw.port = 42
}
```

Here `hw.port` is P1 and `hw.ticks` is an internal RAM byte. The compiler
resolves a `Device` parameter to those addresses at compile time. It costs
no RAM or argument-passing instructions. Functions can also take ordinary
unsigned arguments and return a scalar. Place one or more checked `.blood`
files in the firmware package; `blood build --target mcs51` checks and lowers
every sibling `.blood` source unit in the entry's directory (excluding
`package.blood`, `workspace.blood` and `*_tests.blood`) through the
[instruction selector and absolute linker](../compiler/mcs51/). A changed or
rejected source file fails the build.

The supported subset includes `bool`, `u8`, `u16`, `u32`, assignments, locals,
calls, comparisons, short-circuit conditions, `if`, `match` (with literals,
constants, `|`, `_` and guards), `while`, integer operations and conversions.
Prefer explicit widths on locals, literals and conversions.
Checked overflow, invalid shifts, bounds failures and divide by zero enter
a local trap loop. `@overflow(wrap)` selects modular arithmetic and masked
shift counts. Constant nibble shifts (`<< 4` / `>> 4`) and wrapping byte
multiplies by 2 or 16 lower to `ADD A,ACC` or `SWAP A` without touching `B`.
Division by zero still traps.

Use ordinary `/` and `%` for unsigned division. With a nonzero byte divisor,
`DIV AB` handles the high byte and supplies the remainder for the remaining
8 bits of a `u16` or 24 bits of a `u32`. For example, `total / count.to_u32()`
keeps the remainder in a register when `count` is a `u8`. The same applies to
constants from 1 through 255. A wider variable gets a runtime check. At 256
or above, the top quotient byte is zero and the loop uses the full divisor.

For adjacent byte assignments such as `hw.q = hw.n / hw.d` followed by
`hw.r = hw.n % hw.d`, one `DIV AB` supplies both results. This applies to
unchanged inputs in ordinary RAM and byte constants. Port and special
register reads stay separate, as do assignments that overwrite an input
before the remainder expression.

Named `[u8; N]` and `[u16; N]` array literals live in flash. Index them with
`samples[i.to_u64()]` for a byte or word index. A literal `const` string is
stored as UTF-8 bytes without a trailing NUL. Read it with `MESSAGE.byte(i.to_u64())`
and use `MESSAGE.len` for its byte length. Locals and RAM words are
little-endian. `MCS51_BIG_ENDIAN: bool = true` selects big-endian words in
flash. A scalar constant can use a literal or an earlier constant.

## Device and interrupt model

| Declaration | Meaning |
| --- | --- |
| `MCS51_MODEL: u16` | 8051 by default. 8052 adds Timer 2 SFRs, its vector and upper stack RAM. |
| `MCS51_EXTRA_SFR: [u8; N]` | Additional vendor register addresses from 80h to FFh. The board defines their behavior. |
| `MCS51_ROM_SIZE: u32` | Image capacity in bytes, at most 65,536. |
| `MCS51_PACK: bool` | When `true`, place unpinned functions and ROM tables into free gaps around `AT_` regions, keeping PC-relative tables near their readers. |
| `IRAM_name: u8` | Direct internal RAM address for a scalar field. |
| `SFR_name: u8` | Peripheral byte address. Compiler scratch registers are reserved in managed code. |
| `BIT_name: u8` | Bit address for a boolean. 00h–7Fh map to bits in RAM 20h–2Fh. Higher addresses select bit-addressable SFRs. |
| `MCS51_SCRATCH: u8` | First byte for static argument, result and temporary slots, default 30h. |
| `MCS51_STACK: u8` | Initial stack pointer, default 5Fh. Pushes grow upwards. |
| `AT_name: u16` | Absolute start of a routine or flash array. The linker checks capacities and overlaps. |

In the default managed mode the compiler jumps from reset through stack
setup to `main`. Returning parks the CPU in a self-jump. Set each peripheral
mode and enable bit in your program. RAM power-up contents are unspecified.

The handlers `on_int0`, `on_timer0`, `on_int1`, `on_timer1`, `on_serial` and,
on the 8052, `on_timer2` are optional. Each accepts an optional `Device` and
returns unit. Handler entry saves PSW, A, B and DPTR. Return restores them
and issues RETI. Unused vectors return immediately. The compiler checks
managed call depth including two interrupt levels. Static frames rule out
recursion and concurrent reuse by foreground and interrupt code. Shared
peripheral data and multi-byte accesses still need application-level
synchronization.

The following optional service accesses the external data bus or code bus.
Declare only the operations you use. The compiler checks their signatures.
For a managed entry that needs this service, use `reset` in place of
`main`. Blood checks `main` as a host root, which requires a service layer.
The managed startup, stack and interrupt rules still apply to `reset`.

```blood
pub service MCS51 {
    fn xread(address: u16) -> u8
    fn xwrite(address: u16, data: u8)
    fn code_byte(base: u16, offset: u8) -> u8
    fn table_address(table: [u8]) -> u16
    fn word_table_address(table: [u16]) -> u16
}

pub fn reset() needs { MCS51 } {
    MCS51.xwrite(0x1001, MCS51.xread(0x1000))
}
```

## Explicit register layout

Timing-sensitive programs can set `MCS51_EXPLICIT: bool = true` and define
`reset` instead of `main`. These programs own the stack pointer, bank
selection, context saves and interrupt returns. A vector handler needs
its matching `AT_` address. `REG_name: u8` binds the field to an index in
the active register bank. A `u16` can span two adjacent registers. ACC,
PSW, B and DPTR are available through SFR bindings. These resources and
flags are also used in expression lowering. Inspect the listing for
clobbers before relying on their values across expressions.

Declare the needed operations of the [MCS51 service](../compiler/mcs51/peripherals.blood)
for carry arithmetic, indirect RAM, register exchange, stack operations,
bus access, single-cycle delays and interrupt completion. Explicit unit
tail calls that forward only the device become branches or fall through.
The linker widens calls and conditional branches when necessary. The
optional `MCS51_LONG_SITES` and `MCS51_RELATIVE_SITES` arrays of code
addresses constrain transfer encodings for fixed layouts. Long sites can
also retain a two-byte immediate zero load. `MCS51_TABLE_CURSOR` names
a scratch register for a 256-word flash table indexed by a byte.

For a nearby code table, prefer symbolic `fn pc_byte(table: [u8], offset: u8) -> u8`
in `MCS51`. In explicit mode, `hw.acc = MCS51.pc_byte(WEIGHTS, hw.aux)` loads
the offset into `A`, emits `ADD A,#disp` when the table does not immediately
follow `MOVC` (omitting `ADD` when adjacent), and emits `MOVC A,@A+PC` (83h).
The linker computes `disp` after branch relaxation and rejects any table that
precedes `MOVC` or exceeds 8-bit reach (`disp + table.len - 1 > 255`). DPTR
stays untouched. Raw `fn code_after_pc(offset: u8) -> u8` remains available
for manual displacement control.

Use `MCS51.table_address(TABLE)` or `MCS51.word_table_address(TABLE)` to load
a linked ROM symbol's 16-bit address (emitting `MOV DPTR,#TABLE` directly when
assigned to `hw.code_base`), or `code_byte(base, offset)` for DPTR-indexed reads.

## Limits and checks

This is a freestanding source subset. It has no heap, general string
runtime, generics, runtime contracts, failure rows, host libraries, inline
assembly or host link flags. Only `build` dispatches to this backend. The
LLVM target profiles and `blood run` continue to describe host, native and
Wasm targets. Vendor peripherals, banking above 64 KiB and non-classic cycle
timings need separate device support.

Run `blood test compiler/mcs51/` in the compiler checkout. Verify the
emitted image on the selected simulator or device, including interrupt
latency, stack headroom and any device-specific register semantics.
