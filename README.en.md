# DunDun

![DunDun demo](docs/screenshots/demo.gif)

A local-first Windows desktop pet and duplicate-file organizer for WeChat/QQ
downloads. The pet character is **Comi (可米)**, used under the MIT license from
[IvenKooLab/desktop-pet](https://github.com/IvenKooLab/desktop-pet); this is an
unofficial integration.

## What it does

- Finds byte-identical duplicate downloads with SHA-256 and File ID analysis.
- Distinguishes hardlink-shared data from independent copies.
- Moves reviewed duplicates into a quarantine folder with restore support.
- Searches indexed local files without uploading them.
- Optional local OCR (Windows OCR) and local-only screen vision through Ollama.
- Optional DeepSeek text summary: the exact text is shown for editing and
  confirmation before any request; the API key is stored in Windows Credential
  Manager.
- Desktop pet with Comi animation clips, drag-to-chat, and edge auto-hide.

## Privacy and safety

- Scanning is read-only and local.
- No telemetry.
- No WeChat/QQ process injection, memory reading, or database decryption.
- No background screenshots or silent uploads.
- Cloud AI is off by default; local AI is preferred.
- WeChat chat content is not read by the app.

See [PRIVACY.md](PRIVACY.md), [SECURITY.md](SECURITY.md), and
[docs/18-AI与桌面视觉安全方案.md](docs/18-AI与桌面视觉安全方案.md).

## Download

See [DOWNLOAD.md](DOWNLOAD.md). The v0.1.0 build is currently unsigned; SHA-256
checksums are published with the release.

## Build

Requires Qt 6.5.3 MinGW, w64devkit, and NSIS for installers.

```powershell
.\dev.ps1
.\tests\smoke.ps1
```

Detailed local setup: [docs/17-本地开发调试.md](docs/17-本地开发调试.md).

## License

MIT. Comi assets are MIT-licensed; see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Code signing policy

Free code signing was applied for through SignPath Foundation, but the
application was not approved because the project does not yet have enough
public community signals. The release is therefore unsigned until an
alternative certificate is available.

- [CODE_SIGNING_POLICY.md](CODE_SIGNING_POLICY.md)
- [PRIVACY.md](PRIVACY.md)
