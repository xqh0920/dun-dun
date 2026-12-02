# Privacy

DunDun is a local desktop pet and local file scanner/searcher.

- It does not upload file names, paths, hashes, images, or chat data.
- It does not include telemetry, analytics, ads, or auto-update network calls.
- It reads local files only when you start a scan or index, or when you drag a result to another application.
- The SQLite cache is stored locally under `%LOCALAPPDATA%\DunDun`.
- Drag-to-chat uses a local Windows file drag (`CF_HDROP`); the receiving chat app decides what to do.
- No automatic Enter/message sending is implemented.

Third-party components:

- Qt 6.5.3 (LGPL-3.0, dynamically linked)
- SQLite (public domain)
- Comi 3D sprite frames (MIT, IvenKooLab/desktop-pet)
- CC0 test models are not shipped in release packages

If this changes, this document and the installer's privacy notice must be updated before release.
