# prototype · DunScan.exe（临时验证版）

> **这不是最终产品。** 本机没有 C++ 编译器（cl/MSVC/Qt 都没装），所以先用 Windows 自带的
> .NET Framework C# 编译器做了一个**可执行的只读原型**，用来验证：
> File ID / 硬链接判定、SHA-256 重复分组、逻辑/真实可省、空间地图。
> 正式版仍是 **C++20 + Qt 6**（见 [../docs/02-技术选型.md](../docs/02-技术选型.md)）。

---

## 1. 它是什么

`prototype/bin/DunScan.exe`：一个约 20 KB 的只读命令行工具，不需要安装 .NET SDK，
Windows 10/11 自带 .NET Framework 4.8 即可运行。

### 命令

```powershell
# 找重复：minSizeMB 可为 0
.\prototype\bin\DunScan.exe dups  "C:\Users\<你>\Documents\xwechat_files" 1 .\reports\dunscan-wechat.csv

# 空间地图：按第一层目录/文件统计
.\prototype\bin\DunScan.exe space "C:\Users\<你>" 20 .\reports\dunscan-space.csv
```

### `dups` 输出

- 重复组数、重复文件数；
- **逻辑可省 / 真实可省 / 已共享**；
- 每组：大小、份数、逻辑浪费、真实浪费、不同 File ID 数；
- CSV：`group,sizeBytes,count,logicalWasteBytes,realWasteBytes,sharedBytes,distinctFileIds,hash,paths`。

### `space` 输出

- 第一层目录/文件的大小与文件数；
- Top 文件；
- CSV：`type,name,bytes,files,path`。

---

## 2. 已实测

| 目标 | 结果 | 耗时 |
|---|---|---:|
| `msg\file\2026-12`（图2） | 5 组 / 逻辑约 8 MB / **真实 0** | 0.3 s |
| `<工作目录>`（≥10 MB） | 1 组 / **真实 14.6 MB** | 3.1 s |
| `C:\Users\<you>\Documents` | 10.98 GB / 20,999 文件 | 11.1 s |
| `C:\Users\<you>` | 66.53 GB / 406,875 文件 | 253.7 s |
| `C:\Users\<you>`（dups ≥50 MB） | **26 组 / 85 文件 / 真实 8.16 GB** | 309.3 s |
| `C:\Users\<you>\AppData` | 39.57 GB / 247,103 文件 | 168.4 s |
| `C:\Users\<you>\AppData\Local` | 33.51 GB / 211,144 文件 | 111.2 s |

> 图2 的 5 组全部 File ID 相同，真实可省 0；这是微信已经做好的硬链接。
> 真正独立的 14.6 MB 在 `<工作目录>`；全用户目录 `C:\Users`（≥50 MB）另有 **8.16 GB** 真重复（Temp/旧版本/安装包）。

---

## 3. 构建

```powershell
powershell -ExecutionPolicy Bypass -File .\prototype\build.ps1
```

它调用：

```text
C:\Windows\Microsoft.NET\Framework64\v4.0.30319\csc.exe
```

C# 5 语法（`/target:exe /platform:x64 /optimize+`），自带 `app.manifest`（longPathAware）。

---

## 4. 限制（为什么还需要 C++ 版）

- **单线程**：C:\Users 40 万文件要 4 分钟；C++ 版会多线程 + 缓存。
- **逻辑大小**：硬链接会重复计算；空间地图只能看“大概谁大”，精确物理占用用 WizTree/TreeSize。
- **无 SQLite**：每次重新扫，没有增量索引。
- **无 GUI**：没有桌宠/搜索/撤销。
- **无写操作**：不会删除/移动/硬链接；只是验证算法。
- **CSV 不是最终报告格式**：正式版用 SQLite + JSON/HTML。
- **C# 只是临时验证**：正式版 C++/Qt，避免两套长期维护。

---

## 5. 下一步

1. 装 VS 2022 Build Tools + Qt 6.8 LTS；
2. 把 `DunScan` 的枚举/File ID/哈希/分组逻辑移植到 C++ `duncore`；
3. 加 SQLite 缓存、增量扫描、空间地图、桌宠/搜索；
4. 再做硬链接/隔离/撤销（S2）。
