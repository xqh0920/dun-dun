# 14 · 申请 SignPath Foundation（免费代码签名）

> 我无法代替你提交申请：需要**你的 GitHub 账号、公开仓库、维护者身份**和人工审批。
> 这里把申请条件、材料和坑一次列清；当前项目还差“公开仓库 + 可复现构建 + 版本发布”。

## 1. 免费资格（官方条款摘要）

SignPath Foundation 的免费证书**签发给 SignPath Foundation**，不是签给你个人/公司；它相当于由 Foundation 为你的开源项目背书。

必须满足：

- 公开仓库，**OSI 认可的开源许可证**，不能有商业双许可；
- 不能含闭源/专有组件（Qt 动态链接 LGPL 属于上游 OSS，可作为 system library 打包；Comi MIT 可以）；
- 项目**已发布**、**在维护**、功能在下载页/README 有说明；
- README 必须有 **Code signing policy**，包含：
  - “Free code signing provided by SignPath.io, certificate by SignPath Foundation”
  - 团队角色（Authors/Committers、Reviewers、Approvers）
  - 隐私政策链接或“不传输数据”声明
- 所有签名二进制必须有 **ProductName/ProductVersion 元数据**，且同版本一致；
- 所有成员开启 **MFA**；每次发布需人工批准；
- 不能签名恶意软件、黑客工具、不属于自己的二进制。

官方条款：<https://signpath.org/terms>  
申请入口：<https://signpath.org/apply>

## 2. 当前项目差距

| 条件 | 当前状态 | 要做什么 |
|---|---|---|
| 公开仓库 | ❌ 本地目录 | 建 GitHub 公共仓库，推源码 |
| OSI 许可证 | ✅ 已加 `LICENSE`（MIT） | 确认所有代码可 MIT |
| 已发布版本 | ⚠️ 本地有 release | 打 tag/Release，上传未签名包 |
| 可复现构建 | 🟡 脚本已支持 `QT_QMAKE` / `DUN_MINGW_BIN` / `DUN_GPP` / `MAKENSIS` 环境变量 | 还需 GitHub Actions 在干净 runner 上跑通 |
| Code signing policy | ✅ 已加 `CODE_SIGNING_POLICY.md` + README 段落 | 填 GitHub 用户名/角色 |
| 隐私政策 | ✅ `PRIVACY.md` | 确认无网络上传 |
| 元数据 | ✅ `app.rc` ProductName/Version | 每次版本同步 |
| MFA | ❓ | GitHub + SignPath 都开 |

## 3. 推荐申请顺序

### 第 1 步：公开仓库

- 新建 GitHub 公共仓库，例如 `dun-dun`；
- 推送**源码、文档、脚本、LICENSE、CODE_SIGNING_POLICY.md、PRIVACY.md**；
- **不要**推：
  - `release/`、`skeleton-widgets/dist/`、`build/`
  - `reports/`、隔离区、用户文件、数据库
  - 带个人路径的截图/日志（`search*.png` 等先脱敏或换示意图）
- `.gitignore` 已覆盖大部分；再检查 `C:\Users\<you>`、`<quarantine>` 等字样。

### 第 2 步：可复现构建

当前脚本还写死了本机路径；公开前建议：

```powershell
$env:QT_QMAKE='C:\Qt\6.5.3\mingw_64\bin\qmake.exe'
$env:DUN_MINGW_BIN='C:\w64devkit\bin'
$env:DUN_GPP='C:\w64devkit\bin\g++.exe'
$env:MAKENSIS='C:\nsis\makensis.exe'
```

然后改 `build.ps1` / `build-dunscan.ps1` / `build-installer.ps1` 优先读这些环境变量。

GitHub Actions 示例（需要按实际路径调整）：

