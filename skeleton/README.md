# skeleton · 最小 Qt 桌宠壳

> 这是一个**未编译验证**的起点：本机目前没有 MSVC/Qt/CMake（见 [../docs/02-技术选型.md](../docs/02-技术选型.md)）。
> 装好工具链后，第一件事就是编译它，确认透明窗/置顶/拖动/多屏正常。

## 它做了什么

- 无边框、透明、始终置顶、不在任务栏（`Qt::Tool`）。
- 显示一个仓鼠 emoji（占位美术），带呼吸动画。
- 左键点击：气泡；右键：菜单（搜索/整理/退出）。
- 按住拖动：移动窗口。
- 退出：右键菜单 → 退出。

## 它还没做

- 托盘图标/单实例/开机自启。
- 真正的宠物 sprite 动画/主题包。
- 拖到微信/QQ 窗口的检测与搜索面板。
- 任何文件扫描/去重逻辑（那些在 `src/core`，后续加）。

## 构建

### 1. 安装

- Visual Studio 2022 Build Tools：`使用 C++ 的桌面开发`、MSVC v143、Windows 11 SDK。
- Qt 6.8 LTS：`MSVC 2022 64-bit`（建议装到 `F:\Qt`）。
- CMake 3.21+（VS 自带也可）。

### 2. 配置

```powershell
cd <repo>\skeleton
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 `
  -DCMAKE_PREFIX_PATH="F:\Qt\6.8.0\msvc2022_64"
```

> Qt 路径按实际安装改；`Qt\6.8.0` 可能变成 `6.8.1`/`6.8.2`。

### 3. 编译

```powershell
cmake --build build --config Release
```

### 4. 运行

```powershell
.\build\Release\DunDun.exe
```

如果提示缺 Qt DLL：

```powershell
& "F:\Qt\6.8.0\msvc2022_64\bin\windeployqt.exe" --release --qmldir qml .\build\Release\DunDun.exe
```

## 已知风险 / 验证点

| 点 | 预期 | 如果不对 |
|---|---|---|
| 透明背景 | 无黑底/白底 | 确认 `color: "transparent"` + `Qt::WA_TranslucentBackground`（QWidget）或 `QQuickWindow::setColor` |
| 置顶 | 在其他窗口上方 | `Qt::WindowStaysOnTopHint`；必要时 `SetWindowPos(HWND_TOPMOST)` |
| 不在任务栏 | 只有托盘/无 | `Qt::Tool`；正式版加 `QSystemTrayIcon` |
| 拖动 | 跟随鼠标 | `Window.startSystemMove()` 在 Qt 6 可用；若不行，改用 `ReleaseCapture + WM_NCLBUTTONDOWN` |
| emoji | 显示仓鼠 | Windows 字体/彩色 emoji 支持；若不行，换 PNG/WebP 素材 |
| 多屏 | 右下角 | `Screen.desktopAvailableWidth/Height` 只取主屏；正式版按 `QGuiApplication::screens()` 选屏 |
| 右键菜单 | 弹出 | `Menu.popup()` 需要 `QtQuick.Controls`；无窗口时用 `Qt.quit()` |

## 下一步

1. 把 emoji 换成 `themes/hamster-default` 的 sprite sheet（见 [../docs/05-桌宠与检索.md](../docs/05-桌宠与检索.md)）。
2. 加 `QSystemTrayIcon` + 单实例 `QLocalServer`。
3. 加 `ChatBridge`：`WindowFromPoint` + 进程名识别 + 高亮框。
4. 把 `src/core` 的扫描/哈希/索引接进来，先做只读搜索。
