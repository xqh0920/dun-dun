# 安装包 / 便携包

## 产物

| 文件 | 说明 | 大小 |
|---|---|---|
| [DunDun-Setup-0.1.exe](../release/DunDun-Setup-0.1.exe) | NSIS 安装包，按用户安装，不需管理员 | 约 10.2 MB |
| [DunDun-0.1-portable.zip](../release/DunDun-0.1-portable.zip) | 免安装便携包 | 约 13.0 MB |

## 安装包行为

- 默认装到 `%LOCALAPPDATA%\Programs\DunDun`（当前用户，无 UAC）；
- 创建开始菜单 `DunDun` 文件夹、桌面快捷方式；
- 注册表卸载项 `HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\DunDun`；
- 卸载：开始菜单“卸载 DunDun”，或安装目录 `Uninstall.exe`；
- 卸载只删程序目录，保留 `%LOCALAPPDATA%\DunDun\DunDun\dunscan-cache.db`（搜索/哈希缓存），避免误删用户数据。

## 构建

需要 NSIS 3.11（本机在 `C:\Users\<you>\nsis-3.11\nsis-3.11\makensis.exe`）：

```powershell
powershell -ExecutionPolicy Bypass -File .\installer\build-installer.ps1
```

或：

```powershell
C:\Users\<you>\nsis-3.11\nsis-3.11\makensis.exe .\installer\DunDun.nsi
Compress-Archive -Path .\skeleton-widgets\dist\* -DestinationPath .\release\DunDun-0.1-portable.zip -Force
```

> `DunDun.nsi` 相对 `installer` 目录使用 `..\skeleton-widgets\dist` 和 `..\release`。

## 已验证

- 静默安装到临时目录：成功；
- 安装后 `DunDun.exe` 在只有系统 PATH 的环境下启动：成功；
- 卸载：程序目录、开始菜单、桌面快捷方式、注册表项都清除；
- 便携 ZIP 解压后可直接运行。

## 已知限制

- 没有代码签名，Windows SmartScreen 可能提示“未知发布者”；个人自用可跑 [tools/SelfSign.ps1](../tools/SelfSign.ps1)（自签名+本机信任），公开分发见 [docs/13](../docs/13-图标与签名.md)/[SignPath](../docs/14-SignPath申请.md)；
- 已加自定义图标（`app.ico`，exe/安装包/托盘/快捷方式）；
- 安装包只带当前 dist 内容，不包含 Qt 源码/许可证全文（`NOTICE.txt` 有链接与说明）。
