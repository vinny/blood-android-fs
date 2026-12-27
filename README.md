# blood-android-fs

Android runtime file permissions and Storage Access Framework (SAF) bindings for [Blood](https://github.com/anomalyco/blood).

The goal is to keep the public API, state types, error handling, and tests in pure Blood (no `std.Unsafe`, no host capabilities in the core package) while isolating the unavoidable JNI/Activity calls behind a minimal C shim in a later phase.

## Status

**Phase 1 (pure Blood core + mock layer) is complete.**

Currently included:
- `package.blood` — package manifest with `caps: []`
- `src/types.blood` — `Permission`, `PermissionStatus`, `PollStatus`, `FsErrorKind`, `FsError`, and ABI integer conversion helpers
- `src/service.blood` — `AndroidFs` effect service and `check`, `request`, `poll`, and `has_permission` helpers
- `src/mock.blood` — stateful in-memory `AndroidFs.Mock` layer for running tests without Android
- `tests/permission_flow_test.blood` — tests covering granted, denied-then-granted, permanently denied, pending/concurrent requests, uninitialized bridge, and invalid request codes

Planned next phases:
- **Phase 2:** Minimal C/JNI bridge (`native/`) and `extern service` live layer (`src/ffi.blood`, `src/live.blood`)
- **Phase 3:** Minimal Android `NativeActivity` demo app and device testing
- **Phase 4:** Binary size, JNI latency, cold start, and memory benchmarks

## Requirements

- Blood `v0.0.25` (see [anomalyco/blood](https://github.com/anomalyco/blood/releases))
- On Windows, Clang 16+, `lld-link`, MSVC C++ Build Tools, and a Windows SDK (tested with LLVM `23.1.7`, VS 18 BuildTools, Windows SDK `10.0.26100.0`)

## Running checks and tests

```sh
blood check
blood test
```

No Android SDK, NDK, emulator, or device is needed for Phase 1.

## Limitations

### Project limitations
- Only Phase 1 (pure Blood types, service contract, mock layer, and PC unit tests) is implemented so far.
- There is no real Android JNI bridge, `NativeActivity` stub, or `SAF_OPEN_DOCUMENT` file-descriptor flow yet.
- `Permission.SafOpenDocument` is reserved in the enum (ID `10`) for upcoming SAF work.

### Blood limitations (v0.0.25)
- **Pre-alpha:** Blood is `v0.0.x` with no backwards compatibility guarantee before `1.0`. Syntax, `std`, and compiler behavior may change across releases.
- **Windows support is experimental:** Blood on `x86_64-pc-windows-msvc` is still marked experimental in `0.x`.
- **Android output format:** `--emit staticlib` does not support Android; Android builds must emit a `cdylib` (`--emit cdylib --target android-arm64`).
- **`std.Unsafe` restriction:** external packages downloaded from registries cannot use `std.Unsafe` even with `allow_ffi: true`, so all pointer/JNI code must stay in the C shim layer.

## AI disclosure

This project was developed with AI assistance. All code, documentation, and tests should be reviewed and tested against your target Blood version and Android devices before any production use.

## License

MIT — see [LICENSE](LICENSE).
