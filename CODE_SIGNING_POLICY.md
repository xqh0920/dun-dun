# Code signing policy

Free code signing provided by [SignPath.io](https://about.signpath.io), certificate by [SignPath Foundation](https://signpath.org).

## Team roles

- Committers and reviewers: the project owner (GitHub: `@YOUR_GITHUB_HANDLE`)
- Approvers: the project owner (GitHub: `@YOUR_GITHUB_HANDLE`)

> Solo project: roles may be held by the same person. Every release still requires explicit manual approval in SignPath.

## What gets signed

- `DunDun.exe`
- `dunscan.exe`
- `DunDun-Setup-<version>.exe` (NSIS installer)

All binaries are built from this repository by the documented Windows build scripts in a clean checkout. No prebuilt proprietary binaries are signed.

## Privacy

This program will not transfer any information to other networked systems unless specifically requested by the user or the person installing or operating it.

- All scanning/indexing is local.
- SQLite cache is local (`%LOCALAPPDATA%\DunDun`).
- No telemetry, no network upload.
- Drag-to-chat only initiates a local file drag; the chat application handles it.

See [PRIVACY.md](PRIVACY.md).

## Build provenance

- C++ CLI: `build-dunscan.ps1`
- Qt desktop app: `skeleton-widgets/build.ps1`
- Installer/portable: `installer/build-installer.ps1`

Pinned dependencies: Qt 6.5.3 (LGPL, dynamic), SQLite 3.54.1 (public domain), MinGW-w64/w64devkit, NSIS 3.11.
