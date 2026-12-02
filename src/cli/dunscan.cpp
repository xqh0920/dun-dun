// DunScan C++ CLI prototype
// - read-only: enumerate, File ID, SHA-256, duplicate groups, logical/real/shared
// - Windows only; builds with MinGW-w64 g++ (w64devkit)
//
// Build:
//   g++ -std=c++20 -O2 -static -o build\dunscan.exe src\cli\dunscan.cpp -lbcrypt -lshell32

#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <shellapi.h>
#include <io.h>
#include <fcntl.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <cwchar>
#include <cwctype>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "sqlite3.h"

namespace fs = std::filesystem;

struct FileRec {
    std::wstring path;
    uint64_t size = 0;
    uint64_t mtime = 0;
    std::wstring id;
    uint32_t links = 0;
    bool idKnown = false;
    std::string hash;
};

struct DupGroup {
    uint64_t size = 0;
    std::string hash;
    std::vector<FileRec> files;
    int distinct = 0;
    bool idsKnown = false;
    uint64_t logical = 0;
    uint64_t real = 0;
    uint64_t shared = 0;
};

static std::string Utf8(const std::wstring &w)
{
    if (w.empty()) return {};
    int len = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    if (len <= 0) return {};
    std::string out((size_t)len, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &out[0], len, nullptr, nullptr);
    return out;
}

static std::wstring Wide(const std::string &utf8)
{
    if (utf8.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), (int)utf8.size(), nullptr, 0);
    if (len <= 0) return {};
    std::wstring out((size_t)len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), (int)utf8.size(), &out[0], len);
    return out;
}

static std::string Csv(const std::string &s)
{
    std::string out = "\"";
    for (char c : s) {
        if (c == '"') out += "\"\"";
        else out += c;
    }
    out += "\"";
    return out;
}

static std::wstring NowStamp()
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t buf[32];
    swprintf(buf, 32, L"%04d%02d%02d-%02d%02d%02d",
             st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return buf;
}

static bool GetFileId(const std::wstring &path, std::wstring &id, uint32_t &links)
{
    id.clear();
    links = 0;

    HANDLE h = CreateFileW(
        path.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS,
        nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        return false;
    }

    BY_HANDLE_FILE_INFORMATION info{};
    bool ok = GetFileInformationByHandle(h, &info) != 0;
    CloseHandle(h);
    if (!ok) return false;

    uint64_t index = ((uint64_t)info.nFileIndexHigh << 32) | info.nFileIndexLow;
    std::wstringstream ss;
    ss << std::hex << std::setfill(L'0')
       << std::setw(8) << info.dwVolumeSerialNumber
       << L":"
       << std::setw(16) << index;
    id = ss.str();
    links = info.nNumberOfLinks;
    return true;
}

static bool HashFile(const std::wstring &path, std::string &hex)
{
    hex.clear();

    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    HANDLE file = INVALID_HANDLE_VALUE;
    std::vector<BYTE> object;
    bool ok = false;

    do {
        if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) break;

        DWORD objectLen = 0;
        DWORD cb = 0;
        if (BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH, (PUCHAR)&objectLen,
                              sizeof(objectLen), &cb, 0) < 0) break;
        object.resize(objectLen);
        if (BCryptCreateHash(alg, &hash, object.data(), objectLen, nullptr, 0, 0) < 0) break;

        file = CreateFileW(
            path.c_str(),
            GENERIC_READ,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr,
            OPEN_EXISTING,
            FILE_FLAG_SEQUENTIAL_SCAN,
            nullptr);
        if (file == INVALID_HANDLE_VALUE) break;

        std::vector<BYTE> buffer(1024 * 1024);
        DWORD read = 0;
        for (;;) {
            if (!ReadFile(file, buffer.data(), (DWORD)buffer.size(), &read, nullptr)) {
                DWORD err = GetLastError();
                if (err != ERROR_HANDLE_EOF && err != ERROR_SUCCESS) {
                    break;
                }
                read = 0;
            }
            if (read == 0) break;
            if (BCryptHashData(hash, buffer.data(), read, 0) < 0) break;
        }

        BYTE digest[32];
        if (BCryptFinishHash(hash, digest, sizeof(digest), 0) < 0) break;

        static const char *hexChars = "0123456789abcdef";
        hex.resize(64);
        for (int i = 0; i < 32; ++i) {
            hex[(size_t)i * 2] = hexChars[digest[i] >> 4];
            hex[(size_t)i * 2 + 1] = hexChars[digest[i] & 0x0F];
        }
        ok = true;
    } while (false);

    if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    if (hash) BCryptDestroyHash(hash);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}

