# 16 · GitHub 公开仓库小白教程

> 目标：把 `F:\30_微信QQ文件整理工具` 变成一个 **Public** 的 GitHub 仓库。
> 不用命令行也行：优先看“方案 A：GitHub Desktop”。

## 0. 先理解三个词

| 词 | 意思 |
|---|---|
| Git | 本地版本管理工具，记录文件变化 |
| GitHub | 网站，用来存放 Git 仓库 |
| Public 仓库 | 任何人都能看/下载；SignPath 要求公开仓库 |

GitHub **不会自动上传你的文件夹**；必须手动创建仓库并 push。

---

## 方案 A：GitHub Desktop（最推荐新手）

### A0. 能调成中文吗？

**官方没有中文界面。** GitHub Desktop 目前是 English-only，没有 Preferences → Language 这种设置；改 Windows 显示语言也不会让它变中文。官方 issue 里也确认了这一点：

- <https://github.com/desktop/desktop/issues/22761>

网上有第三方汉化补丁（改 Electron 的 `app.asar`），但**不建议**用于发布/签名项目：

- 版本一升级就可能失效或打不开；
- 补丁来源不透明，存在安全风险；
- 出问题不好排查。

建议直接用英文界面，对照下面的翻译表操作。

### A0.1 常用按钮对照

| 英文 | 中文 |
|---|---|
| Add an Existing Repository from your local drive... | 添加本地已有仓库 |
| Create a New Repository on your local drive... | 在本地新建仓库 |
| Clone a repository from the Internet... | 从网络克隆仓库 |
| Changes | 更改 |
| History | 历史 |
| Summary | 提交摘要 |
| Commit to main | 提交到 main |
| Publish repository | 发布仓库 |
| Keep this code private | 保持私有（**必须取消勾选**） |
| Push origin | 推送到远程 |

### A1. 安装

下载并安装：

- GitHub Desktop：<https://desktop.github.com/>
- 安装后打开，用 GitHub 账号登录。

没有账号先注册：<https://github.com/signup>

### A2. 把本地文件夹添加为仓库

从你截图的欢迎页开始：

1. 点中间偏下的 **Add an Existing Repository from your local drive...**（不是 Create a tutorial repository）；
2. 选择：
   ```text
   F:\30_微信QQ文件整理工具
   ```
3. 如果提示 “This directory does not appear to be a Git repository. Would you like to create a repository here instead?”，点红色的 **create a repository**；
4. 下一个窗口很关键（GitHub Desktop 会按 Name 新建文件夹）：
   - Name：必须和已有文件夹**完全一样**：
     ```text
     30_微信QQ文件整理工具
     ```
   - Local path：必须是**上一级**：
     ```text
     F:\
     ```
   - Description：`Desktop pet + file dedup/search for WeChat/QQ`
   - **不要**勾选 “Initialize with README”
   - Git ignore：**None**（项目已有 `.gitignore`）
   - License：**None**（项目已有 `LICENSE`）
5. 点 **Create Repository**。
6. 如果 GitHub Desktop 仍然新建了子文件夹/提示目录非空，取消，改用下面的“备用：先 git init”：
   ```powershell
   # 安装 Git for Windows 后
   cd "F:\30_微信QQ文件整理工具"
   git init
   ```
   再回到 GitHub Desktop → Add an Existing Repository，这个目录就会被识别为 Git 仓库。

### A3. 检查要提交的文件

左侧 **Changes** 会显示将要上传的文件。

必须确认 **没有**：

- `release/`
- `skeleton-widgets/dist/`
- `skeleton-widgets/build/`
- `reports/`
- `certs/`
- `*.db`
- 个人截图（`skeleton-widgets/*.png` 已被 `.gitignore` 忽略）

如果看到 `release/` 等，先不要提交，说明 `.gitignore` 没生效或被强制添加了。

### A4. 第一次提交

1. 左下角 Summary 填：
   ```text
   DunDun 0.1.0
   ```
2. 点 **Commit to main**。

### A5. 发布为公开仓库

1. 点上方 **Publish repository**；
2. Name 填 `dun-dun`；
3. **取消勾选 “Keep this code private”**（这就是公开仓库的关键）；
4. 点 **Publish Repository**；
5. 浏览器打开 `https://github.com/<你的用户名>/dun-dun`，确认页面显示 **Public**。

完成。以后改代码：Changes → Commit → Push origin。

---

## 方案 B：命令行（Git + PowerShell）

### B1. 安装 Git

下载：<https://git-scm.com/download/win>

安装时保持默认即可，安装完重新打开 PowerShell，确认：

```powershell
git --version
```

应显示 `git version 2.x`。

### B2. 先在 GitHub 网页建空仓库

1. 打开 <https://github.com/new>；
2. Repository name：`dun-dun`；
3. 选 **Public**；
4. **不要**勾选 Add README / .gitignore / license；
5. 点 **Create repository**；
6. 复制页面上的仓库地址，例如：
   ```text
   https://github.com/<你的用户名>/dun-dun.git
   ```

### B3. 本地初始化

在 PowerShell 中：

```powershell
cd "F:\30_微信QQ文件整理工具"

git config --global user.name "你的名字"
git config --global user.email "你的邮箱"

git init
git branch -M main
```

### B4. 添加文件并检查

```powershell
git add .
git status --short
```

重点检查列表里 **不要出现**：

