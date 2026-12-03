# 公开发布清单（DunDun 0.1.0）

> 目标：把当前本地项目整理成可公开的 GitHub 仓库，供普通下载、GitHub Actions 构建和 SignPath Foundation 申请使用。

## 1. 先脱敏

以下内容不应进入公开仓库：

- `C:\Users\<you>\...`、`<repo>\...` 等个人绝对路径；
- 微信/QQ 的真实文件名、群名、联系人、二维码、聊天截图；
- `release/`、`skeleton-widgets/dist/`、`build/`、`reports/`、缓存库、隔离区、`certs/`；
- 本地日志：`aqtinstall.log`、`build-dunscan-last.log`、`*.log`。

检查命令：

```powershell
git grep -n -I -E "18950|30_微信QQ|DunDunQuarantine|xwechat_files|wxid_"
```

截图建议：

- 公开 README 只用 `docs/screenshots/` 下的安全截图（已用 `C:\DunDunDemo` 虚构目录生成）；
- `.gitignore` 已忽略 `skeleton-widgets/*.png`，旧截图不会误提交；
- 如果要新增截图，确保路径为 `C:\Users\<you>` 或 `C:\DunDunDemo`，不出现 `wxid_`、真实群名、聊天内容。

## 2. 填写仓库身份

- 把 `README.md`、`CODE_SIGNING_POLICY.md` 里的
  `@YOUR_GITHUB_HANDLE` 换成真实 GitHub 用户名；
- 确认 `LICENSE` 为 MIT；
- 确认 `PRIVACY.md`、`CHANGELOG.md`、`CODE_SIGNING_POLICY.md` 已在仓库根目录。

## 3. 建公开仓库

完全新手先看：[docs/16-GitHub公开仓库小白教程.md](docs/16-GitHub公开仓库小白教程.md)（GitHub Desktop 图形界面最省事）。

```powershell
git init
git add .
git status
git commit -m "DunDun 0.1.0"
git branch -M main
git remote add origin https://github.com/<你>/dun-dun.git
git push -u origin main
```

只提交源码/文档/构建脚本，不提交 `release/`、`dist/`、`build/`。

## 4. GitHub Actions

已提供草稿：

- [.github/workflows/build.yml](.github/workflows/build.yml)

首次推送后：

1. 打开 Actions → `build`；
2. 确认 `dunscan`、Qt app、NSIS 都成功；
3. 下载 `DunDun-0.1-windows` artifact；
4. 如果 Qt/MinGW 版本不匹配，按日志调整 workflow 里的版本。

## 5. 发布 0.1.0

### 方式 A：网页手动发布（最稳）

GitHub → **Releases → Create a new release**：

- Tag：`v0.1.0`
- Target：`main`
- 上传 build artifact 里的：
  - `DunDun-Setup-0.1.exe`
  - `DunDun-0.1-portable.zip`
  - `SHA256SUMS.txt`

### 方式 B：push tag 自动发布

如果本地有 Git CLI：

```powershell
git tag v0.1.0
git push origin v0.1.0
```

`.github/workflows/build.yml` 检测到 `v*` tag 后会构建并调用
`gh release create` 自动建 Release。若网页发布已经建过同名
Release，自动步骤会失败，二选一即可。

Release 说明中保留：

```text
Free code signing provided by SignPath.io, certificate by SignPath Foundation.
```

并链接 `CODE_SIGNING_POLICY.md` / `PRIVACY.md`。

## 6. 申请 SignPath

材料：

- 公开仓库 URL；
- MIT；
- Release 页；
- README 的 Code signing policy 段落；
- 维护者/审批者 GitHub 用户名；
- MFA。

申请入口：<https://signpath.org/apply>  
详细步骤：[docs/14-SignPath申请.md](docs/14-SignPath申请.md)

## 7. 截图/文档

- 根 README 使用：[docs/screenshots](docs/screenshots)
- 当前安全截图：
  - `pet.png`
  - `quicksearch.png`
  - `settings.png`
  - `index-status.png`
  - `welcome.png`
- 旧 `skeleton-widgets/*.png` 已加入 `.gitignore`，不要 force add。

## 8. 申请前自检

- [ ] 仓库公开，README 有 **Code signing policy**
- [ ] MIT 许可证
- [ ] 有 tag/Release
- [ ] Actions 能从干净仓库构建
- [ ] 无个人路径/聊天截图/密钥/证书
- [ ] 维护者开启 MFA
- [ ] 同意 SignPath 条款并使用手动审批

## 9. 暂不做的事

- 不把 `release/` 二进制提交进 git；
- 不在公开仓库放 `.pfx`/私钥；
- 不用自签名冒充公开可信签名；
- 不在未公开仓库时提交 SignPath 申请。
