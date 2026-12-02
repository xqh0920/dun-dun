using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using Microsoft.Win32.SafeHandles;

internal static class DunScan
{
    private const uint GENERIC_READ = 0x80000000;
    private const uint FILE_SHARE_READ = 0x00000001;
    private const uint FILE_SHARE_WRITE = 0x00000002;
    private const uint FILE_SHARE_DELETE = 0x00000004;
    private const uint OPEN_EXISTING = 3;

    [StructLayout(LayoutKind.Sequential)]
    private struct BY_HANDLE_FILE_INFORMATION
    {
        public uint FileAttributes;
        public System.Runtime.InteropServices.ComTypes.FILETIME CreationTime;
        public System.Runtime.InteropServices.ComTypes.FILETIME LastAccessTime;
        public System.Runtime.InteropServices.ComTypes.FILETIME LastWriteTime;
        public uint VolumeSerialNumber;
        public uint FileSizeHigh;
        public uint FileSizeLow;
        public uint NumberOfLinks;
        public uint FileIndexHigh;
        public uint FileIndexLow;
    }

    [DllImport("kernel32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
    private static extern SafeFileHandle CreateFile(
        string lpFileName,
        uint dwDesiredAccess,
        uint dwShareMode,
        IntPtr lpSecurityAttributes,
        uint dwCreationDisposition,
        uint dwFlagsAndAttributes,
        IntPtr hTemplateFile);

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool GetFileInformationByHandle(
        SafeFileHandle hFile,
        out BY_HANDLE_FILE_INFORMATION lpFileInformation);

    private sealed class FileRec
    {
        public string Path;
        public long Size;
        public DateTime Mtime;
        public string Id;
        public uint Links;
        public bool IdKnown;
    }

    private sealed class DupGroup
    {
        public long Size;
        public string Hash;
        public int Count;
        public int DistinctIds;
        public bool IdsKnown;
        public long LogicalWaste;
        public long RealWaste;
        public long Shared;
        public List<FileRec> Files;
    }

    private sealed class DirStat
    {
        public string Name;
        public string Path;
        public string Type;
        public long Bytes;
        public long Files;
    }

    private static int Main(string[] args)
    {
        Console.OutputEncoding = Encoding.UTF8;

        if (args.Length < 2)
        {
            Usage();
            return 1;
        }

        string cmd = args[0].ToLowerInvariant();
        string root;
        try
        {
            root = Path.GetFullPath(args[1]);
        }
        catch (Exception ex)
        {
            Console.Error.WriteLine("路径无效: " + ex.Message);
            return 1;
        }

        try
        {
            if (cmd == "dups")
            {
                double minMb = 0;
                if (args.Length >= 3 && !double.TryParse(args[2], out minMb))
                {
                    Console.Error.WriteLine("minSizeMB 不是数字: " + args[2]);
                    return 1;
                }
                string outFile = args.Length >= 4 ? args[3] : null;
                return RunDups(root, minMb, outFile);
            }
            if (cmd == "space")
            {
                int top = 20;
                if (args.Length >= 3 && !int.TryParse(args[2], out top))
                {
                    Console.Error.WriteLine("top 不是整数: " + args[2]);
                    return 1;
                }
                string outFile = args.Length >= 4 ? args[3] : null;
                return RunSpace(root, top, outFile);
            }

            Usage();
            return 1;
        }
        catch (Exception ex)
        {
            Console.Error.WriteLine("失败: " + ex.Message);
            return 1;
        }
    }

    private static void Usage()
    {
        Console.WriteLine("DunScan 0.1 (只读原型，不删除文件)");
        Console.WriteLine("  DunScan.exe dups  <目录> [minSizeMB] [out.csv]");
        Console.WriteLine("  DunScan.exe space <目录> [top]       [out.csv]");
        Console.WriteLine("");
        Console.WriteLine("dups:  找字节级重复，并用 File ID 区分“已共享/真实独立”。");
        Console.WriteLine("space: 按第一层目录/文件统计占用（逻辑大小，硬链接会重复计算）。");
    }

    // ------------------------------------------------------------------
    // 文件枚举
    // ------------------------------------------------------------------
    private static IEnumerable<FileRec> Enumerate(string root, long minSize)
    {
        var stack = new Stack<string>();
        stack.Push(root);

        while (stack.Count > 0)
        {
            string dir = stack.Pop();
            string[] entries;
            try
            {
                entries = Directory.GetFileSystemEntries(dir);
            }
            catch
            {
                continue;
            }

            foreach (string entry in entries)
            {
                FileAttributes attr;
                try
                {
                    attr = File.GetAttributes(entry);
                }
                catch
                {
                    continue;
                }

                if ((attr & FileAttributes.ReparsePoint) != 0)
                {
                    continue;
                }

                if ((attr & FileAttributes.Directory) != 0)
                {
                    stack.Push(entry);
                    continue;
                }

                FileInfo fi;
                try
                {
                    fi = new FileInfo(entry);
                    if (fi.Length < minSize)
                    {
                        continue;
                    }
                }
                catch
                {
                    continue;
                }

                string id;
                uint links;
                bool idKnown;
                GetFileId(entry, out id, out links, out idKnown);

                yield return new FileRec
                {
                    Path = entry,
                    Size = fi.Length,
                    Mtime = fi.LastWriteTimeUtc,
                    Id = id,
                    Links = links,
                    IdKnown = idKnown
                };
            }
        }
    }

    private static void GetFileId(string path, out string id, out uint links, out bool known)
    {
        id = "";
        links = 0;
        known = false;

        SafeFileHandle h = CreateFile(
            path,
            GENERIC_READ,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            IntPtr.Zero,
            OPEN_EXISTING,
            0,
            IntPtr.Zero);

        if (h.IsInvalid)
        {
            h.Dispose();
            return;
        }

        try
        {
            BY_HANDLE_FILE_INFORMATION info;
            if (!GetFileInformationByHandle(h, out info))
            {
                return;
            }

            ulong index = ((ulong)info.FileIndexHigh << 32) | info.FileIndexLow;
            id = info.VolumeSerialNumber.ToString("x8") + ":" + index.ToString("x16");
            links = info.NumberOfLinks;
            known = true;
        }
        finally
        {
            h.Dispose();
        }
    }

    private static string HashFile(string path)
    {
        using (var sha = SHA256.Create())
        using (var fs = new FileStream(
            path,
            FileMode.Open,
            FileAccess.Read,
            FileShare.ReadWrite | FileShare.Delete,
            1024 * 1024,
            FileOptions.SequentialScan))
        {
            byte[] hash = sha.ComputeHash(fs);
            var sb = new StringBuilder(hash.Length * 2);
            foreach (byte b in hash)
            {
                sb.Append(b.ToString("x2"));
            }
            return sb.ToString();
        }
    }

    // ------------------------------------------------------------------
    // dups：重复文件 + File ID 判定
    // ------------------------------------------------------------------
    private static int RunDups(string root, double minMb, string outFile)
    {
        long minSize = (long)(minMb * 1024 * 1024);
        Console.WriteLine("DunScan dups（只读）: " + root);
        Console.WriteLine("最小大小: " + minMb.ToString("0.###") + " MB");

        var sw = Stopwatch.StartNew();
        var files = Enumerate(root, minSize).ToList();
        Console.WriteLine("枚举: " + files.Count + " 个文件, " + (sw.Elapsed.TotalSeconds).ToString("0.0") + "s");

        var candidates = files
            .GroupBy(f => f.Size)
            .Where(g => g.Count() > 1)
            .SelectMany(g => g)
            .ToList();

        Console.WriteLine("大小初筛: " + candidates.Count + " 个候选");

        // 计算 hash（把结果放到字典）
        var hashMap = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        int done = 0;
        foreach (FileRec f in candidates)
        {
            done++;
            if (done % 100 == 0)
            {
                Console.Write("\r哈希 " + done + "/" + candidates.Count);
            }
            try
            {
                hashMap[f.Path] = HashFile(f.Path);
            }
            catch
            {
                hashMap[f.Path] = null;
            }
        }
        if (candidates.Count > 0)
        {
            Console.Write("\r");
        }

        var valid = candidates.Where(f => hashMap.ContainsKey(f.Path) && hashMap[f.Path] != null).ToList();
        var groups = new List<DupGroup>();

        foreach (var g in valid.GroupBy(f => new { f.Size, Hash = hashMap[f.Path] }))
        {
            var members = g.ToList();
            if (members.Count < 2)
            {
                continue;
            }

            int distinct = members.Select(f => f.Id).Where(x => !string.IsNullOrEmpty(x)).Distinct().Count();
            bool idsKnown = members.All(f => f.IdKnown);
            long logical = g.Key.Size * (members.Count - 1);
            long real = idsKnown ? g.Key.Size * Math.Max(0, distinct - 1) : -1;
            long shared = idsKnown ? logical - real : -1;

            groups.Add(new DupGroup
            {
                Size = g.Key.Size,
                Hash = g.Key.Hash,
                Count = members.Count,
                DistinctIds = distinct,
                IdsKnown = idsKnown,
                LogicalWaste = logical,
                RealWaste = real,
                Shared = shared,
                Files = members
            });
        }

        groups = groups.OrderByDescending(g => g.LogicalWaste).ToList();

        long logicalTotal = groups.Sum(g => g.LogicalWaste);
        long realTotal = groups.Where(g => g.IdsKnown).Sum(g => g.RealWaste);
        long sharedTotal = groups.Where(g => g.IdsKnown).Sum(g => g.Shared);
        int unknownGroups = groups.Count(g => !g.IdsKnown);

        if (string.IsNullOrEmpty(outFile))
        {
            outFile = Path.Combine(
                Environment.CurrentDirectory,
                "DunScan-dups-" + DateTime.Now.ToString("yyyyMMdd-HHmmss") + ".csv");
        }

        var sb = new StringBuilder();
        sb.AppendLine("group,sizeBytes,count,logicalWasteBytes,realWasteBytes,sharedBytes,distinctFileIds,hash,paths");
        int gi = 0;
        foreach (DupGroup g in groups)
        {
            gi++;
            sb.Append(gi).Append(',')
              .Append(g.Size).Append(',')
              .Append(g.Count).Append(',')
              .Append(g.LogicalWaste).Append(',')
              .Append(g.RealWaste).Append(',')
              .Append(g.Shared).Append(',')
              .Append(g.DistinctIds).Append(',')
              .Append(Q(g.Hash)).Append(',')
              .Append(Q(string.Join(" | ", g.Files.Select(f => f.Path).ToArray())))
              .AppendLine();
        }
        File.WriteAllText(outFile, sb.ToString(), new UTF8Encoding(false));

        Console.WriteLine("重复组: " + groups.Count + "；重复文件: " + groups.Sum(g => g.Count));
        Console.WriteLine("逻辑可省: " + Fmt(logicalTotal));
        Console.WriteLine("真实可省: " + Fmt(realTotal) + (unknownGroups > 0 ? "（" + unknownGroups + " 组 File ID 未知）" : ""));
        Console.WriteLine("已共享:   " + Fmt(sharedTotal));
        Console.WriteLine("CSV: " + Path.GetFullPath(outFile));

        Console.WriteLine();
        Console.WriteLine("Top 组（逻辑）:");
        foreach (DupGroup g in groups.Take(15))
        {
            Console.WriteLine(
                "  " + Fmt(g.Size).PadLeft(10) +
                " x" + g.Count +
                "  logic=" + Fmt(g.LogicalWaste) +
                "  real=" + (g.IdsKnown ? Fmt(g.RealWaste) : "?") +
                "  ids=" + g.DistinctIds);
        }

        return 0;
    }

    private static string Q(string s)
    {
        if (s == null)
        {
            s = "";
        }
        return "\"" + s.Replace("\"", "\"\"") + "\"";
    }

    private static string Fmt(long bytes)
    {
        if (bytes < 0)
        {
            return "?";
        }
        if (bytes >= 1024L * 1024 * 1024)
        {
            return (bytes / (1024.0 * 1024 * 1024)).ToString("0.00") + " GB";
        }
        if (bytes >= 1024L * 1024)
        {
            return (bytes / (1024.0 * 1024)).ToString("0.0") + " MB";
        }
        if (bytes >= 1024L)
        {
            return (bytes / 1024.0).ToString("0.0") + " KB";
        }
        return bytes + " B";
    }

    // ------------------------------------------------------------------
    // space：第一层目录/文件大小 + Top 文件
    // ------------------------------------------------------------------
    private static int RunSpace(string root, int top, string outFile)
    {
        if (top < 1)
        {
            top = 1;
        }

        Console.WriteLine("DunScan space（只读）: " + root);
        var sw = Stopwatch.StartNew();
        var children = new List<DirStat>();
        var topFiles = new List<FileRec>();
        long totalBytes = 0;
        long totalFiles = 0;

        string[] entries;
        try
        {
            entries = Directory.GetFileSystemEntries(root);
        }
        catch (Exception ex)
        {
            Console.Error.WriteLine("无法读取目录: " + ex.Message);
            return 1;
        }

        int index = 0;
        foreach (string entry in entries)
        {
            index++;
            string name = Path.GetFileName(entry);
            Console.Write("\r统计 " + index + "/" + entries.Length + "  " + name + "          ");

            FileAttributes attr;
            try
            {
                attr = File.GetAttributes(entry);
            }
            catch
            {
                continue;
            }

            if ((attr & FileAttributes.ReparsePoint) != 0)
            {
                children.Add(new DirStat { Name = name, Path = entry, Type = "Reparse", Bytes = 0, Files = 0 });
                continue;
            }

            if ((attr & FileAttributes.Directory) != 0)
            {
                long b = 0;
                long c = 0;
                MeasureTree(entry, ref b, ref c, topFiles, top);
                children.Add(new DirStat { Name = name, Path = entry, Type = "Directory", Bytes = b, Files = c });
                totalBytes += b;
                totalFiles += c;
            }
            else
            {
                try
                {
                    var fi = new FileInfo(entry);
                    children.Add(new DirStat { Name = name, Path = entry, Type = "File", Bytes = fi.Length, Files = 1 });
                    totalBytes += fi.Length;
                    totalFiles++;
                    AddTop(topFiles, new FileRec { Path = entry, Size = fi.Length, Mtime = fi.LastWriteTimeUtc }, top);
                }
                catch
                {
                }
            }
        }
        Console.Write("\r");

        children = children.OrderByDescending(c => c.Bytes).ToList();
        topFiles = topFiles.OrderByDescending(f => f.Size).ToList();

        if (string.IsNullOrEmpty(outFile))
        {
            outFile = Path.Combine(
                Environment.CurrentDirectory,
                "DunScan-space-" + DateTime.Now.ToString("yyyyMMdd-HHmmss") + ".csv");
        }

        var sb = new StringBuilder();
        sb.AppendLine("type,name,bytes,files,path");
        foreach (DirStat c in children)
        {
            sb.Append(Q(c.Type)).Append(',')
              .Append(Q(c.Name)).Append(',')
              .Append(c.Bytes).Append(',')
              .Append(c.Files).Append(',')
              .Append(Q(c.Path)).AppendLine();
        }
        File.WriteAllText(outFile, sb.ToString(), new UTF8Encoding(false));

        Console.WriteLine("扫描: " + Fmt(totalBytes) + " / " + totalFiles + " 个文件 / " +
                          sw.Elapsed.TotalSeconds.ToString("0.0") + "s");
        Console.WriteLine();
        Console.WriteLine("Top 子项（逻辑大小）:");
        foreach (DirStat c in children.Take(top))
        {
            Console.WriteLine("  " + Fmt(c.Bytes).PadLeft(10) + "  " + c.Files.ToString().PadLeft(8) + "  " + c.Type.PadRight(9) + "  " + c.Name);
        }

        Console.WriteLine();
        Console.WriteLine("Top 文件（逻辑大小）:");
        foreach (FileRec f in topFiles.Take(Math.Min(10, top)))
        {
            Console.WriteLine("  " + Fmt(f.Size).PadLeft(10) + "  " + f.Path);
        }

        Console.WriteLine();
        Console.WriteLine("CSV: " + Path.GetFullPath(outFile));
        return 0;
    }

    private static void MeasureTree(string root, ref long bytes, ref long files, List<FileRec> topFiles, int top)
    {
        var stack = new Stack<string>();
        stack.Push(root);

        while (stack.Count > 0)
        {
            string dir = stack.Pop();
            string[] entries;
            try
            {
                entries = Directory.GetFileSystemEntries(dir);
            }
            catch
            {
                continue;
            }

            foreach (string entry in entries)
            {
                FileAttributes attr;
                try
                {
                    attr = File.GetAttributes(entry);
                }
                catch
                {
                    continue;
                }

                if ((attr & FileAttributes.ReparsePoint) != 0)
                {
                    continue;
                }

                if ((attr & FileAttributes.Directory) != 0)
                {
                    stack.Push(entry);
                    continue;
                }

                try
                {
                    var fi = new FileInfo(entry);
                    bytes += fi.Length;
                    files++;
                    AddTop(topFiles, new FileRec { Path = entry, Size = fi.Length, Mtime = fi.LastWriteTimeUtc }, top);
                }
                catch
                {
                }
            }
        }
    }

    private static void AddTop(List<FileRec> list, FileRec item, int limit)
    {
        list.Add(item);
        if (list.Count > limit * 2)
        {
            list.Sort((a, b) => b.Size.CompareTo(a.Size));
            if (list.Count > limit)
            {
                list.RemoveRange(limit, list.Count - limit);
            }
        }
    }
}