static std::vector<FileRec> Enumerate(const std::wstring &root, uint64_t minSize, bool needId = true)
{
    std::vector<FileRec> files;
    std::error_code ec;
    fs::recursive_directory_iterator it(
        fs::path(root),
        fs::directory_options::skip_permission_denied,
        ec);
    if (ec) {
        std::wcerr << L"无法读取目录: " << root << L" :: " << ec.message().c_str() << L"\n";
        return files;
    }

    const fs::recursive_directory_iterator end;
    for (; it != end; it.increment(ec)) {
        if (ec) {
            ec.clear();
            continue;
        }

        const fs::directory_entry &entry = *it;
        std::error_code ec2;
        fs::file_status st = entry.symlink_status(ec2);
        if (ec2) continue;

        const std::wstring path = entry.path().wstring();
        DWORD attr = GetFileAttributesW(path.c_str());
        if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_REPARSE_POINT)) {
            std::error_code ec3;
            if (entry.is_directory(ec3)) it.disable_recursion_pending();
            continue;
        }

        if (!fs::is_regular_file(st)) continue;

        std::error_code ec4;
        uint64_t size = entry.file_size(ec4);
        if (ec4 || size < minSize || size == 0) continue;

        FileRec rec;
        rec.path = path;
        rec.size = size;

        WIN32_FILE_ATTRIBUTE_DATA fad{};
        if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad)) {
            rec.mtime = ((uint64_t)fad.ftLastWriteTime.dwHighDateTime << 32)
                        | fad.ftLastWriteTime.dwLowDateTime;
        }

        if (needId) {
            rec.idKnown = GetFileId(path, rec.id, rec.links);
        }
        files.push_back(std::move(rec));
    }
    return files;
}

static uint64_t SumSize(const std::vector<FileRec> &files)
{
    uint64_t total = 0;
    for (const auto &f : files) total += f.size;
    return total;
}

static std::vector<FileRec> EnumerateParallel(const std::wstring &root,
                                              uint64_t minSize,
                                              bool needId,
                                              int threadCount)
{
    std::vector<FileRec> all;
    if (threadCount < 1) threadCount = 1;
    if (threadCount > 8) threadCount = 8;

    std::error_code rootEc;
    if (!fs::is_directory(fs::path(root), rootEc)) {
        std::wcerr << L"无法读取目录: " << root << L"\n";
        return all;
    }

    std::mutex queueMutex;
    std::condition_variable queueCv;
    std::deque<std::wstring> dirs;
    int active = 1;
    dirs.push_back(root);

    std::vector<std::vector<FileRec>> chunks((size_t)threadCount);
    auto worker = [&](int index) {
        std::vector<FileRec> local;
        for (;;) {
            std::wstring dir;
            {
                std::unique_lock<std::mutex> lock(queueMutex);
                queueCv.wait(lock, [&]() {
                    return !dirs.empty() || active == 0;
                });
                if (dirs.empty() && active == 0) break;
                dir = std::move(dirs.front());
                dirs.pop_front();
            }

            std::error_code ec;
            fs::directory_iterator it(
                fs::path(dir),
                fs::directory_options::skip_permission_denied,
                ec);
            if (!ec) {
                const fs::directory_iterator end;
                for (; it != end; it.increment(ec)) {
                    if (ec) { ec.clear(); continue; }
                    const fs::directory_entry &entry = *it;
                    std::error_code stEc;
                    fs::file_status st = entry.symlink_status(stEc);
                    if (stEc) continue;

                    const std::wstring path = entry.path().wstring();
                    DWORD attr = GetFileAttributesW(path.c_str());
                    if (attr != INVALID_FILE_ATTRIBUTES
                        && (attr & FILE_ATTRIBUTE_REPARSE_POINT)) {
                        continue;
                    }

                    if (fs::is_directory(st)) {
                        {
                            std::lock_guard<std::mutex> lock(queueMutex);
                            dirs.push_back(path);
                            ++active;
                        }
                        queueCv.notify_one();
                        continue;
                    }
                    if (!fs::is_regular_file(st)) continue;

                    std::error_code sizeEc;
                    const uint64_t size = entry.file_size(sizeEc);
                    if (sizeEc || size < minSize || size == 0) continue;

                    FileRec rec;
                    rec.path = path;
                    rec.size = size;

                    WIN32_FILE_ATTRIBUTE_DATA fad{};
                    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad)) {
                        rec.mtime = ((uint64_t)fad.ftLastWriteTime.dwHighDateTime << 32)
                                    | fad.ftLastWriteTime.dwLowDateTime;
                    }
                    if (needId) {
                        rec.idKnown = GetFileId(path, rec.id, rec.links);
                    }
                    local.push_back(std::move(rec));
                }
            }

            {
                std::lock_guard<std::mutex> lock(queueMutex);
                --active;
            }
            queueCv.notify_all();
        }
        chunks[(size_t)index] = std::move(local);
    };

    std::vector<std::thread> workers;
    workers.reserve((size_t)threadCount);
    for (int i = 0; i < threadCount; ++i) {
        workers.emplace_back(worker, i);
    }
    for (auto &t : workers) t.join();

    size_t total = 0;
    for (const auto &chunk : chunks) total += chunk.size();
    all.reserve(total);
    for (auto &chunk : chunks) {
        for (auto &f : chunk) all.push_back(std::move(f));
    }
    return all;
}

// 一个很薄的 SQLite 哈希缓存：
//   files(path PRIMARY KEY, size, mtime, file_id, hash, last_seen)
// 只有“路径 + size + mtime + file_id”都一致才复用 hash。
class HashDb
{
public:
    HashDb() = default;
    ~HashDb() { close(); }