```text
release/
skeleton-widgets/dist/
skeleton-widgets/build/
reports/
certs/
*.db
```

如果出现了，先不要 commit，检查 `.gitignore`。

### B5. 提交

```powershell
git commit -m "DunDun 0.1.0"
```

### B6. 关联远程并推送

```powershell
git remote add origin https://github.com/<你的用户名>/dun-dun.git
git push -u origin main
```

第一次 push 会弹出浏览器登录 GitHub；按提示授权即可。

如果提示 `remote origin already exists`：

```powershell
git remote set-url origin https://github.com/<你的用户名>/dun-dun.git
```

如果提示 `src refspec main does not match any`：

```powershell
git branch -M main
git push -u origin main
```

如果远程仓库已有 README 导致冲突：

```powershell
git pull --rebase origin main
git push -u origin main
```

---

## 方案 C：网页上传（不推荐）

GitHub 网页 **Add file → Upload files** 也能上传，但：

- 不能保留完整目录结构的可维护性；
- 大项目/二进制容易失败；
- 不适合长期开发。

只适合临时放几个文件，不建议作为主仓库。

---

## 公开后检查

1. 打开无痕窗口访问仓库，确认不用登录也能看；
2. 页面顶部显示 **Public**；
3. 点 **Actions**，确认 `build` 工作流开始跑；
4. 点 **Releases → Create a new release**；
5. Tag 填 `v0.1.0`，上传：
   - `DunDun-Setup-0.1.exe`
   - `DunDun-0.1-portable.zip`
   - `SHA256SUMS.txt`
6. 回 [PUBLISH_CHECKLIST.md](../PUBLISH_CHECKLIST.md) 继续申请 SignPath。

## 推送报错：Connection was reset / Recv failure

这是 **GitHub 网络连接被重置**，不是代码或提交问题。

本地 commit 还在，**不要点 Undo，也不要删仓库**。仓库一般已经创建成功但为空：

```text
https://github.com/<你>/dun-dun
```

### 方案 1：代理（有 VPN/Clash 时最简单）

1. 启动代理工具（Clash/V2Ray 等）；
2. 打开 **系统代理** 或 **TUN 模式**；
3. 完全退出并重开 GitHub Desktop；
4. 点右上角 **Publish branch** 重试。

GitHub Desktop 一般跟随系统代理；如果仍失败，确认代理端口和规则允许 `github.com`。

### 方案 2：SSH over 443（无代理时可试）

GitHub 的 HTTPS `github.com:443` 在部分网络会被重置，但 `ssh.github.com:443` 通常可用。

#### 1. 生成 SSH key

Windows 自带 OpenSSH，打开 PowerShell：

```powershell
ssh-keygen -t ed25519 -C "你的邮箱"
```

一路回车即可（可设置 passphrase）。会生成：

```text
C:\Users\<you>\.ssh\id_ed25519
C:\Users\<you>\.ssh\id_ed25519.pub
```

#### 2. 把公钥加到 GitHub

```powershell
Get-Content "$env:USERPROFILE\.ssh\id_ed25519.pub" | Set-Clipboard
```

GitHub 网页：

```text
Settings → SSH and GPG keys → New SSH key
```

粘贴，保存。

#### 3. 让 SSH 走 443 端口

编辑（没有就新建）：

```powershell
notepad "$env:USERPROFILE\.ssh\config"
```

写入：

```text
Host github.com
  HostName ssh.github.com
  Port 443
  User git
```

#### 4. 测试

```powershell
ssh -o StrictHostKeyChecking=accept-new -T git@github.com
```

看到类似：

```text
Hi <你的用户名>! You've successfully authenticated, but GitHub does not provide shell access.
```

说明成功。

#### 5. 把 remote 改成 SSH 并推送

用 GitHub Desktop 自带的 Git（不用另装）：

```powershell
$git = Get-ChildItem "$env:LOCALAPPDATA\GitHubDesktop" -Recurse -Filter git.exe |
  Where-Object { $_.FullName -like '*\cmd\git.exe' } |
  Select-Object -First 1

& $git.FullName -C "F:\30_微信QQ文件整理工具" remote set-url origin git@github.com:<你的用户名>/dun-dun.git
& $git.FullName -C "F:\30_微信QQ文件整理工具" push -u origin main
```

推送成功后，GitHub Desktop 会显示 `Fetch origin`，仓库文件页也会出现源码。

## 常见错误

| 现象 | 处理 |
|---|---|
| 登录失败/一直弹窗 | 用 GitHub Desktop，或创建 Personal Access Token 当密码 |
| 上传了 `release/` | `.gitignore` 已写；如果已 add，`git restore --staged release` |
| 上传了个人截图 | 删除文件并 commit；`skeleton-widgets/*.png` 已忽略 |
| 仓库是 Private | Settings → General → Danger Zone → Change visibility → Public |
| 超过 100MB 文件 | 不要提交大包；用 Release 上传 |
| 不会写 README | 项目已有 `README.md`，不用新建 |

## 安全底线

- 不提交 `.pfx`、证书、私钥；
- 不提交真实聊天截图、微信账号目录、隔离区文件；
- 不提交 `reports/`、数据库、缓存；
- 公开前跑一次：
  ```powershell
  git grep -n -I -E "18950|30_微信QQ|DunDunQuarantine|wxid_"
  ```
  应只剩教程/清单里的示例文字，不应有真实数据。
