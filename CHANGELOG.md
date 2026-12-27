# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added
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
