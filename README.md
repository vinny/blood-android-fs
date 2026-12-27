# blood-android-fs

Android runtime file permissions and Storage Access Framework (SAF) bindings for [Blood](https://github.com/anomalyco/blood).

The package keeps its public API, types, error handling, and unit tests in pure Blood (zero `std.Unsafe`, `caps: []`) while isolating Android's required JNI and Activity calls inside a minimal C11 shim (`native/android_fs_bridge.c`).

## What it does

- Abstracts Android storage permission checks and asynchronous requests behind the `AndroidFs` effect service (`check`, `request`, `poll`, `has_permission`).
- Maps permission IDs and status codes across a small, stable `int32_t` C ABI (`Permission`, `PermissionStatus`, `PollStatus`, `FsError`).
- Provides `AndroidFs.Mock` for running full permission flow tests on a PC without an emulator or Android device.
- Provides `AndroidFs.Live` backed by a thread-safe (`stdatomic.h`) C/JNI bridge that caches `jmethodID` lookups once during initialization.
- Reserves `Permission.SafOpenDocument` (ID `10`) for upcoming Storage Access Framework (`ACTION_OPEN_DOCUMENT`) support.

### Permission IDs

| Variant | ABI ID | Android mapping |
| :--- | :---: | :--- |
| `Permission.ReadMediaImages` | `1` | `READ_MEDIA_IMAGES` (API 33+) / fallback `READ_EXTERNAL_STORAGE` (API <= 32) |
| `Permission.ReadExternalStorage` | `2` | `READ_EXTERNAL_STORAGE` (legacy) |
| `Permission.WriteExternalStorage` | `3` | `WRITE_EXTERNAL_STORAGE` (API <= 28) |
| `Permission.SafOpenDocument` | `10` | Reserved for SAF document picker |

### ABI status and error codes

- **Status:** `0` (`Granted`), `1` (`Denied`), `2` (`PermanentlyDenied`), `3` (`Pending`, poll only)
- **Errors:** `-1` (`NotInitialized`), `-2` (`InvalidPermission`), `-3` (`InvalidRequestCode`), `-4` (`AlreadyPending`), `-5` (`PlatformError`)

## Layout

- `package.blood` — package manifest (`caps: []`, `ffi` linking `native/android_fs_bridge.c`)
- `src/types.blood` — enums, `FsError`, and ABI integer conversion helpers
- `src/service.blood` — `AndroidFs` service definition and helper functions
- `src/mock.blood` — stateful in-memory `AndroidFs.Mock` layer
- `src/ffi.blood` — `extern service NativeFsBridge` bindings (no `std.Unsafe`)
- `src/live.blood` — `init_native`, `shutdown_native`, and `AndroidFs.Live`
- `native/android_fs_bridge.h` — C ABI header
- `native/android_fs_bridge.c` — C11/JNI bridge using `stdatomic.h`
- `native/CMakeLists.txt` — CMake build script for `libblood_android_fs.so`
- `tests/permission_flow_test.blood` — host-side permission flow tests
- `tests/bench_ffi_test.blood` — host-side 10k-iteration mock and ABI decode benchmarks
- `workspace.blood` — workspace manifest covering the library and demo package
- `examples/android-permission-demo/` — minimal `NativeActivity` Android demo (`AndroidManifest.xml`, `build.gradle`, `BloodFsActivity.java`, `native/demo_activity.c`, `src/main.blood`)

## Requirements

- **Blood `v0.0.25`** ([anomalyco/blood releases](https://github.com/anomalyco/blood/releases))
- **On Windows:** Clang 16+, `lld-link`, MSVC C++ Build Tools, and a Windows SDK (tested with LLVM `23.1.7`, VS 18 BuildTools, Windows SDK `10.0.26100.0`)
- **For Android builds:** Android NDK (tested with NDK `30.0.16248370`, `aarch64-linux-android28-clang`) and an `ANDROID_NDK_HOME` environment variable

## Usage

### Testing with `AndroidFs.Mock` (no Android needed)

```blood
let config = blood_android_fs.MockConfig.new([
    blood_android_fs.MockRule.scripted(.ReadMediaImages, .Denied, [.Granted], 1),
])

provide { blood_android_fs.AndroidFs.Mock(move config) } {
    assert !blood_android_fs.has_permission(.ReadMediaImages)?
    blood_android_fs.request(.ReadMediaImages, 100)?
    assert blood_android_fs.poll(100)? == .Pending
    assert blood_android_fs.poll(100)? == .Granted
}
```

### Running on Android with `AndroidFs.Live`

Initialize the bridge once with your `ANativeActivity*` pointer, provide `AndroidFs.Live` when calling permission helpers, and call `shutdown_native()` when tearing down:

```blood
provide { blood_android_fs.NativeFsBridge } {
    blood_android_fs.init_native(activity_ptr)?
    provide { blood_android_fs.AndroidFs.Live } {
        let status = blood_android_fs.check(.ReadMediaImages)?
        if !status.is_granted() {
            blood_android_fs.request(.ReadMediaImages, 100)?
        }
    }
    blood_android_fs.shutdown_native()
}
```

On the Java side, your `NativeActivity` subclass needs two methods matching the cached JNI signatures:
- `int checkPermissionFromNative(int permissionId)`
- `int requestPermissionFromNative(int permissionId, int requestCode)`

And a native callback invoked from `onRequestPermissionsResult`:
- `native void nativeOnPermissionResult(int requestCode, int statusCode)` (mapped to `Java_com_vinny_bloodfs_BloodFsActivity_nativeOnPermissionResult`, or call `blood_fs_on_permission_result` directly from C).

## Checks and tests

```sh
blood check
blood test
```

No Android SDK, NDK, emulator, or device is required to run `blood check` and `blood test`.

## Building the Android C shim

Build `libblood_android_fs.so` for `arm64-v8a` with the NDK:

```sh
"$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/<host-tag>/bin/aarch64-linux-android28-clang" \
  -std=c11 -Wall -Wextra -Werror -O2 -fPIC -shared \
  -I native native/android_fs_bridge.c \
  -o build/libblood_android_fs.so -landroid -llog
```

You can also use `native/CMakeLists.txt` with the Android NDK CMake toolchain file.

## Benchmarks

Measured on a physical **moto g85 5G** (Android 16 / API 36, `arm64-v8a`) running `examples/android-permission-demo/` built directly with NDK `30.0.16248370` (`-O2`, stripped) and Android SDK `build-tools/36.0.0` (no Gradle).

### Binary size

| Artifact | Unstripped | Stripped |
| :--- | ---: | ---: |
| `libblood_android_fs.so` (C/JNI shim) | 14,032 B | 10,984 B |
| `libblood_fs_demo.so` (shim + demo host + benchmark) | 20,008 B | 15,744 B |
| `blood_fs_demo.apk` (signed debug APK) | — | 41,442 B |

### Latency and cold start

| Metric | Denied (first run) | Granted (warm permission) |
| :--- | ---: | ---: |
| `blood_fs_init` (global ref + `jmethodID` cache) | 13 µs | 15 µs |
| First `check_permission` (cold) | 1,484 µs (includes `SharedPreferences` read) | 752 µs |
| 10,000 × `check_permission` (C ↔ JNI ↔ Java) | 18,134 µs total (1.813 µs avg) | 9,931 µs total (0.993 µs avg) |
| `request_permission` dispatch (`runOnUiThread` + system dialog) | 11,262 µs | — (already granted) |
| Cold start (`am start -W`) | 561 ms (`WaitTime`: 569 ms, to `GrantPermissionsActivity`) | 208 ms (`WaitTime`: 211 ms, to `BloodFsActivity`) |

### Memory (`/proc/self/status`)

| Point | Denied (first run) `VmRSS` / `VmHWM` | Granted `VmRSS` / `VmHWM` |
| :--- | ---: | ---: |
| Before `blood_fs_init` | 90,672 kB / 90,692 kB | 88,984 kB / 89,004 kB |
| After `blood_fs_init` | 90,672 kB / 90,692 kB | 88,984 kB / 89,004 kB |
| After 10k benchmark (+ request on first run) | 93,116 kB / 93,116 kB | 89,504 kB / 89,504 kB |
| On `onResume` (`poll_result` = `Pending`) | 93,116 kB / 93,116 kB | — |

*(Note: Android's Zygote/ART baseline dominates the process RSS. The shim itself adds 0 kB on init.)*

## Limitations

### Project
- Verified on one physical device (Android 16 / API 36, `arm64-v8a`); the Android 10–12 (`READ_EXTERNAL_STORAGE`) fallback path has not been tested on physical hardware yet.
- The demo APK currently drives the C/JNI shim directly from `demo_activity.c`; linking the Blood `src/main.blood` runtime into the Android `cdylib` (`blood build --emit cdylib --target android-arm64`) is not yet wired into the APK build script.
- `Permission.SafOpenDocument` is currently only a reserved ID; `ACTION_OPEN_DOCUMENT` picker and file-descriptor handling are not implemented yet.
- The native slot table holds up to `32` tracked request codes at a time (`BLOOD_FS_MAX_PENDING`).

### Blood (`v0.0.25`)
- **Pre-alpha:** Blood is `v0.0.x` with no backwards compatibility guarantee before `1.0`. Syntax, `std`, and compiler behavior may change across releases.
- **Windows support is experimental:** Blood on `x86_64-pc-windows-msvc` is still marked experimental in `0.x`.
- **Android output format:** `--emit staticlib` does not support Android; Android builds must emit a `cdylib` (`--emit cdylib --target android-arm64`).
- **`std.Unsafe` restriction:** external packages downloaded from registries cannot use `std.Unsafe` even with `allow_ffi: true`, so raw pointer and JNI code must live in the C shim.

## AI disclosure

This project was developed with AI assistance. Review and test the code against your target Blood version and Android devices before using it in production.

## License

MIT — see [LICENSE](LICENSE).
