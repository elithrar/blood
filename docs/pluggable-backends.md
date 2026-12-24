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

## How it works

1. **Resolve & verify:** `blood` resolves the backend source (`.Path`, `.Workspace`, `.Blood`, or `.Git`), loads its `package.blood`, and enforces Blood's capability ceiling before compiling it.
2. **Content-addressed host build:** `blood` hashes the backend's sources, `package.lock`, any locally staged `backend_sdk` sources, and the active compiler emitter identity with BLAKE3, compiling the backend once into `<db>/backends/<name>-<hash16>/backend`. Subsequent builds hit the cache immediately.
3. **Describe handshake:** `blood` spawns the cached backend binary over a piped `"BLBK"` framed `bind.Pack` channel (`WireRequest.Describe`) and validates its `TargetDescriptor` (`ptr_bits`, `endian`, `default_ext`, `supported_formats`, `BackendCapabilities`, `run_refusal`).
4. **Frontend check & BIR projection:** Blood's full parser, resolver, type checker, ownership checker, effect checker, and monomorphizer run normally on your program, producing a checked `ClosedBundle`. When `TargetDescriptor.wants_ir` is true, `blood` projects checked BIR into the versioned `backend_sdk.IrProgram` wire IR (`IR_SCHEMA_VERSION = 1`).
5. **Emit & atomic write:** `blood` sends `WireRequest.Compile`, validates every returned `Artifact` suffix against path traversal and duplicates before touching disk, and writes primary and sidecar artifacts atomically.

## Writing a backend with `pkg/backend_sdk`

[`pkg/backend_sdk`](../pkg/backend_sdk/) is a pure-Blood, sans-I/O SDK (`caps: []`, zero `unsafe`) shared by the compiler driver and external backends so wire types never drift.

A backend package declares `caps: [.Stdio]`, depends on `backend_sdk` (`caps: []`), implements `backend_sdk.Backend` (`describe` and `compile`), and connects stdin/stdout with `backend_sdk.handle_frame`:

```blood
Package {
    name: "my_backend"
    src: "."
    entry: "my_backend.main"
    caps: [.Stdio]
    deps: [
        Dep { name: "backend_sdk", caps: [] }
    ]
}
```

```blood
namespace my_backend;

fn main() -> u8 needs { std.sys.Stdio } {
    let input = match (try std.sys.Stdio.read_all_bytes(backend_sdk.MAX_FRAME_BYTES)).ok() {
        Option.Some(b) => b
        Option.None => return 1u8
    }
    let reply = backend_sdk.handle_frame(MyBackend {}, input.view_of())
    let _ = try std.sys.Stdio.write_out(reply.view_of())
    0u8
}
```

Use `blood map backend_sdk --docs` to inspect the full `IrProgram`, `TargetDescriptor`, `CompileRequest`, and `CompileOutput` APIs.

## Security and trust boundaries

- **Default-deny capabilities:** Omitting `caps` on a `Backend { ... }` entry grants `[.Stdio]` only (stdin/stdout IPC pipe — zero filesystem, network, process, or environment access). Backends that omit `caps: [...]` in their own `package.blood` are refused so implicit host authority can never leak in.
- **No transitive escalation:** `verify_backend_manifest` checks `mf.caps`, `mf.deps[*].caps`, `mf.grants[*].caps`, `mf.ffi`, and transitive `allow_ffi`/`allow_callbacks` against the ceiling approved on `Backend { ... }`.
- **Sanitized child process:** Backends run out-of-process with an empty environment (`env: []`) unless `.Env` or `.Process` is explicitly approved, bounded IPC frame sizes (`MAX_FRAME_BYTES`), and hard RPC deadlines.
- **Compiler-owned disk writes:** Backends return artifact bytes over IPC; `blood` itself validates suffixes (`artifact_suffix_ok`) and writes outputs atomically.
- **Honest limit:** Blood's static capability check enforces every `needs {}` inside pure Blood code (`allow_ffi: false`), and out-of-process execution isolates crashes and host env vars. OS-level syscall sandboxing (seccomp/pledge/Seatbelt) is not yet wrapped around `allow_ffi: true` backends; granting `allow_ffi: true` remains trusted native code.
