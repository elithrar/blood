# Pluggable external backends

Built-in targets backed by LLVM (`macos-*`, `linux-*`, `windows-*`, `wasm32-*`, Apple app slices, `android-arm64`) stay built into `blood`. For non-LLVM or specialized targets (for example 8-bit microcontrollers such as Intel 8051 / MCS-51, Linux eBPF, retro CPUs, or custom bytecode VMs), a project can plug in an external compiler backend written in Blood.

## Declaring a backend

Declare external backends in your local `package.blood` or `workspace.blood` using the same `DepSource` shapes as dependencies (`.Path`, `.Workspace`, `.Blood`, or `.Git`):

```blood
Package {
    name: "sensor_fw"
    entry: "sensor_fw.main"
    backends: [
        Backend {
            name: "mcs51"
            source: .Path { path: "../blood-backend-mcs51" }
        }
        Backend {
            name: "ebpf"
            source: .Git {
                url: "github:owner/blood-backend-ebpf@v0.1.0"
                hash: "blake3:..."
            }
        }
    ]
}
```

Then build with the standard CLI:

```sh
blood build --target mcs51                    # uses TargetDescriptor.default_ext (e.g. .bin)
blood build --target mcs51 -o firmware.hex    # format selected by extension
blood build --target ebpf -o prog.o
```

For one-off runs without editing a manifest, pass `--backend SPEC` alongside `--target NAME` (local path, `github:owner/repo[@ref]`, or Git URL):

```sh
blood build --target mcs51 --backend ../blood-backend-mcs51 -o firmware.bin
```

`backends:` declarations are honored from local checkout manifests only — fetched third-party dependencies cannot register compiler backends. External names must match `[a-z][a-z0-9_-]*` and cannot shadow any built-in LLVM target.

For a standalone compiler build, set `BLOOD_BACKEND_SDK` to the absolute path of this checkout’s `pkg/backend_sdk` when the SDK is outside the compiler installation. The SDK uses protocol version 1 and IR schema version 1. A source-only backend requests `wants_sources: true` and `wants_ir: false`. The driver checks the package and confirms that its sources still match before sending them. LLVM-specific CPU, frame-pointer, Wasm stack and non-default trap settings are refused on external targets.

## How it works

1. **Resolve, lock, & verify:** `blood` resolves the backend source (`.Path`, `.Workspace`, `.Blood`, or `.Git`), honors pinned `backends:` entries in `package.lock` (created by `blood pkg lock`, fetched by `blood pkg fetch`, updated via `blood pkg update [name]`, inspected via `blood pkg info <name>`, and fail-closed under `--frozen`), and enforces Blood's capability ceiling on the backend manifest and transitive local deps before compiling.
2. **Content-addressed host build:** `blood` hashes the backend's `.blood` files, `package.lock`, optional native FFI sources, transitive local `.Path`/`.Workspace` dependency trees, staged `backend_sdk` sources, and the active compiler emitter identity with BLAKE3, compiling inside an isolated per-process store into `<db>/backends/<name>-<hash32>/backend`.
3. **Describe handshake (cached when pure):** `blood` spawns the cached backend binary over a piped `"BLBK"` framed `bind.Pack` channel (`WireRequest.Describe`) and validates its `TargetDescriptor` (`ptr_bits`, `endian`, `default_ext`, `supported_formats`, `BackendCapabilities`, `run_refusal`). Pure backends (`caps ⊆ [.Stdio]`, `!allow_ffi`) cache `TargetDescriptor` at `describe.pack`.
4. **Frontend check, 16/32/64-bit layout, & full BIR projection:** Blood's full parser, resolver, type/ownership/effect checker, and monomorphizer run normally — using `PtrWidth.B16` when `desc.ptr_bits <= 16` so `size_of`/`align_of` and `@repr(C)` layouts match 16-bit targets. Concrete `@backend(...)` functions in the entry namespace (e.g. hardware ISRs or secondary eBPF ELF sections) are preserved as link roots alongside `entry`. When `wants_ir` is true, `blood` projects checked BIR (structs, tuples, arrays, enums, places/projections, `mut` params, `AddrOf`, `CheckBounds`, constants, folded `TypeSize`, transitive called pure `std` helpers, and pass-through `@backend(...)` attributes) into canonical, versioned `backend_sdk.IrProgram` (`IR_SCHEMA_VERSION = 1`).
5. **Emit, authenticated build receipts, & daemon:** Pure backends key authenticated build receipts under `<db>/backends/receipts/<blake3>` so warm and `--frozen` builds replay byte-identical primary and sidecar artifacts without spawning the backend subprocess, preserving output mtimes. External builds also run natively through `BLOOD_DAEMON=1`.

IR v1 represents a proved range conversion as a bitcast of the same underlying unsigned scalar. It reports a runtime-checked range conversion as `IrInst.Unsupported` (`Cast(RangeChecked)`). Backends must reject unsupported instructions to avoid dropping required checks.

## Pass-through `@backend(...)` attributes

Attach target-specific metadata to `fn`, `const`, `struct`, or `enum` items using repeatable `@backend(...)` attributes with literal key/value pairs, bare flags, or a leading literal:

```blood
@backend(sfr: 0x90)             priv fn write_p1(v: u8) { let _ = v }
@backend(interrupt: 1)          pub fn timer0_isr() { write_p1(0x5Au8) }
@backend(section: "xdp", license: "Dual BSD/GPL")
pub fn xdp_classify(ctx: u64) -> u64 { ... }
```

## Writing a backend with `pkg/backend_sdk`

[`pkg/backend_sdk`](../pkg/backend_sdk/) is a pure-Blood, sans-I/O SDK (`caps: []`, zero `unsafe`) shared by the compiler driver and external backends so wire types never drift.

A backend package declares `caps: [.Stdio]`, depends on `backend_sdk` (`caps: []`), implements `backend_sdk.Backend` (`describe` and `compile`), and connects stdin/stdout with `backend_sdk.handle_frame`:

```blood
Package {
    name: "my_backend"
    src: "."
    entry: "my_backend.main"
    caps: [.Stdio]
    deps: [Dep { name: "backend_sdk", caps: [] }]
}
```

Use `blood map backend_sdk --docs` to inspect `IrProgram`, `IrInst`, `IrAttr`, `TargetDescriptor`, `CompileRequest`, and `CompileOutput`.

## Security and trust boundaries

- **Default-deny capabilities:** Omitting `caps` on `Backend { ... }` grants `[.Stdio]` only (zero filesystem, network, process, or env access). Backends omitting `caps: [...]` in `package.blood` are refused.
- **No transitive escalation:** `verify_backend_manifest` checks `mf.caps`, `mf.deps[*].caps`, `mf.grants[*].caps`, `mf.ffi`, and `allow_ffi`/`allow_callbacks` against the ceiling approved on `Backend { ... }`, and `validate_locked_backends` enforces pins and ceilings before network fetches.
- **Sanitized child process & compiler-owned writes:** Backends run out-of-process with `env: []` (unless `.Env`/`.Process` is granted), bounded IPC frames (`MAX_FRAME_BYTES`), hard wall-clock deadlines, and symlink-free staging; `blood` validates every returned `Artifact` suffix (`artifact_suffix_ok`) and writes outputs atomically.
- **Honest limit:** Blood's static capability check enforces every `needs {}` inside pure Blood code (`allow_ffi: false`). OS-level syscall sandboxing (seccomp/pledge/Seatbelt) is not yet wrapped around `allow_ffi: true` backends; `allow_ffi: true` remains trusted native code.
