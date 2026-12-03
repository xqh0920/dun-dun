# Contributing

Thanks for helping DunDun.

## Before you start

- Read `PRIVACY.md` and `docs/18-AI与桌面视觉安全方案.md`.
- Do not add code that injects into WeChat/QQ, decrypts chat databases, or
  captures the screen in the background.
- Do not commit API keys, certificates, test chat records, or personal paths.

## Build

```powershell
.\dev.ps1
```

Run tests:

```powershell
.\tests\smoke.ps1
```

Build the installer only when needed:

```powershell
$env:MAKENSIS='C:\path\to\makensis.exe'
.\installer\build-installer.ps1
```

## Pull requests

- Keep changes focused.
- Describe user-visible behavior.
- Add or update tests when changing scanner/index behavior.
- AI-related changes must have an explicit consent point and a preview before
  any network request.
- Do not add telemetry.

## Commit style

Short Chinese or English messages are both fine. Examples:

```text
fix: 修复搜索框拖拽后位置重置
feat: 增加本地 OCR
docs: 补充隐私说明
```

## Security

Report vulnerabilities privately via `SECURITY.md`, not in a public issue.
