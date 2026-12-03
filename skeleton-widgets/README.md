# skeleton-widgets · C++/Qt Widgets 桌宠壳（已编译运行）

![DunDun](../docs/screenshots/pet.png)

> 这是**真正编译并运行成功的 C++/Qt exe**，不是设计稿。
> 默认形象已换成 **预渲染 3D 绒质精灵**（MIT，来自 [IvenKooLab/desktop-pet](https://github.com/IvenKooLab/desktop-pet) 的 `frames3d/idle_*.png`）。
> Qt Quick（QML）模块 `qtdeclarative` 没装上，所以用 **Qt Widgets** 播 PNG 帧；交互/视觉仍可继续升级。

---

## 1. 实际环境

| 组件 | 路径/版本 |
|---|---|
| Qt | **6.5.3 mingw_64**，`%USERPROFILE%\Qt\6.5.3\mingw_64` |
| 编译器 | **w64devkit GCC 16.2.0**，`%USERPROFILE%\w64devkit\w64devkit\bin` |
| 构建 | qmake + mingw32-make（不需要 CMake） |
| 产物 | `skeleton-widgets\build\release\DunDun.exe`（约 1.3 MB，含 SQLite） |
| 便携包 | `skeleton-widgets\dist\DunDun.exe` + Qt DLL + `dunscan.exe` + `assets\pet3d` + `app.ico`（约 33 MB） |

> 目标仍是 Qt 6.8 LTS + MSVC/Qt Quick；本机先用 6.5.3 + MinGW 把“C++/Qt exe 能跑”跑通。

---

## 2. 构建

```powershell
powershell -ExecutionPolicy Bypass -File .\skeleton-widgets\build.ps1
```

或手动：

```powershell
$env:PATH="$env:USERPROFILE\w64devkit\w64devkit\bin;$env:USERPROFILE\Qt\6.5.3\mingw_64\bin;" + $env:PATH
cd .\skeleton-widgets\build
%USERPROFILE%\Qt\6.5.3\mingw_64\bin\qmake.exe ..\DunDun.pro -spec win32-g++
mingw32-make -j4
```

运行（开发环境）：

```powershell
$env:PATH="$env:USERPROFILE\w64devkit\w64devkit\bin;$env:USERPROFILE\Qt\6.5.3\mingw_64\bin;" + $env:PATH
.\skeleton-widgets\build\release\DunDun.exe
```

---

## 3. 便携包

`dist` 已包含：

- `DunDun.exe`
- `dunscan.exe`（扫描器，放在同目录供对话框调用）
- `Qt6Core.dll` / `Qt6Gui.dll` / `Qt6Widgets.dll`
- `platforms\qwindows.dll`
- `styles\qwindowsvistastyle.dll`
- `imageformats\qico.dll` / `qjpeg.dll` / `qgif.dll` / `qsvg.dll`（缩略图/图标）
- `app.ico`（窗口/托盘/exe/安装包图标）
- `assets\pet3d\idle_00..05.png` + `LICENSE.txt`（3D 精灵）
- `libstdc++-6.dll` / `libgcc_s_seh-1.dll` / `libwinpthread-1.dll`

已实测：**只保留系统 PATH（不含 Qt/MinGW）也能启动**，窗口标题 `DunDun`。

重新打包：

```powershell
# 在 build.ps1 构建后，把 dist 里的 exe 替换；DLL 可复用
Copy-Item .\skeleton-widgets\build\release\DunDun.exe .\skeleton-widgets\dist\ -Force
```

> `windeployqt` 在部分 Qt 6.5.3 安装上会报 “Unable to find the platform plugin”，所以这里手动复制 DLL；功能相同。

---

## 4. 它做了什么

- 透明、无边框、置顶、不在任务栏的 240×240 窗口；
- 默认 **3D 绒质精灵**（6 帧 idle，100 ms/帧），无素材时回退到 QPainter 仓鼠；
- 呼吸 + 眨眼动画；
- 左键拖动；双击显示气泡；右键菜单；
- 动作包扩展：把 `assets/pet3d/dance_*.png` / `swim_*.png` 放进目录会自动优先使用，见 `ACTION_PACK.md`；
- 桌宠会自己活动：散步/跑步使用 Comi 原生 8 帧方向动画；`animation.json` 的全部 Comi 动作已接入右键分类菜单（日常/情绪/工作/节日）；键盘输入时显示迷你键盘、爪子交替敲击和键帽动画（不读取内容）；单击桌宠打开菜单，右键“互动”可手动触发；拖动会打断活动；
- 拖到屏幕左/右边缘会吸附隐藏，只留 34px；鼠标移上去滑出，离开 650ms 后自动缩回；
- “互动”菜单可开“跟随鼠标”和“系统空闲时睡觉”；有输入/点击会自动醒；
- 系统托盘：显示/隐藏、**搜索**（快速/高级）、**文件工具**（扫描重复/空间地图/隔离区/索引状态）、**设置**、退出；
- 首次启动引导：一键索引用户目录、快捷键/文件工具说明；
- **设置**：版本/更新日志、搜索框主题、全局快捷键、隔离区提醒阈值、隔离区保留天数、索引过期提醒天数、开机自启、缓存目录；
- **扫描重复对话框**：选目录 → 调 `dunscan.exe` → 进度/日志 → 结果表（逻辑/真实/已共享/File ID 数/首份路径）；支持**隔离重复**（保留每组首份，移到隔离区，不永久删除，带 manifest.csv）；
- **隔离区管理器**：按批次查看/恢复/永久删除隔离副本；恢复前预览（不覆盖原路径）；顶部显示总容量；支持按保留天数（默认 30 天）清理过期批次；启动时若隔离区超过 1GB 或有过期批次，托盘当天提醒一次；
- **索引状态**：已索引文件数/大小/根目录，上次索引时间与增量统计；可**重建选中根**、移除选中根/清理失效根（只改索引，不删文件）；
- **空间地图对话框**：选目录 → 第一层占用 + 文件数 + Top 文件 → CSV；
- **AI 摘要（可选）**：设置 → AI 辅助 → DeepSeek + key；右键文本文件 →“AI 概括”，先预览/编辑要发送的文本，确认后才请求；key 存 Windows Credential Manager；默认关闭，不读取微信聊天；
- **本地识屏（可选）**：设置 → 本地视觉 → Ollama 地址/模型；互动 →“识屏（本地）”，框选后预览确认，只发本机 Ollama；截图不落盘；
- **本地 OCR**：右键图片 →“本地 OCR（不上传）”，用 Windows 内置 OCR，只读不联网；
- **文档提取**：docx/xlsx/pptx 右键 AI 概括时先本地提取文字；PDF 暂不支持；
- **搜索文件（快速搜索）**：独立可拖动悬浮小框（左侧 `⠿` 手柄），结果在框外独立卡片列表；`Ctrl+Alt+Space` 全局呼出/隐藏；记住位置、点击外部关闭、不跟随桌宠；输入即搜、Enter 打开、Esc 关闭、可拖到微信/QQ；支持本地自然语言条件（`图片 最近7天 >10MB 微信`）；支持 **全部/图片/文档/视频/音频/压缩包** 类型筛选；**最近搜索历史**（打开文件时记录，可清空）；**深色玻璃 / 浅色玻璃 / 午夜紫 / 暖棕** 四套主题并记忆；没有索引时显示 **“去索引目录…”**；
- **高级搜索**：左侧目录树 + 最近 7/30 天 + 类型/真实重复/聊天标签 + 列表/缩略图；支持**多选**、批量标记聊天、批量复制路径、多文件拖拽；
- **拖到聊天**：把桌宠拖到微信/QQ 窗口松手 → 打开搜索面板，显示“当前窗口：微信”；
- 单实例 **还没接**。

> “只看真实重复”实测：测试目录中的一对大文件，显示 2 份 / 真实可省 / 已共享 0。

> 拖到微信窗口松手后，搜索面板显示“当前窗口：微信（聊天过滤后续接入）”。

---

## 5. 限制 / 下一步

- **Qt Quick/QML 未安装**：`qtdeclarative` 下载超时/校验失败；当前用 Widgets，主题包/动画后续可继续 Widgets 或补 QML。
- **没有 CMake**：先用 qmake；正式工程可补 CMake。
- **索引**：并行枚举（最多 8 线程）+ 二次增量跳过未变化文件；21,000 文件实测首次 3.6s、二次 2.8s；界面可取消。
- **搜索是带缩略图的表格**，不是网格/文件夹树；后续可加视图切换。
- **没有安装包**：dist 是便携目录；Inno Setup 后置。
- **没有图标/签名**：占位。

### 3D 形象来源

- 默认精灵：`IvenKooLab/desktop-pet` 的 `frames3d/idle_*.png`，**MIT**，`assets/pet3d/LICENSE.txt`。
- 试过的 CC0 仓鼠/猫 GLB（3dassets.dev）渲染出来低模、效果差，未采用；源文件留在 `assets/` 供参考。
- 如果你要“仓鼠”而不是 Comi，需要更好的商业/定制模型；当前免费模型达不到“真实 3D”。

### 下一步顺序

1. 搜索面板已有初版（`SearchDialog` + `dunscan index`）；
2. “只看真实重复”已接；
3. 拖到微信/QQ 窗口松手已能打开搜索；
4. 聊天过滤（本聊天/全部）与拖文件回聊天待接；
5. 最后做安装包/签名。