    bool open(const std::wstring &path)
    {
        const std::string utf8 = Utf8(path);
        if (sqlite3_open_v2(utf8.c_str(), &m_db,
                            SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr) != SQLITE_OK) {
            if (m_db) {
                std::cerr << "SQLite open failed: " << sqlite3_errmsg(m_db) << "\n";
            }
            close();
            return false;
        }
        sqlite3_busy_timeout(m_db, 5000);
        const char *schema =
            "PRAGMA journal_mode=WAL;"
            "CREATE TABLE IF NOT EXISTS files("
            "  path TEXT PRIMARY KEY,"
            "  size INTEGER NOT NULL,"
            "  mtime INTEGER NOT NULL,"
            "  file_id TEXT,"
            "  hash TEXT NOT NULL,"
            "  last_seen INTEGER NOT NULL"
            ");"
            "CREATE INDEX IF NOT EXISTS idx_files_size ON files(size);"
            "CREATE TABLE IF NOT EXISTS search_files("
            "  path TEXT PRIMARY KEY,"
            "  name TEXT NOT NULL,"
            "  ext TEXT,"
            "  size INTEGER NOT NULL,"
            "  mtime INTEGER NOT NULL,"
            "  file_id TEXT,"
            "  root TEXT,"
            "  last_seen INTEGER NOT NULL"
            ");"
            "CREATE INDEX IF NOT EXISTS idx_search_name ON search_files(name);"
            "CREATE INDEX IF NOT EXISTS idx_search_size ON search_files(size);"
            "CREATE TABLE IF NOT EXISTS meta(key TEXT PRIMARY KEY, value TEXT NOT NULL);"
            "CREATE TABLE IF NOT EXISTS dup_groups("
            "  id INTEGER PRIMARY KEY,"
            "  size INTEGER NOT NULL,"
            "  hash TEXT NOT NULL,"
            "  count INTEGER NOT NULL,"
            "  distinct_ids INTEGER NOT NULL,"
            "  logical_bytes INTEGER NOT NULL,"
            "  real_bytes INTEGER NOT NULL,"
            "  shared_bytes INTEGER NOT NULL,"
            "  created_at INTEGER NOT NULL"
            ");"
            "CREATE TABLE IF NOT EXISTS dup_members("
            "  group_id INTEGER NOT NULL,"
            "  path TEXT NOT NULL,"
            "  role TEXT NOT NULL,"
            "  PRIMARY KEY(group_id, path)"
            ");"
            "CREATE INDEX IF NOT EXISTS idx_dup_members_path ON dup_members(path);";
        char *err = nullptr;
        if (sqlite3_exec(m_db, schema, nullptr, nullptr, &err) != SQLITE_OK) {
            std::cerr << "SQLite schema failed: " << (err ? err : "") << "\n";
            if (err) sqlite3_free(err);
            close();
            return false;
        }

        // Prepare the hot-path statements once; index of a user profile can
        // contain hundreds of thousands of files.
        sqlite3_prepare_v2(m_db,
            "INSERT OR REPLACE INTO search_files(path,name,ext,size,mtime,file_id,root,last_seen)"
            " VALUES(?,?,?,?,?,?,?,strftime('%s','now'))",
            -1, &m_indexStmt, nullptr);
        sqlite3_prepare_v2(m_db,
            "INSERT OR REPLACE INTO files(path,size,mtime,file_id,hash,last_seen)"
            " VALUES(?,?,?,?,?,strftime('%s','now'))",
            -1, &m_putStmt, nullptr);
        sqlite3_prepare_v2(m_db, "DELETE FROM search_files WHERE path=?",
                           -1, &m_deleteIndexStmt, nullptr);
        sqlite3_prepare_v2(m_db, "DELETE FROM files WHERE path=?",
                           -1, &m_deleteFileStmt, nullptr);
        sqlite3_prepare_v2(m_db, "INSERT OR REPLACE INTO meta(key,value) VALUES(?,?)",
                           -1, &m_metaStmt, nullptr);
        return true;
    }

