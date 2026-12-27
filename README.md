# blood-android-fs

Android runtime file permissions and Storage Access Framework (SAF) bindings for [Blood](https://github.com/anomalyco/blood).

The goal is to keep the public API, state types, error handling, and tests in pure Blood (no `std.Unsafe`, no host capabilities in the core package) while isolating the unavoidable JNI/Activity calls behind a minimal C shim in a later phase.

## Status

**Phase 2 (minimal C/JNI bridge + Blood `extern` bindings) is complete.**

Currently included:
- `package.blood` — package manifest with `caps: []` and `ffi` config for `native/android_fs_bridge.c`
- `src/types.blood` — `Permission`, `PermissionStatus`, `PollStatus`, `FsErrorKind`, `FsError`, and ABI integer conversion helpers
- `src/service.blood` — `AndroidFs` effect service and `check`, `request`, `poll`, and `has_permission` helpers
- `src/mock.blood` — stateful in-memory `AndroidFs.Mock` layer for running tests without Android
- `src/ffi.blood` — `extern service NativeFsBridge` declarations (no `std.Unsafe`, no business logic)
- `src/live.blood` — `AndroidFs.Live`, `init_native`, and `shutdown_native`
- `native/android_fs_bridge.h` — stable `int32_t` C ABI contract
- `native/android_fs_bridge.c` — minimal C11/JNI shim with cached `jmethodID`s and lock-free `stdatomic.h` request slots
- `native/CMakeLists.txt` — CMake build definition for `libblood_android_fs.so`
- `tests/permission_flow_test.blood` — tests covering granted, denied-then-granted, permanently denied, pending/concurrent requests, uninitialized bridge, and invalid request codes

Planned next phases:
- **Phase 3:** Minimal Android `NativeActivity` demo app and device testing
- **Phase 4:** Binary size, JNI latency, cold start, and memory benchmarks

## Requirements

- Blood `v0.0.25` (see [anomalyco/blood](https://github.com/anomalyco/blood/releases))
- On Windows, Clang 16+, `lld-link`, MSVC C++ Build Tools, and a Windows SDK (tested with LLVM `23.1.7`, VS 18 BuildTools, Windows SDK `10.0.26100.0`)
- Android NDK for building `libblood_android_fs.so` (tested with NDK `30.0.16248370`, `aarch64-linux-android28-clang`)

## Running checks and tests

```sh
blood check
blood test
```

No Android SDK, NDK, emulator, or device is needed to run `blood check` and `blood test`.

## Building the Android C shim (arm64-v8a)

```sh
"$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/<host-tag>/bin/aarch64-linux-android28-clang" \
  -std=c11 -Wall -Wextra -Werror -O2 -fPIC -shared \
  -I native native/android_fs_bridge.c \
  -o build/libblood_android_fs.so -landroid -llog
```

## Limitations

### Project limitations
- Phases 1 and 2 are implemented, but there is no Android `NativeActivity` demo app or `BloodFsActivity.java` yet (Phase 3).
- `native/android_fs_bridge.c` has been compiled for `arm64-v8a` with `-Wall -Wextra -Werror`, but has not yet been tested on a physical Android device.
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
