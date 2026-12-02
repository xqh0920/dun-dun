-- DunDun File Keeper · SQLite schema v1
-- 说明：
--   * 时间统一为 Unix 毫秒（INTEGER），避免时区问题。
--   * path_key 为应用层做 Unicode casefold 后的路径，用于 Windows 大小写不敏感去重。
--   * link_key = volume_serial + ':' + file_id；相同 link_key 表示已经是同一个物理文件（硬链接）。
--   * 所有“删除”默认走隔离区/回收站；本库只记录索引与动作，不存文件内容。
--
-- 执行：sqlite3 index.db < schema.sql
-- 迁移：PRAGMA user_version 记录版本；应用启动时按版本迁移。

PRAGMA journal_mode = WAL;
PRAGMA synchronous = NORMAL;
PRAGMA foreign_keys = ON;
PRAGMA busy_timeout = 5000;

-- ---------------------------------------------------------------------------
-- 元数据
-- ---------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS schema_meta (
  key   TEXT PRIMARY KEY,
  value TEXT NOT NULL
);

INSERT OR IGNORE INTO schema_meta(key, value) VALUES ('schema_version', '1');
INSERT OR IGNORE INTO schema_meta(key, value) VALUES ('created_at', strftime('%s','now') || '000');

-- ---------------------------------------------------------------------------
-- 根目录（微信/QQ/自定义）
-- ---------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS roots (
  id            INTEGER PRIMARY KEY,
  path          TEXT    NOT NULL,
  path_key      TEXT    NOT NULL UNIQUE,
  kind          TEXT    NOT NULL CHECK (kind IN ('wechat4','wechat3','qqnt','qqlegacy','custom')),
  account_label TEXT,
  enabled       INTEGER NOT NULL DEFAULT 1 CHECK (enabled IN (0,1)),
  created_at    INTEGER NOT NULL,
  last_scan_at  INTEGER
);

-- ---------------------------------------------------------------------------
-- 文件索引
-- ---------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS files (
  id             INTEGER PRIMARY KEY,
  root_id        INTEGER NOT NULL REFERENCES roots(id) ON DELETE CASCADE,
  path           TEXT    NOT NULL,
  path_key       TEXT    NOT NULL,
  name           TEXT    NOT NULL,
  ext            TEXT,
  volume_serial  INTEGER,
  file_id        TEXT,
  link_key       TEXT,
  size           INTEGER NOT NULL CHECK (size >= 0),
  mtime_ms       INTEGER,
  ctime_ms       INTEGER,
  attrs          INTEGER,
  hash_algo      TEXT,                 -- 'blake3' | 'sha256'
  hash           TEXT,                 -- 全量哈希 hex
  quick_hash     TEXT,                 -- 快速哈希 hex
  hash_state     INTEGER NOT NULL DEFAULT 0 CHECK (hash_state IN (0,1,2)),
                                        -- 0=未哈希 1=快速 2=全量
  phash          TEXT,                 -- 感知哈希（图片，后续）
  media_kind     TEXT,                 -- image/video/audio/document/archive/other
  width          INTEGER,
  height         INTEGER,
  duration_ms    INTEGER,
  content_text   TEXT,                 -- 可选：文档文本/OCR，用于搜索
  chat_hint      TEXT,                 -- 可选：聊天名/账号提示（不存聊天内容）
  source_kind    TEXT,                 -- wechat4/wechat3/qqnt/qqlegacy/custom
  first_seen_ms  INTEGER NOT NULL,
  last_seen_ms   INTEGER NOT NULL,
  status         TEXT NOT NULL DEFAULT 'active'
                 CHECK (status IN ('active','missing','quarantined','ignored')),
  UNIQUE (root_id, path_key)
);

CREATE INDEX IF NOT EXISTS idx_files_size     ON files(size);
CREATE INDEX IF NOT EXISTS idx_files_hash     ON files(hash);
CREATE INDEX IF NOT EXISTS idx_files_link     ON files(link_key);
CREATE INDEX IF NOT EXISTS idx_files_status   ON files(status);
CREATE INDEX IF NOT EXISTS idx_files_mtime    ON files(mtime_ms);
CREATE INDEX IF NOT EXISTS idx_files_name     ON files(name);
CREATE INDEX IF NOT EXISTS idx_files_root     ON files(root_id);