```yaml
name: build
on:
  workflow_dispatch:
  push:
    tags: ['v*']
jobs:
  windows:
    runs-on: windows-latest
    steps:
      - uses: actions/checkout@v4
      - uses: actions/setup-python@v5
        with: { python-version: '3.12' }
      - run: pip install aqtinstall
      - run: python -m aqt install-qt windows desktop 6.5.3 win64_mingw -O C:\Qt
      # TODO: 下载 w64devkit/NSIS，设置 QT_QMAKE/DUN_GPP/MAKENSIS
      - run: powershell -ExecutionPolicy Bypass -File .\build-dunscan.ps1
      - run: powershell -ExecutionPolicy Bypass -File .\skeleton-widgets\build.ps1
      - run: powershell -ExecutionPolicy Bypass -File .\installer\build-installer.ps1
      - uses: actions/upload-artifact@v4
        with:
          name: DunDun-release
          path: release/DunDun-*
```

### 第 3 步：发布一个版本

- tag `v0.1.0`，Release 上传 `DunDun-Setup-0.1.exe` / portable zip；
- README 写清楚功能、安装、隐私、许可证；
- 保持 30 天内有提交/issue 回复，证明“maintained”。

### 第 4 步：填写申请

在 <https://signpath.org/apply> 提交：

- 项目名：`DunDun`
- 仓库 URL：`https://github.com/<你>/dun-dun`
- 许可证：MIT
- 维护者：你的 GitHub 账号
- 发布页：GitHub Releases
- 说明：Windows 桌面宠物 + 本地文件扫描/搜索；只读扫描；无网络上传；Qt 动态链接；Comi MIT 美术
- 需签名的文件：`DunDun.exe`、`dunscan.exe`、安装包

英文申请说明可参考：

```text
DunDun is a maintained MIT-licensed Windows desktop pet and local file
scanner/searcher. It scans local files read-only, stores its SQLite cache
locally, and does not upload data or send messages automatically. It is built
from source with Qt 6.5.3 (LGPL, dynamically linked), SQLite, MinGW-w64 and
NSIS. The project's code signing policy and privacy policy are in the
repository root. We request signing for DunDun.exe, dunscan.exe and the NSIS
installer.
```

## 4. 批准后怎么接

SignPath 控制台会给你：

- Organization ID
- Project slug
- Signing policy slug
- Artifact configuration slug
- API token

在 GitHub 仓库 Secrets 配 `SIGNPATH_API_TOKEN`；在 workflow 里：

```yaml
- uses: signpath/github-action-submit-signing-request@v1
  with:
    api-token: ${{ secrets.SIGNPATH_API_TOKEN }}
    organization-id: ${{ vars.SIGNPATH_ORGANIZATION_ID }}
    project-slug: dun-dun
    signing-policy-slug: release-signing
    artifact-configuration-slug: zip
    input-artifact-path: release/DunDun-0.1-portable.zip
    output-artifact-path: release/DunDun-0.1-signed.zip
    wait-for-completion: true
```

注意：

- SignPath 的证书签名者是 **SignPath Foundation**，不是你的个人/公司；
- 每次 release 需人工 Approve；
- 只签你仓库构建出的 `DunDun.exe` / `dunscan.exe` / 安装包；
- Qt 的 DLL 是上游 OSS，可作为未签名依赖一起打包，不冒充自己签；
- 签名后重新生成 SHA-256，再上传 Release。

## 5. 如果申请被拒

常见原因：仓库刚建、无 release、无维护记录、README 没有 code signing policy、构建不可复现、项目含个人数据/闭源组件。

备选：

- 继续积累公开 release/issue 后再申请；
- 买 OV 证书（$150–300/年），用自己的名义签；
- 只自用/小范围分发，不签名，提供 SHA-256 + 说明。

## 6. 不要做的事

- 不要用别人的仓库/别人的构建产物申请；
- 不要伪造 release/维护记录；
- 不要把 Qt DLL 当自己的二进制签；
- 不要把签名证书/私钥/API token 交给 AI 或提交到仓库。
