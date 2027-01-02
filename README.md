# blood-android-fs

[![Blood Check & Test](https://github.com/vinny/blood-android-fs/actions/workflows/blood-tests.yml/badge.svg)](https://github.com/vinny/blood-android-fs/actions/workflows/blood-tests.yml)
[![Android C/JNI Shim](https://github.com/vinny/blood-android-fs/actions/workflows/android-native-shim.yml/badge.svg)](https://github.com/vinny/blood-android-fs/actions/workflows/android-native-shim.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
[![Listed on blood.so](.github/badges/blood-so.svg)](https://blood.so/project/vinny--blood-android-fs/?utm_source=github&utm_medium=badge)
[![BloodPkg](https://bloodpkg.org/badge/vinny/blood-android-fs.svg)](https://bloodpkg.org/pkg/vinny/blood-android-fs/)
[![Ko-fi](https://img.shields.io/badge/Ko--fi-Support-FF5E5B?logo=ko-fi&logoColor=white)](https://ko-fi.com/vinny1)

Android runtime file permissions and Storage Access Framework (SAF) bindings for [Blood](https://github.com/anomalyco/blood).

The package keeps its public API, types, error handling, and unit tests in pure Blood (zero `std.Unsafe`, `caps: []`) while isolating Android's required JNI and Activity calls inside a minimal C11 shim (`native/android_fs_bridge.c`).

## What it does

- Abstracts Android storage permission checks, permission requests, SAF document picking (`ACTION_OPEN_DOCUMENT`), and SAF folder tree navigation (`ACTION_OPEN_DOCUMENT_TREE`) behind the `AndroidFs` effect service (`check`, `request`, `poll`, `has_permission`, `open_document_picker`, `open_document_picker_mime`, `open_document_picker_for`, `poll_document`, `open_folder_picker`, `poll_tree`, `list_tree`, `open_tree_document`, `document_size`, `document_read_at`, `close_document`).
- Lists real directory hierarchies (`TreeEntry`: `is_dir`, `size`, `mime_type`, `uri`, `name`) inside a user-granted folder tree and opens child files as the same linear `DocumentFd`.
- Supports MIME type filtering (`MimeFilter` presets or custom MIME strings) and safe positioned reads (`pread`) plus file size queries (`fstat`) on open documents.
- Returns picked documents as a `linear struct DocumentFd` so the Blood compiler enforces closing every descriptor once.
- Maps permission IDs and status codes across a small, stable `int32_t` C ABI (`Permission`, `PermissionStatus`, `PollStatus`, `DocumentPoll`, `FsError`).
- Provides `AndroidFs.Mock` for running full permission and SAF document flow tests on a PC without an emulator or Android device.
- Provides `AndroidFs.Live` backed by a thread-safe (`stdatomic.h`) C/JNI bridge that caches `jmethodID` lookups once during initialization.

### Permission IDs

| Variant | ABI ID | Android mapping |
| :--- | :---: | :--- |
| `Permission.ReadMediaImages` | `1` | `READ_MEDIA_IMAGES` (API 33+) / fallback `READ_EXTERNAL_STORAGE` (API <= 32) |
| `Permission.ReadExternalStorage` | `2` | `READ_EXTERNAL_STORAGE` (legacy) |
| `Permission.WriteExternalStorage` | `3` | `WRITE_EXTERNAL_STORAGE` (API <= 28) |
| `Permission.SafOpenDocument` | `10` | Reserved for SAF document picker |

### ABI status and error codes

- **Permission status:** `0` (`Granted`), `1` (`Denied`), `2` (`PermanentlyDenied`), `3` (`Pending`, poll only)
- **Document poll:** `>= 0` (detached OS `fd`, returned once), `-10` (`Pending`), `-11` (`Cancelled`), `-12` (`DocumentConsumed`)
- **Tree poll:** `>= 0` (UTF-8 URI byte length copied into `out_uri`, returned once), `-10` (`Pending`), `-11` (`Cancelled`), `-12` (`DocumentConsumed`)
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
- `tests/saf_document_test.blood` — host-side SAF document picker and linear `DocumentFd` tests
- `tests/saf_tree_test.blood` — host-side SAF folder tree navigation, TSV parsing, and child file read tests
- `tests/bench_ffi_test.blood` — host-side 10k-iteration mock and ABI decode benchmarks
- `workspace.blood` — workspace manifest covering the library and demo package
- `examples/android-permission-demo/` — minimal `NativeActivity` Android demo (`AndroidManifest.xml`, `BloodFsActivity.java`, `native/demo_activity.c`, `src/main.blood`)
- `scripts/build-demo-apk.ps1` / `scripts/build-demo-apk.sh` — reproducible signed APK build scripts (no Gradle required)
- `.github/workflows/` — GitHub Actions workflows (`blood-tests.yml`, `android-native-shim.yml`, `android-demo.yml`)

## Requirements

- **Blood `v0.0.30`** ([anomalyco/blood releases](https://github.com/anomalyco/blood/releases))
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
blood test tests/
```

No Android SDK, NDK, emulator, or device is required to run `blood check` and the core `tests/` suite.

## Building the Android `cdylib`

With `ANDROID_NDK_HOME` set and `BLOOD_CC` unset (so Blood selects the NDK `clang` automatically instead of the host MSVC `clang.exe`):

```sh
blood build blood_fs_demo.main --emit cdylib --target android-arm64 -o build/libblood_fs_demo.so
```

This links the Blood runtime, `native/android_fs_bridge.c`, and `examples/android-permission-demo/native/demo_activity.c` into one `arm64-v8a` shared library exporting `ANativeActivity_onCreate`, `JNI_OnLoad`, and the Blood `@export` functions.

To build only the standalone C/JNI shim without the Blood runtime:

```sh
"$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/<host-tag>/bin/aarch64-linux-android28-clang" \
  -std=c11 -Wall -Wextra -Werror -O2 -fPIC -shared \
  -I native native/android_fs_bridge.c \
  -o build/libblood_android_fs.so -landroid -llog
```

You can also build and sign the full demo APK (Blood runtime + C/JNI + Java) without Gradle:

```powershell
# Windows
pwsh -File scripts/build-demo-apk.ps1
```

```sh
# Linux / macOS
./scripts/build-demo-apk.sh
```

Or build only the standalone C/JNI shim with `native/CMakeLists.txt` and the Android NDK CMake toolchain file.

## Benchmarks

Measured on a physical **moto g85 5G** (Android 16 / API 36, `arm64-v8a`) running `examples/android-permission-demo/` built directly with NDK `30.0.16248370` (`-O2`, stripped) and Android SDK `build-tools/36.0.0` (no Gradle).

### Binary size

| Artifact | Unstripped | Stripped |
| :--- | ---: | ---: |
| `libblood_android_fs.so` (standalone C/JNI shim) | 14,032 B | 10,984 B |
| `libblood_fs_demo.so` (C-only shim + demo host) | 20,008 B | 15,744 B |
| `blood_fs_demo.apk` (C-only signed debug APK) | — | 41,442 B |
| `libblood_fs_demo.so` (full Blood runtime + C/JNI shim + demo host) | 93,000 B | 92,992 B |
| `blood_fs_demo.apk` (full Blood runtime signed debug APK) | — | 119,266 B |

### Latency and cold start

| Metric | C-only (Denied, 1st run) | C-only (Granted) | Blood + C/JNI (Granted) |
| :--- | ---: | ---: | ---: |
| `blood_fs_init` (global ref + `jmethodID` cache) | 13 µs | 15 µs | 14 µs |
| First `check_permission` (cold) | 1,484 µs | 752 µs | 399 µs |
| 10,000 × `check_permission` | 18,134 µs (1.813 µs/call) | 9,931 µs (0.993 µs/call) | 8,786 µs (0.879 µs/call, `trap=0`) |
| `request_permission` dispatch | 11,262 µs | — | — |
| Cold start (`am start -W`) | 561 ms (`WaitTime`: 569 ms) | 208 ms (`WaitTime`: 211 ms) | 255 ms (`WaitTime`: 261 ms) |

### Memory (`/proc/self/status`)

| Point | C-only (Denied) | C-only (Granted) | Blood + C/JNI (Granted) |
| :--- | ---: | ---: | ---: |
| Before `blood_fs_init` | 90,672 / 90,692 kB | 88,984 / 89,004 kB | 85,064 / 85,076 kB |
| After `blood_fs_init` | 90,672 / 90,692 kB | 88,984 / 89,004 kB | 85,064 / 85,076 kB |
| After 10k benchmark | 93,116 / 93,116 kB | 89,504 / 89,504 kB | 87,896 / 87,896 kB |
| On `onResume` (`Pending`) | 93,116 / 93,116 kB | — | — |

*(Note: Android's Zygote/ART baseline dominates the process RSS. The shim itself adds 0 kB on init.)*

## Limitations

### Project
- Tested on Android 16 / API 36 (`arm64-v8a`, moto g85 5G). Older Android versions (API 28–32 legacy storage fallbacks) are not actively targeted or tested on hardware.
- `examples/android-permission-demo/package.blood` lists `libs: ["android", "log"]` in `ffi.common`, so running native host tests directly on `blood_fs_demo` on Windows fails to link `android.lib` / `log.lib`. Run `blood test tests/` for the host-side core suite and `blood check` for the full workspace.
- The native slot tables hold up to `32` tracked permission requests and `32` tracked document requests at a time (`BLOOD_FS_MAX_PENDING`).

### Blood (`v0.0.30`)
- **Pre-alpha:** Blood is `v0.0.x` with no backwards compatibility guarantee before `1.0`. Syntax, `std`, and compiler behavior may change across releases.
- **Windows support is experimental:** Blood on `x86_64-pc-windows-msvc` is still marked experimental in `0.x`.
- **Android output format:** `blood build --target android-arm64` supports both `--emit cdylib` and (as of `v0.0.29`) `--emit staticlib`.
- **`std.Unsafe` restriction:** external packages downloaded from registries cannot use `std.Unsafe` even with `allow_ffi: true`, so raw pointer and JNI code must live in the C shim.

## AI disclosure

This project was developed with AI assistance. Review and test the code against your target Blood version and Android devices before using it in production.

## License

MIT — see [LICENSE](LICENSE).