    void setMeta(const std::string &key, const std::string &value)
    {
        if (!m_metaStmt) return;
        sqlite3_reset(m_metaStmt);
        sqlite3_clear_bindings(m_metaStmt);
        sqlite3_bind_text(m_metaStmt, 1, key.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(m_metaStmt, 2, value.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_step(m_metaStmt);
    }

    struct IndexRow {
        sqlite3_int64 size = 0;
        sqlite3_int64 mtime = 0;
    };

    bool loadIndex(const std::wstring &root,
                   std::unordered_map<std::wstring, IndexRow> &out)
    {
        if (!m_db) return false;
        sqlite3_stmt *stmt = nullptr;
        if (sqlite3_prepare_v2(m_db,
                "SELECT path,size,mtime FROM search_files WHERE root=?",
                -1, &stmt, nullptr) != SQLITE_OK) {
            return false;
        }
        const std::string r = Utf8(root);
        sqlite3_bind_text(stmt, 1, r.c_str(), -1, SQLITE_TRANSIENT);
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            const unsigned char *p = sqlite3_column_text(stmt, 0);
            if (!p) continue;
            IndexRow row;
            row.size = sqlite3_column_int64(stmt, 1);
            row.mtime = sqlite3_column_int64(stmt, 2);
            out[Wide((const char *)p)] = row;
        }
        sqlite3_finalize(stmt);
        return true;
    }

    void removeIndex(const std::wstring &path)
    {
        if (!m_db) return;
        const std::string p = Utf8(path);
        for (sqlite3_stmt *stmt : {m_deleteIndexStmt, m_deleteFileStmt}) {
            if (!stmt) continue;
            sqlite3_reset(stmt);
            sqlite3_clear_bindings(stmt);
            sqlite3_bind_text(stmt, 1, p.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_step(stmt);
        }
    }

    bool get(const FileRec &f, std::string &hash)
    {
        if (!m_db) return false;
        sqlite3_stmt *stmt = nullptr;
        const char *sql = "SELECT size, mtime, file_id, hash FROM files WHERE path=?";
        if (sqlite3_prepare_v2(m_db, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;

        const std::string p = Utf8(f.path);
        sqlite3_bind_text(stmt, 1, p.c_str(), -1, SQLITE_TRANSIENT);
        bool ok = false;
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            const sqlite3_int64 size = sqlite3_column_int64(stmt, 0);
            const sqlite3_int64 mtime = sqlite3_column_int64(stmt, 1);
            const unsigned char *idText = sqlite3_column_text(stmt, 2);
            const unsigned char *hashText = sqlite3_column_text(stmt, 3);
            const std::string dbId = idText ? (const char *)idText : "";
            const std::string curId = f.idKnown ? Utf8(f.id) : "";
            if (size == (sqlite3_int64)f.size
                && mtime == (sqlite3_int64)f.mtime
                && hashText
                && (dbId == curId || (!f.idKnown && dbId.empty()))) {
                hash = (const char *)hashText;
                ok = !hash.empty();
            }
        }
        sqlite3_finalize(stmt);
        return ok;
    }

    bool exec(const char *sql)
    {
        return m_db && sqlite3_exec(m_db, sql, nullptr, nullptr, nullptr) == SQLITE_OK;
    }

    void putIndex(const FileRec &f, const std::wstring &root,
                  const std::wstring &name, const std::wstring &ext)
    {
        if (!m_db || !m_indexStmt) return;
        sqlite3_reset(m_indexStmt);
        sqlite3_clear_bindings(m_indexStmt);

        const std::string p = Utf8(f.path);
        const std::string n = Utf8(name);
        const std::string e = Utf8(ext);
        const std::string r = Utf8(root);
        const std::string id = f.idKnown ? Utf8(f.id) : "";
        sqlite3_bind_text(m_indexStmt, 1, p.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(m_indexStmt, 2, n.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(m_indexStmt, 3, e.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(m_indexStmt, 4, (sqlite3_int64)f.size);
        sqlite3_bind_int64(m_indexStmt, 5, (sqlite3_int64)f.mtime);
        if (id.empty()) sqlite3_bind_null(m_indexStmt, 6);
        else sqlite3_bind_text(m_indexStmt, 6, id.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(m_indexStmt, 7, r.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_step(m_indexStmt);
    }

    void put(const FileRec &f)
    {
        if (!m_db || !m_putStmt || f.hash.empty()) return;
        sqlite3_reset(m_putStmt);
        sqlite3_clear_bindings(m_putStmt);

        const std::string p = Utf8(f.path);
        const std::wstring id = f.idKnown ? f.id : L"";
        const std::string idUtf8 = Utf8(id);
        sqlite3_bind_text(m_putStmt, 1, p.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(m_putStmt, 2, (sqlite3_int64)f.size);
        sqlite3_bind_int64(m_putStmt, 3, (sqlite3_int64)f.mtime);
        if (idUtf8.empty()) sqlite3_bind_null(m_putStmt, 4);
        else sqlite3_bind_text(m_putStmt, 4, idUtf8.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(m_putStmt, 5, f.hash.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_step(m_putStmt);
    }

    bool isOpen() const { return m_db != nullptr; }

    // 重建 dup_groups / dup_members（只保留最近一次 dups 结果）
    bool replaceDupGroups(const std::vector<DupGroup> &groups)
    {
        if (!m_db) return false;
        if (!exec("BEGIN")) return false;
        if (!exec("DELETE FROM dup_members; DELETE FROM dup_groups;")) {
            exec("ROLLBACK");
            return false;
        }

        sqlite3_stmt *gstmt = nullptr;
        sqlite3_stmt *mstmt = nullptr;
        const char *gsql =
            "INSERT INTO dup_groups(size,hash,count,distinct_ids,logical_bytes,real_bytes,shared_bytes,created_at)"
            " VALUES(?,?,?,?,?,?,?,strftime('%s','now'))";
        const char *msql = "INSERT INTO dup_members(group_id,path,role) VALUES(?,?,'member')";
        if (sqlite3_prepare_v2(m_db, gsql, -1, &gstmt, nullptr) != SQLITE_OK
            || sqlite3_prepare_v2(m_db, msql, -1, &mstmt, nullptr) != SQLITE_OK) {
            if (gstmt) sqlite3_finalize(gstmt);
            if (mstmt) sqlite3_finalize(mstmt);
            exec("ROLLBACK");
            return false;
        }

        bool ok = true;
        for (const auto &g : groups) {
            sqlite3_reset(gstmt);
            sqlite3_clear_bindings(gstmt);
            sqlite3_bind_int64(gstmt, 1, (sqlite3_int64)g.size);
            sqlite3_bind_text(gstmt, 2, g.hash.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_int(gstmt, 3, (int)g.files.size());
            sqlite3_bind_int(gstmt, 4, g.distinct);
            sqlite3_bind_int64(gstmt, 5, (sqlite3_int64)g.logical);
            sqlite3_bind_int64(gstmt, 6, (sqlite3_int64)g.real);
            sqlite3_bind_int64(gstmt, 7, (sqlite3_int64)g.shared);
            if (sqlite3_step(gstmt) != SQLITE_DONE) { ok = false; break; }

            const sqlite3_int64 groupId = sqlite3_last_insert_rowid(m_db);
            for (const auto &f : g.files) {
                sqlite3_reset(mstmt);
                sqlite3_clear_bindings(mstmt);
                sqlite3_bind_int64(mstmt, 1, groupId);
                const std::string p = Utf8(f.path);
                sqlite3_bind_text(mstmt, 2, p.c_str(), -1, SQLITE_TRANSIENT);
                if (sqlite3_step(mstmt) != SQLITE_DONE) { ok = false; break; }
            }
            if (!ok) break;
        }

        sqlite3_finalize(gstmt);
        sqlite3_finalize(mstmt);
        if (!ok) {
            exec("ROLLBACK");
            return false;
        }
        return exec("COMMIT");
    }

    void close()
    {
        if (m_indexStmt) {
            sqlite3_finalize(m_indexStmt);
            m_indexStmt = nullptr;
        }
        if (m_putStmt) {
            sqlite3_finalize(m_putStmt);
            m_putStmt = nullptr;
        }
        if (m_deleteIndexStmt) {
            sqlite3_finalize(m_deleteIndexStmt);
            m_deleteIndexStmt = nullptr;
        }
        if (m_deleteFileStmt) {
            sqlite3_finalize(m_deleteFileStmt);
            m_deleteFileStmt = nullptr;
        }
        if (m_metaStmt) {
            sqlite3_finalize(m_metaStmt);
            m_metaStmt = nullptr;
        }
        if (m_db) {
            sqlite3_close(m_db);
            m_db = nullptr;
        }
    }

private:
    sqlite3 *m_db = nullptr;
    sqlite3_stmt *m_indexStmt = nullptr;
    sqlite3_stmt *m_putStmt = nullptr;
    sqlite3_stmt *m_deleteIndexStmt = nullptr;
    sqlite3_stmt *m_deleteFileStmt = nullptr;
    sqlite3_stmt *m_metaStmt = nullptr;
};

static bool PathStartsWith(const std::wstring &path, const std::wstring &prefix)
{
    if (prefix.empty() || path.size() < prefix.size()) return false;
    if (_wcsnicmp(path.c_str(), prefix.c_str(), prefix.size()) != 0) return false;
    if (path.size() == prefix.size()) return true;
    return path[prefix.size()] == L'\\' || path[prefix.size()] == L'/';
}

static int RunDups(const std::wstring &root, double minMb, const std::wstring &outFileIn,
                   const std::wstring &dbPath, int threads, const std::wstring &exclude)
{
    const uint64_t minSize = (uint64_t)(minMb * 1024.0 * 1024.0);
    std::wcout << L"DunScan C++ dups（只读）: " << root << L"\n";
    std::wcout << L"最小大小: " << minMb << L" MB\n";
    std::wcout << L"缓存: " << (dbPath.empty() ? L"(关闭)" : dbPath) << L"\n";
    if (!exclude.empty()) std::wcout << L"排除: " << exclude << L"\n";

    HashDb db;
    if (!dbPath.empty()) {
        if (!db.open(dbPath)) {
            std::wcout << L"缓存打开失败，继续不使用缓存。\n";
        }
    }

    auto start = std::chrono::steady_clock::now();
    std::vector<FileRec> files = Enumerate(root, minSize);
    if (!exclude.empty()) {
        const size_t before = files.size();
        files.erase(std::remove_if(files.begin(), files.end(),
            [&](const FileRec &f) { return PathStartsWith(f.path, exclude); }),
            files.end());
        std::wcout << L"排除隔离区: " << (before - files.size()) << L" 个文件\n";
    }
    std::wcout << L"枚举: " << files.size() << L" 个文件, "
               << std::fixed << std::setprecision(1)
               << std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count()
               << L"s\n";

    std::map<uint64_t, std::vector<FileRec>> bySize;
    for (auto &f : files) bySize[f.size].push_back(std::move(f));

    std::vector<FileRec> candidates;
    for (auto &kv : bySize) {
        if (kv.second.size() < 2) continue;
        for (auto &f : kv.second) candidates.push_back(std::move(f));
    }
    std::wcout << L"大小初筛: " << candidates.size() << L" 个候选\n";

    // 先查哈希缓存；只对未命中/失效的文件做全量哈希
    size_t cacheHits = 0;
    std::vector<FileRec *> toHash;
    for (auto &f : candidates) {
        if (db.get(f, f.hash)) {
            ++cacheHits;
        } else {
            toHash.push_back(&f);
        }
    }

    int hw = (int)std::thread::hardware_concurrency();
    if (threads <= 0) threads = std::max(1, std::min(8, hw > 0 ? hw : 1));
    threads = std::max(1, std::min(threads, 32));

    std::wcout << L"哈希: " << toHash.size() << L" 个（缓存命中 " << cacheHits
               << L"），线程 " << threads << L"\n";

    std::atomic<size_t> next{0};
    auto worker = [&]() {
        for (;;) {
            size_t i = next.fetch_add(1);
            if (i >= toHash.size()) break;
            HashFile(toHash[i]->path, toHash[i]->hash);
        }
    };
    std::vector<std::thread> pool;
    for (int i = 0; i < threads; ++i) pool.emplace_back(worker);
    for (auto &t : pool) t.join();

    // 哈希结果写回 SQLite（单线程写，避免锁竞争）
    for (auto *f : toHash) db.put(*f);

    std::map<std::string, std::vector<FileRec>> byHash;
    for (auto &f : candidates) {
        if (f.hash.empty()) continue;
        std::string key = std::to_string(f.size) + "|" + f.hash;
        byHash[key].push_back(std::move(f));
    }

    std::vector<DupGroup> groups;
    for (auto &kv : byHash) {
        if (kv.second.size() < 2) continue;
        DupGroup g;
        g.files = std::move(kv.second);
        g.size = g.files[0].size;
        g.hash = g.files[0].hash;

        std::set<std::wstring> ids;
        g.idsKnown = true;
        for (const auto &f : g.files) {
            if (f.idKnown) ids.insert(f.id);
            else g.idsKnown = false;
        }
        g.distinct = (int)ids.size();
        g.logical = g.size * (g.files.size() - 1);
        if (g.idsKnown) {
            uint64_t physical = (uint64_t)std::max(1, g.distinct);
            g.real = g.size * (physical - 1);
            g.shared = g.logical - g.real;
        }
        groups.push_back(std::move(g));
    }

    std::sort(groups.begin(), groups.end(), [](const DupGroup &a, const DupGroup &b) {
        return a.logical > b.logical;
    });

    uint64_t logicalTotal = 0, realTotal = 0, sharedTotal = 0;
    int unknownGroups = 0;
    for (const auto &g : groups) {
        logicalTotal += g.logical;
        if (g.idsKnown) {
            realTotal += g.real;
            sharedTotal += g.shared;
        } else {
            ++unknownGroups;
        }
    }

    std::wstring outFile = outFileIn;
    if (outFile.empty()) {
        outFile = L"DunScan-dups-" + NowStamp() + L".csv";
    }

    std::ofstream ofs(fs::path(outFile), std::ios::binary);
    if (!ofs) {
        std::wcerr << L"无法写 CSV: " << outFile << L"\n";
        return 1;
    }
    ofs << "\xEF\xBB\xBF";
    ofs << "group,sizeBytes,count,logicalWasteBytes,realWasteBytes,sharedBytes,distinctFileIds,hash,paths\n";
    int index = 0;
    for (const auto &g : groups) {
        ++index;
        ofs << index << ','
            << g.size << ','
            << g.files.size() << ','
            << g.logical << ','
            << (g.idsKnown ? std::to_string(g.real) : std::string("-1")) << ','
            << (g.idsKnown ? std::to_string(g.shared) : std::string("-1")) << ','
            << g.distinct << ','
            << Csv(g.hash) << ',';
        std::string paths;
        for (size_t i = 0; i < g.files.size(); ++i) {
            if (i) paths += " | ";
            paths += Utf8(g.files[i].path);
        }
        ofs << Csv(paths) << '\n';
    }
    ofs.close();

    auto gb = [](uint64_t bytes) {
        std::ostringstream ss;
        ss << std::fixed << std::setprecision(2) << (bytes / (1024.0 * 1024.0 * 1024.0)) << " GB";
        return ss.str();
    };
    auto mb = [](uint64_t bytes) {
        std::ostringstream ss;
        ss << std::fixed << std::setprecision(1) << (bytes / (1024.0 * 1024.0)) << " MB";
        return ss.str();
    };

    if (db.isOpen()) {
        if (!db.replaceDupGroups(groups)) {
            std::wcerr << L"写入 dup_groups/dup_members 失败\n";
        }
    }

    size_t duplicateFiles = 0;
    for (const auto &g : groups) duplicateFiles += g.files.size();
    std::wcout << L"重复组: " << groups.size()
               << L"；重复文件: " << duplicateFiles << L"\n";
    std::wcout << L"逻辑可省: " << gb(logicalTotal).c_str() << L"\n";
    std::wcout << L"真实可省: " << mb(realTotal).c_str();
    if (unknownGroups) std::wcout << L"（" << unknownGroups << L" 组 File ID 未知）";
    std::wcout << L"\n";
    std::wcout << L"已共享:   " << gb(sharedTotal).c_str() << L"\n";
    std::wcout << L"CSV: " << fs::absolute(fs::path(outFile)).wstring() << L"\n";

    std::wcout << L"\nTop 组（逻辑）:\n";
    for (size_t i = 0; i < groups.size() && i < 15; ++i) {
        const auto &g = groups[i];
        std::wcout << L"  " << std::setw(10) << mb(g.size).c_str()
                   << L" x" << g.files.size()
                   << L"  logic=" << mb(g.logical).c_str()
                   << L"  real=";
        if (g.idsKnown) {
            std::wcout << mb(g.real).c_str();
        } else {
            std::wcout << L"?";
        }
        std::wcout << L"  ids=" << g.distinct << L"\n";
    }

    return 0;
}

static int RunIndex(const std::vector<std::wstring> &roots, const std::wstring &dbPath)
{
    std::wcout << L"DunScan C++ index（只读）\n";
    std::wcout << L"索引 DB: " << dbPath << L"\n";
    std::wcout << L"根目录: " << roots.size() << L" 个\n";
    int scanThreads = (int)std::thread::hardware_concurrency();
    if (scanThreads < 2) scanThreads = 2;
    if (scanThreads > 8) scanThreads = 8;
    std::wcout << L"并行枚举: " << scanThreads << L" 线程\n";

    HashDb db;
    if (!db.open(dbPath)) {
        return 1;
    }

    auto start = std::chrono::steady_clock::now();

    if (!db.exec("BEGIN")) {
        std::wcerr << L"SQLite BEGIN 失败\n";
        return 1;
    }

    size_t done = 0;
    size_t skipped = 0;
    size_t updated = 0;
    size_t removed = 0;

    for (const auto &root : roots) {
        std::unordered_map<std::wstring, HashDb::IndexRow> existing;
        db.loadIndex(root, existing);

        std::vector<FileRec> files = EnumerateParallel(root, 0, false, scanThreads);
        std::wcout << L"  " << root << L": " << files.size() << L" 个文件（已有 "
                   << existing.size() << L"）\n";

        for (const auto &f : files) {
            auto it = existing.find(f.path);
            const bool same = (it != existing.end()
                               && it->second.size == (sqlite3_int64)f.size
                               && it->second.mtime == (sqlite3_int64)f.mtime);
            if (same) {
                existing.erase(it);
                ++skipped;
            } else {
                const fs::path p(f.path);
                std::wstring name = p.filename().wstring();
                std::wstring ext = p.extension().wstring();
                if (!ext.empty() && ext[0] == L'.') ext.erase(ext.begin());
                std::transform(ext.begin(), ext.end(), ext.begin(),
                               [](wchar_t c) { return (wchar_t)std::towlower(c); });
                db.putIndex(f, root, name, ext);
                if (it != existing.end()) existing.erase(it);
                ++updated;
            }
            ++done;
        }

        for (const auto &left : existing) {
            db.removeIndex(left.first);
            ++removed;
        }
    }

    if (!db.exec("COMMIT")) {
        std::wcerr << L"SQLite COMMIT 失败\n";
        return 1;
    }

    const double seconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::string rootsJoined;
    for (size_t i = 0; i < roots.size(); ++i) {
        if (i) rootsJoined += " | ";
        rootsJoined += Utf8(roots[i]);
    }
    db.setMeta("index_last_run", std::to_string((long long)std::time(nullptr)));
    db.setMeta("index_last_stats",
               "files=" + std::to_string(done)
               + " skipped=" + std::to_string(skipped)
               + " updated=" + std::to_string(updated)
               + " removed=" + std::to_string(removed)
               + " seconds=" + std::to_string((int)seconds));
    db.setMeta("index_last_roots", rootsJoined);

    std::wcout << L"索引完成: " << done << L" 个文件（跳过 " << skipped
               << L", 新增/更新 " << updated << L", 删除 " << removed << L"）, "
               << std::fixed << std::setprecision(1) << seconds << L"s\n";
    return 0;
}

static int RunSpace(const std::wstring &root, int top, const std::wstring &outFileIn)
{
    if (top < 1) top = 1;
    std::wcout << L"DunScan C++ space（只读）: " << root << L"\n";

    struct Child {
        std::wstring name;
        std::wstring path;
        std::wstring type;
        uint64_t bytes = 0;
        uint64_t files = 0;
    };
    std::vector<Child> children;
    std::vector<FileRec> topFiles;

    std::error_code ec;
    fs::directory_iterator it(fs::path(root), fs::directory_options::skip_permission_denied, ec);
    if (ec) {
        std::wcerr << L"无法读取目录: " << root << L"\n";
        return 1;
    }

    const fs::directory_iterator end;
    for (; it != end; it.increment(ec)) {
        if (ec) { ec.clear(); continue; }
        const fs::directory_entry &entry = *it;
        std::error_code ec2;
        fs::file_status st = entry.symlink_status(ec2);
        if (ec2) continue;

        Child c;
        c.name = entry.path().filename().wstring();
        c.path = entry.path().wstring();

        DWORD attr = GetFileAttributesW(c.path.c_str());
        if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_REPARSE_POINT)) {
            c.type = L"Reparse";
            children.push_back(c);
            continue;
        }

        if (fs::is_directory(st)) {
            c.type = L"Directory";
            std::vector<FileRec> sub = Enumerate(c.path, 0, false);
            c.bytes = SumSize(sub);
            c.files = sub.size();
            for (auto &f : sub) {
                if (topFiles.size() < (size_t)top * 2) {
                    topFiles.push_back(std::move(f));
                } else {
                    auto minIt = std::min_element(topFiles.begin(), topFiles.end(),
                        [](const FileRec &a, const FileRec &b) { return a.size < b.size; });
                    if (minIt != topFiles.end() && f.size > minIt->size) {
                        *minIt = std::move(f);
                    }
                }
            }
        } else if (fs::is_regular_file(st)) {
            c.type = L"File";
            std::error_code ec3;
            c.bytes = entry.file_size(ec3);
            c.files = 1;
            if (!ec3) {
                FileRec f;
                f.path = c.path;
                f.size = c.bytes;
                topFiles.push_back(std::move(f));
            }
        } else {
            c.type = L"Other";
        }
        children.push_back(std::move(c));
    }

    std::sort(children.begin(), children.end(), [](const Child &a, const Child &b) {
        return a.bytes > b.bytes;
    });
    std::sort(topFiles.begin(), topFiles.end(), [](const FileRec &a, const FileRec &b) {
        return a.size > b.size;
    });

    std::wstring outFile = outFileIn;
    if (outFile.empty()) outFile = L"DunScan-space-" + NowStamp() + L".csv";
    std::ofstream ofs(fs::path(outFile), std::ios::binary);
    if (!ofs) {
        std::wcerr << L"无法写 CSV: " << outFile << L"\n";
        return 1;
    }
    ofs << "\xEF\xBB\xBF";
    ofs << "type,name,bytes,files,path\n";
    for (const auto &c : children) {
        ofs << Csv(Utf8(c.type)) << ','
            << Csv(Utf8(c.name)) << ','
            << c.bytes << ','
            << c.files << ','
            << Csv(Utf8(c.path)) << '\n';
    }
    ofs.close();

    uint64_t total = 0;
    uint64_t totalFiles = 0;
    for (const auto &c : children) { total += c.bytes; totalFiles += c.files; }

    auto fmt = [](uint64_t bytes) {
        std::ostringstream ss;
        ss << std::fixed << std::setprecision(2)
           << (bytes >= 1024ULL * 1024 * 1024
                   ? bytes / (1024.0 * 1024.0 * 1024.0)
                   : bytes / (1024.0 * 1024.0))
           << (bytes >= 1024ULL * 1024 * 1024 ? " GB" : " MB");
        return ss.str();
    };

    std::wcout << L"扫描: " << fmt(total).c_str() << L" / " << totalFiles << L" 个文件\n\n";
    std::wcout << L"Top 子项（逻辑大小）:\n";
    for (int i = 0; i < (int)children.size() && i < top; ++i) {
        const auto &c = children[i];
        std::wcout << L"  " << std::setw(10) << fmt(c.bytes).c_str()
                   << L"  " << std::setw(8) << c.files
                   << L"  " << c.type
                   << L"  " << c.name << L"\n";
    }

    std::wcout << L"\nTop 文件（逻辑大小）:\n";
    for (size_t i = 0; i < topFiles.size() && i < 10; ++i) {
        std::wcout << L"  " << std::setw(10) << fmt(topFiles[i].size).c_str()
                   << L"  " << topFiles[i].path << L"\n";
    }
    std::wcout << L"\nCSV: " << fs::absolute(fs::path(outFile)).wstring() << L"\n";
    return 0;
}

static void Usage()
{
    std::wcout << L"DunScan C++ 0.1（只读原型，不删除文件）\n";
    std::wcout << L"  dunscan.exe dups  <目录> [minSizeMB] [out.csv] [--db cache.db] [--threads N] [--no-cache]\n";
    std::wcout << L"  dunscan.exe index <目录1> [目录2 ...] [--db cache.db]\n";
    std::wcout << L"  dunscan.exe space <目录> [top]       [out.csv]\n";
    std::wcout << L"\n";
    std::wcout << L"dups:  找字节级重复，并用 File ID 区分“已共享/真实独立”。\n";
    std::wcout << L"space: 按第一层目录/文件统计占用（逻辑大小，硬链接会重复计算）。\n";
    std::wcout << L"缓存: 默认 dunscan-cache.db；--db 指定路径，--no-cache 关闭。\n";
}

int main()
{
    SetConsoleOutputCP(CP_UTF8);
    _setmode(_fileno(stdout), _O_U8TEXT);
    _setmode(_fileno(stderr), _O_U8TEXT);

    int argc = 0;
    LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv || argc < 3) {
        Usage();
        if (argv) LocalFree(argv);
        return 1;
    }

    std::wstring cmd = argv[1];
    std::wstring root = argv[2];

    int rc = 1;
    if (cmd == L"dups") {
        double minMb = 0.0;
        std::wstring out;
        std::wstring db = L"dunscan-cache.db";
        int threads = 0;
        bool noCache = false;
        std::wstring exclude;

        int i = 3;
        if (i < argc && argv[i][0] != L'-') {
            minMb = wcstod(argv[i], nullptr);
            ++i;
        }
        if (i < argc && argv[i][0] != L'-') {
            out = argv[i];
            ++i;
        }
        for (; i < argc; ++i) {
            std::wstring a = argv[i];
            if (a == L"--db" && i + 1 < argc) {
                db = argv[++i];
            } else if (a == L"--threads" && i + 1 < argc) {
                threads = _wtoi(argv[++i]);
            } else if (a == L"--no-cache") {
                noCache = true;
            } else if (a == L"--exclude" && i + 1 < argc) {
                exclude = argv[++i];
                while (!exclude.empty()
                       && (exclude.back() == L'\\' || exclude.back() == L'/')) {
                    exclude.pop_back();
                }
            }
        }
        if (noCache) db.clear();
        rc = RunDups(root, minMb, out, db, threads, exclude);
    } else if (cmd == L"index") {
        std::wstring db = L"dunscan-cache.db";
        std::vector<std::wstring> roots;
        roots.push_back(root);
        for (int i = 3; i < argc; ++i) {
            std::wstring a = argv[i];
            if (a == L"--db" && i + 1 < argc) {
                db = argv[++i];
            } else {
                roots.push_back(a);
            }
        }
        rc = RunIndex(roots, db);
    } else if (cmd == L"space") {
        int top = 20;
        if (argc >= 4) top = _wtoi(argv[3]);
        std::wstring out = argc >= 5 ? argv[4] : L"";
        rc = RunSpace(root, top, out);
    } else {
        Usage();
    }

    LocalFree(argv);
    return rc;
}
