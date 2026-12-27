# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added
- Initial Blood package manifest (`package.blood`) with `caps: []`.
- Core permission and error types (`src/types.blood`) with C ABI integer ID/code conversion helpers.
- `AndroidFs` effect service and helper functions (`src/service.blood`).
- Stateful in-memory `AndroidFs.Mock` layer (`src/mock.blood`) for host-side testing without Android.
- Permission flow tests (`tests/permission_flow_test.blood`) covering granted, denied-then-granted, permanently denied, pending/concurrent request codes, uninitialized state, and invalid request codes.
- Project `README.md` with setup steps, limitations, and AI-assistance disclosure.
- MIT `LICENSE` and `.gitignore`.
