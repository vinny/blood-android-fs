# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

## [0.2.4] - 2027-01-02

### Changed
- Updated CI toolchain cache keys and docs to Blood `v0.0.30`.
- Bumped package and demo APK version metadata to `0.2.4` (`versionCode` `5`).

## [0.2.3] - 2026-12-31

### Changed
- Updated CI toolchain cache keys and docs to Blood `v0.0.29`.
- Updated `README.md` to reflect Android `arm64-v8a` `--emit staticlib` support added in Blood `v0.0.29`.
- Bumped package and demo APK version metadata to `0.2.3` (`versionCode` `4`).

## [0.2.2] - 2026-12-30

### Changed
- Updated CI toolchain cache keys and docs to Blood `v0.0.28`.
- Bumped package and demo APK version metadata to `0.2.2` (`versionCode` `3`).

## [0.2.1] - 2026-12-30

### Changed
- Updated CI toolchain cache keys and docs to Blood `v0.0.27`.
- Bumped package and demo APK version metadata to `0.2.1` (`versionCode` `2`).

## [0.2.0] - 2026-12-27

### Added
- SAF folder tree support (`ACTION_OPEN_DOCUMENT_TREE`) across the C/JNI bridge (`blood_fs_open_folder_picker`, `blood_fs_poll_tree`, `blood_fs_on_tree_result`, `blood_fs_list_tree`, `blood_fs_open_tree_document`), `BloodFsActivity.java` (with `FLAG_GRANT_PREFIX_URI_PERMISSION` and `takePersistableUriPermission`), and Blood API (`TreePoll`, `TreeEntry`, `parse_tree_entries`, `open_folder_picker`, `poll_tree`, `list_tree`, `open_tree_document`).
- Mock tree support (`MockTreeOutcome`, `MockTreeRule`, `MockTreeFolder`, `MockTreeFile`, `MockConfig.with_trees`) and host-side tests in `tests/saf_tree_test.blood`.
- `takePersistableUriPermission` (with `FLAG_GRANT_PERSISTABLE_URI_PERMISSION`) in `BloodFsActivity.java` for providers that allow persistable read access across restarts.
- Vendored C header parity check (`cmp -s`) in `.github/workflows/blood-tests.yml`.
- `blood.so` listing badge in `README.md`.

### Removed
- Unused `examples/android-permission-demo/build.gradle` (APK builds use `scripts/build-demo-apk.{ps1,sh}` without Gradle).

## [0.1.0] - 2026-12-27

### Added
- Reproducible signed APK build scripts (`scripts/build-demo-apk.ps1` and `scripts/build-demo-apk.sh`) requiring no Gradle wrapper.
- GitHub Actions workflow (`.github/workflows/ci.yml`) with `blood-tests`, `android-native-shim` (CMake/NDK `arm64-v8a`), and `android-demo` (Blood + C/JNI APK) jobs.
- MIME type filtering for SAF document picker (`blood_fs_open_document_picker_mime`, `open_document_picker_mime`, `open_document_picker_for`, and `MimeFilter` presets) plus `document_size` (`fstat`) and `document_read_at` (`pread`) helpers on linear `DocumentFd`.
- Storage Access Framework (`ACTION_OPEN_DOCUMENT`) support across the C/JNI bridge (`blood_fs_open_document_picker`, `blood_fs_poll_document`, `blood_fs_on_document_result`, `blood_fs_close_fd`), Blood API (`linear struct DocumentFd`, `linear enum DocumentPoll`, `open_document_picker`, `poll_document`, `close_document`, `close_document_quiet`), mock layer, and `BloodFsActivity.java`.
- Host-side SAF tests (`tests/saf_document_test.blood`) covering ABI decoding, pending/ready/closed flow, single-owner `DocumentConsumed`, cancellation, duplicate pending rejection, and double-close rejection.
- Full Blood runtime `android-arm64` `cdylib` integration in `examples/android-permission-demo/` (`ANativeActivity_onCreate`, `JNI_OnLoad` with `RegisterNatives`, and Blood `@export` calls inside `libblood_fs_demo.so`, verified on moto g85 5G / Android 16).
- Host-side benchmark tests (`tests/bench_ffi_test.blood`) for 10,000 mock `check_permission` and ABI decode iterations.
- On-device benchmark instrumentation (`CLOCK_MONOTONIC`, 10k `check_permission` loop, and `/proc/self/status` `VmRSS`/`VmHWM` logging) in `examples/android-permission-demo/native/demo_activity.c`.
- Measured Android 16 (API 36, moto g85 5G) binary size, JNI latency, cold start, and memory numbers in `README.md`.
- Minimal Android `NativeActivity` demo app in `examples/android-permission-demo/` (`AndroidManifest.xml`, `build.gradle`, `BloodFsActivity.java`, `package.blood`, `src/main.blood`, `native/demo_activity.c`, and vendored `native/android_fs_bridge.h`).
- Root `workspace.blood` linking the core package and demo app so `blood check` and `blood test` validate both together.
- Minimal C11/JNI bridge (`native/android_fs_bridge.h`, `native/android_fs_bridge.c`) with cached `jmethodID` lookups on init and lock-free `stdatomic.h` pending-request slots.
- CMake build definition (`native/CMakeLists.txt`) for `libblood_android_fs.so`.
- Blood FFI declarations (`src/ffi.blood`) and live service layer (`src/live.blood`) with no `std.Unsafe`.
- `error_from_abi` helper in `src/types.blood` for decoding negative C ABI error codes.
- `ffi` configuration in `package.blood` linking `native/android_fs_bridge.c`.
- Initial Blood package manifest (`package.blood`) with `caps: []`.
- Core permission and error types (`src/types.blood`) with C ABI integer ID/code conversion helpers.
- `AndroidFs` effect service and helper functions (`src/service.blood`).
- Stateful in-memory `AndroidFs.Mock` layer (`src/mock.blood`) for host-side testing without Android.
- Permission flow tests (`tests/permission_flow_test.blood`) covering granted, denied-then-granted, permanently denied, pending/concurrent request codes, uninitialized state, and invalid request codes.
- Project `README.md` with setup steps, limitations, and AI-assistance disclosure.
- MIT `LICENSE` and `.gitignore`.

### Fixed
- Registered `nativeOnPermissionResult` and `nativeOnDocumentResult` via `RegisterNatives` inside `blood_fs_init` because `NativeActivity` loads the shared library via `dlopen()`, which skips `JNI_OnLoad` on ART.
