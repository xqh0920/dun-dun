# Security policy

## Supported versions

| Version | Supported |
|---|---|
| 0.1.x | yes |
| 0.2.x (development) | yes |
| older | no |

## Reporting a vulnerability

Please **do not open a public issue** for a security problem.

Use GitHub's private vulnerability reporting:

https://github.com/xqh0920/dun-dun/security/advisories/new

Include:

- affected version;
- steps to reproduce;
- impact;
- whether local files or credentials are exposed.

Do not include real API keys, passwords, chat content, or personal files.

## What the app does with data

- File scanning is read-only.
- The SQLite index stays on the local machine.
- The app does not upload files or messages by default.
- DeepSeek summary is opt-in and sends only the text shown in the preview
  after the user confirms.
- Local OCR uses Windows OCR on the local machine.
- Local screen vision sends the selected screenshot only to a loopback Ollama
  endpoint.
- No background screen recording, no WeChat process injection, no database
  decryption.

## Out of scope

- WeChat/QQ account bans caused by third-party automation.
- Forged invoices, malware, or attempts to bypass code signing.
- Issues caused by modified binaries from unofficial sources.
