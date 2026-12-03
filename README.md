# 囤囤鼠 · 文件管家（DunDun File Keeper）

> 一只住在桌面的小仓鼠，帮你分辨微信 / QQ 里哪些是“真重复”、哪些只是多个路径共享一份数据；
> 把真重复收进腮帮子，腾出硬盘；把它拖到聊天窗口，就能直接搜这个聊天里的文件，而不是先点开微信的文件面板。

- 文档版本：v1.0（方案设计）
- 日期：2026-12-02
![DunDun 演示](docs/screenshots/demo.gif)

- 状态：**C++/Qt Widgets 桌宠（预渲染 3D 精灵）+ C++ CLI 扫描器 + NSIS 安装包/便携包已完成；扫描/全目录搜索/列表/缩略图/“只看真实重复”/拖到微信松手搜索已接**；PowerShell/C# 原型仍保留作对照。
## 本地运行

不要用 `Win+R` 运行 `.ps1`，Windows 会把它当文件路径。

双击：

```text
run-dev.bat            构建并启动
run-dev-settings.bat   打开设置
run-dev-search.bat     打开快速搜索
```

或者在 PowerShell 里：

```powershell
Set-Location -LiteralPath 'F:\30_微信QQ文件整理工具'
.\dev.ps1
```

- 桌宠截图：![Comi 桌宠](docs/screenshots/pet.png)；角色是 **Comi（可米）**，来自 [IvenKooLab/desktop-pet](https://github.com/IvenKooLab/desktop-pet)（MIT，非官方集成）；会随机散步/跑步（Comi 原生 8 帧方向动画）、跳舞、游泳、打盹、淘气、张望、伸懒腰、转圈；右键互动菜单已接入 Comi 全部动作（日常/情绪/工作/节日）；键盘输入时显示迷你键盘、爪子敲击和键帽动画（不读取内容）。单击打开菜单；拖到屏幕左/右边缘会吸附隐藏，只留一小条，鼠标移上去再滑出；可开启跟随鼠标、系统空闲时睡觉。

---

## 一、先说结论

| 问题 | 结论 |
|---|---|
| 能不能用 C++ 写？ | **可以。** 推荐 **C++20 + Qt 6 Quick + CMake + MSVC 2022**，产出原生 Windows exe；也可选择更省事但非 C++ 的 C# WPF，或更轻但 UI 工作量大得多的纯 Win32/Direct2D。 |
| 能不能做成 exe？ | **可以。** Qt 动态链接 + Inno Setup 安装包最稳；如果只给自己用，可静态链接成单 exe；如果要对外分发又坚持单 exe，建议改用纯 Win32 或许可证更宽松的 UI 方案（Qt 静态链接的 LGPL 合规较麻烦）。 |
| 重复文件怎么处理？ | **先判真伪，再动手。** 微信 4 会把转发/重复文件做成 NTFS 硬链接（多个路径共享一份数据）；必须先比 `(卷序列号, File ID)`，已共享的标“无需处理”，只对真正独立的副本做硬链接/隔离/删除。默认不删，删除走回收站并支持撤销。 |
| 桌宠怎么做？ | Qt 无边框透明置顶窗 + 逐像素透明 + 动画状态机 + 主题包；拖拽时用 Win32 `WindowFromPoint` 识别微信/QQ 窗口，松手弹出搜索面板。 |
| 聊天文件怎么关联？ | **文件系统优先，聊天关联可选。** MVP 做全局文件名/元数据搜索；v1 用 UI Automation/OCR 扫描当前聊天的文件面板；v2 可选接入本地 chatlog 之类的工具。**默认不读取/解密微信数据库，不抓聊天内容。** |
| 先做什么？ | 先做 **2 周只读扫描器**：只统计、不写入、不删除。确认重复规模和硬链接行为后，再做整理动作。 |

---

## 二、你这台电脑的实测结果（2026-12-02，只读）

> 以下数据来自本机扫描，只读取文件大小、SHA-256 和 File ID，没有修改、移动或删除任何文件。

| 项目 | 实测 |
|---|---|
| 系统 | Windows 11 专业版 26200，AMD Ryzen 7 3700U（4 核 8 线程） |
| 磁盘（清理前） | C: 剩余 **29.8 GB**；E: 剩余 1.1 GB；F: 剩余 10.6 GB |
| 磁盘（隔离后） | C: 剩余 **38.15 GB**；F: 剩余 **3.25 GB**；隔离区 7.34 GB |
| 磁盘（装 Qt 后） | C: 约 **36.9 GB**；F: 3.25 GB（Qt 6.5.3 占约 1.2 GB） |
| 微信 | **4.2.1.48**，数据目录 `C:\Users\<你>\Documents\xwechat_files`，约 **9.7 GB** |
| 微信 `msg` | **9.4 GB / 9,072 个文件**；`file` 8.22 GB、`attach` 0.75 GB、`video` 0.44 GB |
| 微信大文件重复（逻辑） | 对 ≥1 MB 候选组全量 SHA-256：**20 组、43 个文件，逻辑重复 2.53 GB** |
| 其中已由微信硬链接共享 | **18 组、39 个文件、约 2.52 GB**（File ID 相同，删一份不会释放空间） |
| 真正独立的重复（大文件） | **2 组、4 个文件、约 9.1 MB** |
| 微信 `.dat` 媒体（逻辑） | 3,382 个 ≥10 KB 的 `.dat`：**296 组、22.4 MB**；其中 **239 组 / 20.94 MB 已共享**，**57 组 / 1.45 MB 独立** |
| QQ | **9.9.27.46233**，`nt_data` 约 0.32 GB；**35 组、约 3.7 MB** 独立重复（QQ 未做硬链接） |
| 图2 文件夹（`file\2026-12`） | 24 个文件 / 5 组 / 逻辑 7.08 MB；**5 组全部已共享，真实 0** |
| `<工作目录>`（≥10 MB） | 1 组 / 2 个路径 / **14.6 MB 真正独立**（不同 File ID） |
| **`C:\Users`（≥50 MB）** | 26 组 / 85 个文件 / 逻辑 10.63 GB；**真实 8.16 GB**，已共享 2.47 GB |
| **真实可省合计（观测到）** | **约 8.2 GB**（`C:\Users` 8.16 GB + F: 14.6 MB），**不是 2.5 GB** |
| **已执行隔离** | **42 个文件 / 7.34 GB**（Temp 4.45 + 安装包 0.85 + 旧目录文件 2.04） |

**最重要的发现：**

1. **微信 4 已经会硬链接去重。** 本机一个 525 MB 的 `.rar` 有 3 个路径（原名、`(1)`、`(2)`），`fsutil hardlink list` 显示 3 条、File ID 完全相同；一个 672 MB 的 `.zip` ×2、一个 351 MB 的工具 `.zip` ×2 也一样。资源管理器里看起来是多份，磁盘上其实只有一份。
2. **因此“2.53 GB 可省”是假的。** 如果工具不做 File ID 判定，会把这 18 组已共享路径当重复推荐删除；删了只少路径，不省空间。微信内部真正独立的重复只有约 **14 MB**；工作目录 `<工作目录>` 另扫到 **14.6 MB** 真重复。这正好是我们相对普通去重工具的差异点：**先算“真实可省”，再谈清理。**
3. **真正的空间大头在 Temp/旧版本/重复安装包。** 全用户目录 `C:\Users`（≥50 MB）扫出 **26 组 / 85 个文件 / 8.16 GB 真实独立重复**：
   - `%TEMP%\Low\3M...\ControllerManagerLiteCore.exe` 有 **27 份**，单这一组 **4.28 GB**；
   - `DeepSeek Harness.new-{GUID}` 旧更新目录约 **1.57 GB**；
   - WorkBuddy 安装包 438.5 MB、DeepSeek 安装包 285.7 MB、Antigravity 安装包 143.1 MB 各有一份重复；
   - Edge 缓存、Electron 缓存、pip 缓存、Videos/Desktop 各有一批 60–300 MB 的重复。
   这些才是解决 C 盘的关键；微信本身只有约 14 MB 真实可省。
4. **C 盘问题仍不只是重复。** C 盘已用约 146 GB，用户目录 66.5 GB，其中 AppData 39.6 GB、Documents 11 GB。清理 8.16 GB 能明显缓解，但要彻底解决仍需清缓存/卸载旧程序/换大盘。F 只剩 10.6 GB，迁微信 9.7 GB 不现实，建议外接硬盘。
5. 微信 4.x 的图片/语音/视频很多包在 `.dat` 容器里（V1/V2 格式，AES-128-ECB + XOR）。**字节完全相同的副本可以靠哈希抓到**；但如果同一张图被重新加密成不同密文，就必须解密后才能比对。默认版不做内存抓密钥，只做“密文级精确去重”，并把“媒体深度模式”列为可选研究项。

**那还值得做吗？值得，但卖点要换：**

- **真伪判定**：普通工具说“能省 2.5 GB”，我们能说“微信内真实只有 14 MB；但全用户目录另有 8.16 GB 真重复，主要在 Temp/旧版本/重复安装包”。这是信任差异。
- **跨目录/跨账号**：微信内部已硬链接，但 Temp、Downloads、AppData、多个账号之间不一定；全用户目录才找到这 8.16 GB。
- **空间地图/迁移**：C 盘真正的瓶颈是 146 GB 已用；帮用户看清“谁在吃 C”、清理 Temp/旧版本/重复安装包，比只删微信重复更有效。
- **桌宠 + 搜索/发送**：这是每天都能用的入口，不依赖“省几个 GB”才有价值。

---

## 三、推荐方案（一张图）

```text
┌──────────────────────────────┐
│  DunDun.exe（Qt Quick）       │
│  桌宠 / 气泡 / 搜索面板 / 设置 │
└──────────────┬───────────────┘
               │ 同进程调用（duncore.dll）
┌──────────────▼───────────────┐
│  Core                         │
│  RootLocator  扫描/监听        │
│  Hasher       BLAKE3/SHA-256  │
│  Deduper      精确/近似分组     │
│  PolicyEngine 能不能动这个文件  │
│  ActionEngine 硬链接/隔离/回收站│
│  Journal      每一步可撤销      │
│  Index        SQLite + FTS5   │
└──────────────┬───────────────┘
               │
      ┌────────┴─────────┐
      │                  │
┌─────▼─────┐     ┌──────▼──────┐
│ index.db  │     │ Quarantine  │
│ 索引/缓存  │     │ 隔离区+清单  │
└───────────┘     └─────────────┘
```

四个关键设计：

1. **先判真伪，再合并/不删。** 相同内容还不够：必须比 `(卷序列号, File ID)`。File ID 相同 = 已共享，标“无需处理”；只有独立副本才做硬链接。微信 4 已把多数转发文件链接好，盲目删会省 0 且误导。实测也确认：同一 File ID 下编辑 A 会同时改 C，所以只对“不会原地修改”的媒体/压缩包做，且排除文档。
2. **隔离区 + 操作日志 + 撤销。** 任何移动/替换都先写 journal；失败可回滚，成功可撤销。删除默认走回收站（`IFileOperation` + `FOF_ALLOWUNDO`），永不默认永久删除。
3. **只读先行。** 第一次运行只扫描、出报告；用户确认后才允许写操作。写操作按批次执行，支持 dry-run。
4. **桌宠是入口，不是玩具。** 点击出快捷菜单；拖到聊天窗口松手，弹出“本聊天 / 全部文件”搜索面板；搜索结果可直接拖回聊天发送。

---

## 四、文档导航

| 文档 | 内容 |
|---|---|
| [docs/00-调研与竞品.md](docs/00-调研与竞品.md) | 需求拆解、微信/QQ 目录实测、`.dat` 加密、GitHub 竞品与可借鉴点 |
| [docs/01-需求规格.md](docs/01-需求规格.md) | 用户故事、功能/非功能需求、MVP 范围、验收标准、边界情况 |
| [docs/02-技术选型.md](docs/02-技术选型.md) | C++/Qt vs C#/Rust/Electron、工具链安装清单、单 exe 与许可证 |
| [docs/03-系统架构.md](docs/03-系统架构.md) | 进程/模块/线程、数据流、数据库、IPC、错误处理、仓库结构 |
| [docs/04-去重与存储.md](docs/04-去重与存储.md) | 扫描范围、哈希流水线、硬链接/隔离/回收站、目录迁移、SQLite 设计 |
| [docs/05-桌宠与检索.md](docs/05-桌宠与检索.md) | 桌宠窗口技术、动画状态机、主题包、拖到聊天、搜索面板、聊天关联 |
| [docs/06-开发流程与里程碑.md](docs/06-开发流程与里程碑.md) | 12 周迭代计划、WBS、环境搭建、CI、测试、打包、发布 |
| [docs/07-安全合规与风险.md](docs/07-安全合规与风险.md) | 数据丢失场景、微信/QQ ToS、隐私、许可证、Windows 坑、事故响应 |
| [docs/08-验收清单.md](docs/08-验收清单.md) | 每个阶段/上线前的可勾选检查表 |
| [docs/09-实测案例-2026-12-02.md](docs/09-实测案例-2026-12-02.md) | 图2截图 5 组全部已共享；全用户目录找到 8.16 GB 真重复 |
| [docs/10-清理建议.md](docs/10-清理建议.md) | 8.16 GB 的分类、安全顺序、预计释放与“不要删”清单 |
| [design/schema.sql](design/schema.sql) | SQLite 表结构（文件、重复组、批次、操作日志、隔离区、FTS5） |
| [tools/Scan-Duplicates.ps1](tools/Scan-Duplicates.ps1) | **现在就能跑**的只读重复扫描器，支持 `-CheckHardlinks` 区分逻辑/真实可省 |
| [tools/Get-SpaceMap.ps1](tools/Get-SpaceMap.ps1) | **现在就能跑**的只读空间地图：目录 Top N + 大文件，找 C 盘大头 |
| [tools/New-CleanupPlan.ps1](tools/New-CleanupPlan.ps1) | **dry-run** 清理计划：把 8.16 GB 分成 Temp/旧目录/安装包/复核/不要碰 |
| [tools/Invoke-CleanupPlan.ps1](tools/Invoke-CleanupPlan.ps1) | 隔离执行器：复制 + SHA-256 校验 + 删源 + manifest/journal，默认 dry-run |
| [tools/Test-Hardlink.ps1](tools/Test-Hardlink.ps1) | 在临时目录验证 NTFS 硬链接行为（含“改一个全变”的演示） |
| [prototype/](prototype/README.md) | **可执行的 C# 只读原型 `DunScan.exe`**：File ID/哈希/空间地图（临时验证，C++ 版为目标） |
| [skeleton-widgets/](skeleton-widgets/README.md) | **已编译运行的 C++/Qt Widgets 桌宠**（Qt 6.5.3 + w64devkit，3D 精灵/图标 + 搜索/扫描，便携包约 33 MB） |
| [installer/](installer/README.md) | **NSIS 安装包 + 便携 ZIP**：按用户安装、无 UAC、卸载保留缓存 |
| [docs/12-安装与分发.md](docs/12-安装与分发.md) | 安装包设计、构建、实测与分发注意 |
| [docs/13-图标与签名.md](docs/13-图标与签名.md) | `app.ico` 生成、exe 版本信息、signtool 签名与 SmartScreen |
| [docs/14-SignPath申请.md](docs/14-SignPath申请.md) | SignPath Foundation 免费签名：资格、材料、申请步骤、CI 模板 |
| [docs/15-个人自签名.md](docs/15-个人自签名.md) | 个人使用：自签名证书 + 本机信任 + 限制 |
| [CODE_SIGNING_POLICY.md](CODE_SIGNING_POLICY.md) / [PRIVACY.md](PRIVACY.md) | SignPath 必需的签名政策与隐私声明 |
| [README.en.md](README.en.md) | English overview / security notes |
| [SECURITY.md](SECURITY.md) | 安全问题私密报告方式与数据边界 |
| [CONTRIBUTING.md](CONTRIBUTING.md) | 构建、测试、PR 与安全规则 |
| [CHANGELOG.md](CHANGELOG.md) | 版本更新记录（当前 0.1.0） |
| [PUBLISH_CHECKLIST.md](PUBLISH_CHECKLIST.md) | 公开仓库/Release/SignPath 发布清单 |
| [docs/16-GitHub公开仓库小白教程.md](docs/16-GitHub公开仓库小白教程.md) | 从零创建 Public 仓库（GitHub Desktop / 命令行） |
| [docs/17-本地开发调试.md](docs/17-本地开发调试.md) | 本地构建、`dev.ps1`、调试入口、测试数据隔离 |
| [docs/signpath-workflow.yml](docs/signpath-workflow.yml) | SignPath 批准后的签名 workflow 模板（未启用） |
| [docs/18-AI与桌面视觉安全方案.md](docs/18-AI与桌面视觉安全方案.md) | DeepSeek、桌面视觉、微信聊天数据的安全边界与分阶段方案 |
| [docs/19-社区发布与信任清单.md](docs/19-社区发布与信任清单.md) | 积累公开信任、社区发布清单（SignPath 重新申请用） |
| [docs/11-C++扫描器.md](docs/11-C++扫描器.md) | **已编译运行的 C++ CLI `dunscan.exe`**：File ID/SHA-256/重复/空间地图 |
| [src/cli/dunscan.cpp](src/cli/dunscan.cpp) | C++ 扫描器源码；构建脚本 [build-dunscan.ps1](build-dunscan.ps1) |
| [skeleton/](skeleton/README.md) | C++/Qt Quick 透明桌宠骨架（Qt Quick 模块未装成功，保留作后续参考） |

---

## 五、现在就能做的四件事

### 1. 只读扫描（不改任何文件）

```powershell
powershell -ExecutionPolicy Bypass -File .\tools\Scan-Duplicates.ps1 `
  -Path "C:\Users\<你>\Documents\xwechat_files" `
  -MinSizeMB 1 `
  -CheckHardlinks `
  -OutFile .\reports\wechat-duplicates.json
```

输出：重复组、每组文件路径、**逻辑可省 / 真实可省 / 已共享**。`-CheckHardlinks` 会用 `fsutil` 查 File ID；不加时只算逻辑值。**脚本没有删除逻辑。**
建议先只扫 `...\xwechat_files\<账号>\msg`，速度快；确认后再扫整个 `xwechat_files`。也可以用 `fsutil hardlink list "<文件>"` 抽查：列出多个路径且 File ID 相同 = 已共享，删了不省。

### 2. 验证硬链接（在临时目录，不碰微信）

```powershell
powershell -ExecutionPolicy Bypass -File .\tools\Test-Hardlink.ps1
```

它会创建两个相同文件，把其中一个变成另一个的硬链接，打印相同 File ID，并演示“编辑 A 会同时改 C、但不改普通副本 B”。这就是为什么默认只对媒体/压缩包做硬链接，且必须留撤销。

### 3. 看 C 盘到底谁在吃空间

```powershell
powershell -ExecutionPolicy Bypass -File .\tools\Get-SpaceMap.ps1 `
  -Path "C:\Users\<你>" `
  -Top 20 `
  -OutFile .\reports\spacemap-C-Users.json
```

输出：第一层目录/文件的大小 Top N、最大文件 Top N、驱动器总量/已用/空闲。**只读，不删除。**
初测：`C:\Users\<you>\Documents` 约 11 GB，其中微信约 9.7 GB；说明大头还在 `AppData`/`Windows`/`Program Files` 等别处。
注意：这是“逻辑大小”，硬链接会重复计算；精确物理占用用 WizTree/TreeSize（读 MFT）。

### 4. 生成清理计划（dry-run，不删）

```powershell
# 先生成重复 CSV
.\prototype\bin\DunScan.exe dups "C:\Users\<你>" 50 .\reports\dunscan-C-Users-50mb.csv

# 再生成分类计划（Temp/旧目录/安装包/复核/不要碰）
powershell -ExecutionPolicy Bypass -File .\tools\New-CleanupPlan.ps1
```

输出 `reports\cleanup-plan.csv`。当前实测：**建议先隔离 6.67 GB**（Temp 4.38 GB + 旧 `.new` 目录 1.57 GB + 重复安装包 0.87 GB），另有约 1.5 GB 需人工复核。**脚本只生成计划，不删除、不移动。**

---

## 六、关键决策记录（ADR）

| 编号 | 决策 | 理由 | 状态 |
|---|---|---|---|
| D-001 | 默认动作是 **硬链接合并（仅独立副本）**，不是删除 | 不破坏任何原路径；同卷立即省空间；已共享跳过；可撤销 | 采纳 |
| D-002 | 删除只走回收站，且需二次确认 | 防误删；清空回收站前不真正释放空间，需向用户说明 | 采纳 |
| D-003 | 首版只做**字节级精确重复** | 可靠、可验证；近似图片/视频误判代价高 | 采纳 |
| D-004 | `.dat` 默认只做密文哈希，不抓内存密钥 | 避免杀软/ToS/隐私风险；深度模式作为可选插件 | 采纳 |
| D-005 | 桌宠用 **Qt Quick**，不用 Electron | 常驻桌宠对内存/CPU/透明窗/拖动要求高；Electron 太重 | 采纳 |
| D-006 | 聊天关联不默认解密微信数据库 | 合规与稳定性风险；先做文件名/元数据/手动标签，可选 UIA/chatlog | 采纳 |
| D-007 | 单进程 UI + 同进程 core + 独立 CLI | 简单、启动快；CLI 供计划任务/无界面扫描 | 采纳 |
| D-008 | 先只读 2 周，再写操作 | 用真实数据校准策略，避免“上来就删” | 采纳 |
| D-009 | 所有“可省空间”必须先扣掉已共享（相同 File ID） | 微信 4 已硬链接；2.53 GB 逻辑重复里 2.52 GB 已共享，微信内真实仅约 14 MB | 采纳 |
| D-010 | 增加“空间地图/大文件”报告（P0 基础版） | 空间地图直接扫出 8.16 GB 真重复（Temp 4.28 GB + 旧版本 1.57 GB + 安装包等），证明只做微信去重不够 | **已确认（2026-12-02）** |
| D-011 | 自定义工作目录与微信/QQ 同为一等根目录 | 图2 的微信重复全已共享；全用户目录有 8.16 GB 真重复（Temp/旧版本/安装包），`<工作目录>` 另有 14.6 MB | **已确认** |
| D-012 | 桌宠默认仓鼠；聊天关联先做“全局搜索 + 手动标签” | 低风险、可先用；UIA/chatlog 作为后续增强 | **已确认** |

---

## 七、已确认的 3 件事（2026-12-02）

1. **默认策略：File ID 优先，只对独立副本硬链接/隔离；已共享不碰。** ✅
2. **范围：加入“空间地图/大文件”报告。** ✅ 基础版放 P0（只读 Top N 目录/大文件），高级分析放 v1.1。
3. **桌宠：默认仓鼠“囤囤”；聊天关联先做“全局搜索 + 手动标签”。** ✅ UIA/chatlog 作为后续增强。

仍待定（不阻塞 S0/S1）：

- 是否做“整目录迁移 + junction”高级功能（C 盘 29.8 GB、F 盘 10.6 GB，迁 9.7 GB 不合适；更适合外接盘）。
- 是否对外分发/坚持单 exe（影响 Qt 动态/静态与许可证策略）。

---

## 七点五、图 2 的实测结论

你发的第二张图（`msg\file\2026-12`）共 24 个文件、5 组重复、逻辑重复 7.08 MB；**5 组的 File ID 全部相同，真实可省 0**。红框里的 3 对 PDF 全部是微信已经做好的硬链接，删了不会释放空间。

真正独立重复在自定义工作目录：`<工作目录>` 里扫到一对 **14.6 MB** 的 xlsx 是独立副本。进一步扫 `C:\Users`（≥50 MB）又找到 **8.16 GB** 真重复：Temp 里 27 份 `ControllerManagerLiteCore.exe` 占 4.28 GB，DeepSeek Harness 旧 `.new-{GUID}` 目录约 1.57 GB，WorkBuddy/DeepSeek/Antigravity 安装包各有一份重复。

详细证据见 [docs/09-实测案例-2026-12-02.md](docs/09-实测案例-2026-12-02.md)。

---

## 八、下一步（建议）

- **C++/Qt 桌宠已跑通**：[skeleton-widgets/dist/DunDun.exe](skeleton-widgets/dist/DunDun.exe)（Qt 6.5.3 + w64devkit；预渲染 3D 精灵、Comi 图标、透明置顶、可拖动、托盘、右键菜单；**扫描重复 / 空间地图 / 搜索**；约 33 MB 便携包）。
- **C++ 扫描器已跑通并接进桌宠**：[build/dunscan.exe](build/dunscan.exe)（File ID/SHA-256/重复/空间地图/**SQLite 哈希缓存/多线程/index**；源码 [src/cli/dunscan.cpp](src/cli/dunscan.cpp)）；`DunDun.exe` 的“扫描重复…”和“搜索文件…”都会调用它。
- **可选 AI 摘要**：设置 → AI 辅助（默认关闭）→ 选择 DeepSeek 并保存 key；右键搜索结果里的文本文件 →“AI 概括”，预览并删除敏感内容后才发送；key 存 Windows Credential Manager；不读取微信聊天。
- **本地识屏**：设置 → 本地视觉（仅本机 Ollama）→ 互动 →“识屏（本地）”，框选屏幕后预览确认；截图只在内存，不上传云端。
- **本地 OCR**：右键搜索里的图片 →“本地 OCR（不上传）”，使用 Windows 内置 OCR，结果可复制，不联网。
- **文档提取**：docx/xlsx/pptx 右键“AI 概括”时先本地提取文字，再显示发送预览；PDF 暂不支持。
- **快速搜索**：独立可拖动悬浮小框（左侧 `⠿` 手柄），**结果在框外独立卡片列表**；`Ctrl+Alt+Space` 全局呼出/隐藏；记住位置、点击外部关闭、不跟随桌宠；支持本地自然语言条件（`图片 最近7天 >10MB 微信`）；输入即搜，Enter 打开、Esc 关闭、可拖到微信/QQ；支持全部/图片/文档/视频/音频/压缩包筛选、最近搜索历史（可清空）；四套主题可切换并记忆；没有索引时显示“去索引目录…”；截图见 [docs/screenshots/quicksearch.png](docs/screenshots/quicksearch.png)。
- **首次启动引导**：一键索引用户目录、快捷键/文件工具说明；截图见 [docs/screenshots/welcome.png](docs/screenshots/welcome.png)。
- **托盘菜单**：显示/隐藏、搜索（快速/高级）、文件工具（扫描重复/空间地图/隔离区/索引状态）、设置、退出。
- **设置**：版本/更新日志、主题、全局快捷键、隔离区提醒阈值、隔离区保留天数、索引过期提醒天数、开机自启、缓存目录；截图见 [docs/screenshots/settings.png](docs/screenshots/settings.png)。
- **索引状态**：文件数/大小/根目录、上次索引时间、增量统计；可**重建选中根**、移除选中根/清理失效根（只改索引，不删文件）；截图见 [docs/screenshots/index-status.png](docs/screenshots/index-status.png)。
- **高级搜索**：目录树 + 最近 7/30 天 + 类型/真实重复/聊天标签 + 列表/缩略图；**多选批量标记聊天/复制路径/拖拽**。
- **重复文件隔离**：扫描重复后可把重复项移入隔离区（保留每组首份，不永久删除，带 manifest.csv）；**隔离区管理器**可按批次恢复（恢复前预览、不覆盖）/永久删除，显示总容量，按保留天数（默认 30 天）清理过期批次；启动时隔离区超过 1GB 或有过期批次会托盘提醒（每天一次）。
- **拖到聊天**：把桌宠拖到微信/QQ 窗口松手 → 打开搜索面板并显示“当前窗口：微信”。
- **拖文件回聊天**：搜索结果（列表/缩略图）可直接拖到微信/QQ 窗口，由聊天软件作为文件发送；聊天过滤还没接。
- **安装包/便携包**：[DunDun-Setup-0.1.exe](release/DunDun-Setup-0.1.exe)（约 10.2 MB，按用户安装、无 UAC）；[DunDun-0.1-portable.zip](release/DunDun-0.1-portable.zip)（约 13.0 MB）；校验见 [SHA256SUMS.txt](release/SHA256SUMS.txt)。安装/卸载已实测。
- **图标/签名**：已生成 Comi `app.ico` 并嵌入 exe/安装包/托盘；个人自用可用 [tools/SelfSign.ps1](tools/SelfSign.ps1)（自签名 + 本机信任），公开分发见 [SignPath 申请指南](docs/14-SignPath申请.md)。当前包仍未签名。
- **现在已有可执行原型**：[prototype/bin/DunScan.exe](prototype/bin/DunScan.exe)（C# 临时验证版，见 [prototype/README.md](prototype/README.md)）。
  ```powershell
  .\prototype\bin\DunScan.exe dups  "C:\Users\<你>\Documents\xwechat_files" 1 .\reports\dunscan-wechat.csv
  .\prototype\bin\DunScan.exe space "C:\Users\<你>" 20 .\reports\dunscan-space.csv
  ```
  它已经能输出逻辑/真实/已共享；**仍然只读，不删除**。
- **今天**：用 `-CheckHardlinks` 扫 `msg\file\2026-12` 和 `<工作目录>`，确认“图2 5 组真实 0、工作目录 14.6 MB 真重复”；把 `reports/*.json` 留作基线，先别删。
- **同时**：空间地图初测 C:\Users 66.5 GB（AppData 39.6 GB、Documents 11 GB），C: 已用约 146 GB；全用户目录重复扫描找到 **8.16 GB 真重复**（Temp 4.28 GB、旧 `.new` 目录 1.57 GB、安装包等），这是最值得先清理的部分。
- **清理演练**：曾把一批重复文件隔离到独立目录并保留 manifest；**没有永久删除**，可按 manifest 还原。详见 [docs/10-清理建议.md](docs/10-清理建议.md)。
- **本周**：装 VS 2022 Build Tools + Qt 6.8 LTS（约 8–10 GB），编译 `skeleton` 的透明桌宠，确认透明/置顶/拖动/多屏正常。
- **两周内**：完成只读扫描器 C++ 版（CLI），**必须带 File ID/硬链接判定 + 空间地图基础版**，输出“逻辑可省/真实可省/已共享”三个数字；这时再决定硬链接策略。
- **一个月内**：桌宠 + 搜索面板 MVP（只读索引，不做整理动作）。

> 工作名“囤囤鼠 / DunDun”只是占位，可随时换；代码目录、exe 名、主题 ID 都按这个命名打底。
>
> 准备公开仓库：先看 [PUBLISH_CHECKLIST.md](PUBLISH_CHECKLIST.md)，不要直接 `git add .` 提交本地 `release/`、截图和缓存。

---

## Code signing policy

Free code signing provided by [SignPath.io](https://about.signpath.io), certificate by [SignPath Foundation](https://signpath.org).

- Committers and reviewers: project owner (GitHub: `@xqh0920`)
- Approvers: project owner (GitHub: `@xqh0920`)
- Privacy: This program will not transfer any information to other networked systems unless specifically requested by the user or the person installing or operating it. See [PRIVACY.md](PRIVACY.md).
- Signed artifacts (after approval): `DunDun.exe`, `dunscan.exe`, `DunDun-Setup-<version>.exe`.
- Policy details: [CODE_SIGNING_POLICY.md](CODE_SIGNING_POLICY.md) · Application guide: [docs/14-SignPath申请.md](docs/14-SignPath申请.md)

> 仓库已公开，签名政策中的 GitHub 用户名已填写为 `@xqh0920`。

---

## 九、参考与致谢

本方案使用了以下开源项目的素材/思路，均保留对应许可证；Comi 角色素材为 MIT，但本项目与 IvenKooLab 无隶属或官方授权关系：

- [WxCleaner](https://github.com/yqxie1991/WxCleaner)：微信重复文件清理、三级哈希、回收站安全删除
- [czkawka / Krokiet](https://github.com/qarmin/czkawka)：重复文件、相似图片/视频、缓存与 CLI/Core 分层
- [IvenKooLab/desktop-pet](https://github.com/IvenKooLab/desktop-pet)：Comi 3D 绒质桌宠与 `frames3d/idle_*.png`（MIT，已保留 LICENSE/ATTRIBUTION）
- [VPet](https://github.com/LorisYounger/VPet)：桌宠动画状态机、主题/MOD、WPF 集成（Apache-2.0；自带动画有单独授权，不能直接商用）
- [BongoCat](https://github.com/ayangweb/BongoCat)：Tauri 透明桌宠、Live2D、键鼠互动（Apache-2.0）
- [Shimeji-ee](https://github.com/DalekCraft2/Shimeji-Desktop)：经典桌宠行为模型
- [Everything SDK](https://www.voidtools.com/support/everything/sdk/)：可选的本地文件名极速搜索
- [chatlog](https://github.com/sjzar/chatlog)：可选的本地聊天记录/文件关联数据源（是否使用由你决定）
- [BLAKE3](https://github.com/BLAKE3-team/BLAKE3)、[SQLite FTS5](https://www.sqlite.org/fts5.html)：哈希与全文检索

详细对比与许可证注意事项见 [docs/00-调研与竞品.md](docs/00-调研与竞品.md)。