-- ---------------------------------------------------------------------------
-- 重复组
-- ---------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS duplicate_groups (
  id                INTEGER PRIMARY KEY,
  kind              TEXT    NOT NULL CHECK (kind IN ('exact','near_image','near_video','near_audio','near_doc')),
  hash              TEXT,
  size              INTEGER,
  member_count      INTEGER NOT NULL DEFAULT 0,
  shared_count      INTEGER NOT NULL DEFAULT 0,   -- 其中 link_key 相同的“已共享”路径数
  logical_waste_bytes INTEGER NOT NULL DEFAULT 0, -- 逻辑可省（不扣已共享）
  real_waste_bytes    INTEGER NOT NULL DEFAULT 0, -- 真实可省（只算独立副本）
  shared_bytes        INTEGER NOT NULL DEFAULT 0, -- 已共享、不可省
  confidence        REAL    NOT NULL DEFAULT 1.0,
  canonical_file_id INTEGER REFERENCES files(id) ON DELETE SET NULL,
  status            TEXT    NOT NULL DEFAULT 'open'
                    CHECK (status IN ('open','reviewed','actioned','ignored')),
  created_at        INTEGER NOT NULL,
  updated_at        INTEGER NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_groups_kind  ON duplicate_groups(kind);
CREATE INDEX IF NOT EXISTS idx_groups_real_waste ON duplicate_groups(real_waste_bytes);
CREATE INDEX IF NOT EXISTS idx_groups_hash  ON duplicate_groups(hash);

CREATE TABLE IF NOT EXISTS duplicate_members (
  group_id   INTEGER NOT NULL REFERENCES duplicate_groups(id) ON DELETE CASCADE,
  file_id    INTEGER NOT NULL REFERENCES files(id) ON DELETE CASCADE,
  role       TEXT    NOT NULL DEFAULT 'review'
             CHECK (role IN ('keep','duplicate','review','shared')),
  similarity REAL,
  reason     TEXT,
  PRIMARY KEY (group_id, file_id)
);

CREATE INDEX IF NOT EXISTS idx_members_file ON duplicate_members(file_id);

-- ---------------------------------------------------------------------------
-- 批次与动作日志（撤销/恢复的依据）
-- ---------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS batches (
  id          TEXT PRIMARY KEY,           -- UUID
  kind        TEXT NOT NULL,              -- clean/restore/scan
  mode        TEXT NOT NULL
              CHECK (mode IN ('dry_run','hardlink','quarantine','recycle','delete','move','mixed')),
  status      TEXT NOT NULL DEFAULT 'running'
              CHECK (status IN ('running','done','partial','failed','undone')),
  started_at  INTEGER NOT NULL,
  finished_at INTEGER,
  stats_json  TEXT,
  error       TEXT
);

CREATE INDEX IF NOT EXISTS idx_batches_status ON batches(status);

CREATE TABLE IF NOT EXISTS actions (
  id             INTEGER PRIMARY KEY,
  batch_id       TEXT    NOT NULL REFERENCES batches(id) ON DELETE CASCADE,
  seq            INTEGER NOT NULL,
  op             TEXT    NOT NULL CHECK (op IN ('hardlink','quarantine','restore','recycle','delete','move')),
  src_path       TEXT,
  dst_path       TEXT,
  canonical_path TEXT,
  file_id        TEXT,
  volume_serial  INTEGER,
  size           INTEGER,
  hash           TEXT,
  before_json    TEXT,
  after_json     TEXT,
  state          TEXT    NOT NULL DEFAULT 'planned'
                 CHECK (state IN ('planned','done','failed','skipped','undone','unknown')),
  error          TEXT,
  created_at     INTEGER NOT NULL,
  undone_at      INTEGER,
  UNIQUE (batch_id, seq)
);

CREATE INDEX IF NOT EXISTS idx_actions_batch ON actions(batch_id);
CREATE INDEX IF NOT EXISTS idx_actions_state ON actions(state);

-- ---------------------------------------------------------------------------
-- 隔离区
-- ---------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS quarantine (
  id              INTEGER PRIMARY KEY,
  action_id       INTEGER REFERENCES actions(id) ON DELETE SET NULL,
  original_path   TEXT    NOT NULL,
  quarantine_path TEXT    NOT NULL UNIQUE,
  hash            TEXT,
  size            INTEGER,
  reason          TEXT,
  expires_at      INTEGER,
  restored_at     INTEGER,
  created_at      INTEGER NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_quarantine_expires ON quarantine(expires_at);

-- ---------------------------------------------------------------------------
-- 标签（手动聊天/主题/重要度）
-- ---------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS tags (
  id         INTEGER PRIMARY KEY,
  name       TEXT    NOT NULL UNIQUE,
  color      TEXT,
  created_at INTEGER NOT NULL
);

CREATE TABLE IF NOT EXISTS file_tags (
  file_id INTEGER NOT NULL REFERENCES files(id) ON DELETE CASCADE,
  tag_id  INTEGER NOT NULL REFERENCES tags(id) ON DELETE CASCADE,
  PRIMARY KEY (file_id, tag_id)
);

CREATE INDEX IF NOT EXISTS idx_file_tags_tag ON file_tags(tag_id);

-- ---------------------------------------------------------------------------
-- 扫描记录
-- ---------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS scans (
  id           INTEGER PRIMARY KEY,
  root_id      INTEGER REFERENCES roots(id) ON DELETE SET NULL,
  mode         TEXT NOT NULL CHECK (mode IN ('full','incremental')),
  started_at   INTEGER NOT NULL,
  finished_at  INTEGER,
  files_seen   INTEGER NOT NULL DEFAULT 0,
  files_hashed INTEGER NOT NULL DEFAULT 0,
  bytes_hashed INTEGER NOT NULL DEFAULT 0,
  error        TEXT
);

CREATE INDEX IF NOT EXISTS idx_scans_started ON scans(started_at);

-- ---------------------------------------------------------------------------
-- 设置（key/value；JSON 值）
-- ---------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS settings (
  key   TEXT PRIMARY KEY,
  value TEXT NOT NULL
);

-- ---------------------------------------------------------------------------
-- 全文检索（FTS5 external content）
--   * trigram 适合中文子串；1–2 字查询由应用层用 LIKE 兜底。
-- ---------------------------------------------------------------------------
CREATE VIRTUAL TABLE IF NOT EXISTS files_fts USING fts5(
  name,
  path,
  chat_hint,
  content_text,
  content='files',
  content_rowid='id',
  tokenize='trigram'
);

CREATE TRIGGER IF NOT EXISTS files_ai AFTER INSERT ON files BEGIN
  INSERT INTO files_fts(rowid, name, path, chat_hint, content_text)
  VALUES (new.id, new.name, new.path, new.chat_hint, new.content_text);
END;

CREATE TRIGGER IF NOT EXISTS files_ad AFTER DELETE ON files BEGIN
  INSERT INTO files_fts(files_fts, rowid, name, path, chat_hint, content_text)
  VALUES ('delete', old.id, old.name, old.path, old.chat_hint, old.content_text);
END;

CREATE TRIGGER IF NOT EXISTS files_au AFTER UPDATE ON files BEGIN
  INSERT INTO files_fts(files_fts, rowid, name, path, chat_hint, content_text)
  VALUES ('delete', old.id, old.name, old.path, old.chat_hint, old.content_text);
  INSERT INTO files_fts(rowid, name, path, chat_hint, content_text)
  VALUES (new.id, new.name, new.path, new.chat_hint, new.content_text);
END;

-- ---------------------------------------------------------------------------
-- 常用视图
-- ---------------------------------------------------------------------------
CREATE VIEW IF NOT EXISTS v_duplicate_summary AS
SELECT
  g.id,
  g.kind,
  g.size,
  g.member_count,
  g.shared_count,
  g.logical_waste_bytes,
  g.real_waste_bytes,
  g.shared_bytes,
  g.status,
  f.path AS canonical_path
FROM duplicate_groups g
LEFT JOIN files f ON f.id = g.canonical_file_id;

CREATE VIEW IF NOT EXISTS v_shared_links AS
SELECT link_key, COUNT(*) AS path_count, SUM(size) AS logical_bytes
FROM files
WHERE status = 'active' AND link_key IS NOT NULL
GROUP BY link_key
HAVING COUNT(*) > 1;

PRAGMA user_version = 1;
