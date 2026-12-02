#include "searchdialog.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDrag>
#include <QFileDialog>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QImageReader>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QScreen>
#include <QMimeData>
#include <QMouseEvent>
#include <QPixmap>
#include <QProcess>
#include <QPushButton>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyle>
#include <QTableWidget>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QUrl>
#include <QVBoxLayout>

#include "sqlite3.h"

namespace {

QIcon fileIcon(const QString &path, const QSize &size, QWidget *owner)
{
    static const QStringList imageExts = {
        QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("png"),
        QStringLiteral("gif"), QStringLiteral("bmp"), QStringLiteral("webp"),
        QStringLiteral("ico"), QStringLiteral("tif"), QStringLiteral("tiff")
    };

    if (imageExts.contains(QFileInfo(path).suffix().toLower())) {
        QImageReader reader(path);
        reader.setAutoTransform(true);
        const QSize src = reader.size();
        if (src.isValid()) {
            QSize target = src;
            target.scale(size, Qt::KeepAspectRatio);
            reader.setScaledSize(target);
            const QImage img = reader.read();
            if (!img.isNull()) {
                return QIcon(QPixmap::fromImage(img));
            }
        }
    }
    static QFileIconProvider provider;
    const QIcon shellIcon = provider.icon(QFileInfo(path));
    if (!shellIcon.isNull()) return shellIcon;
    return owner->style()->standardIcon(QStyle::SP_FileIcon);
}

} // namespace

SearchDialog::SearchDialog(QWidget *parent, const QString &context)
    : QDialog(parent), m_context(context)
{
    setWindowTitle(QStringLiteral("囤囤鼠 · 搜索文件"));
    resize(1360, 740);
    if (QScreen *scr = screen()) {
        const QRect avail = scr->availableGeometry();
        resize(qMin(1360, avail.width() - 80), qMin(740, avail.height() - 80));
        move(avail.center() - QPoint(width() / 2, height() / 2));
    }

    m_query = new QLineEdit(this);
    m_query->setPlaceholderText(QStringLiteral("输入文件名/路径关键词，例如 报价、pdf、2026-12"));
    m_query->setClearButtonEnabled(true);

    m_type = new QComboBox(this);
    m_type->addItems({
        QStringLiteral("全部"),
        QStringLiteral("图片"),
        QStringLiteral("视频"),
        QStringLiteral("文档"),
        QStringLiteral("音频"),
        QStringLiteral("压缩包"),
        QStringLiteral("其他")
    });

    m_onlyReal = new QCheckBox(QStringLiteral("只看真实重复"), this);

    m_search = new QPushButton(QStringLiteral("搜索"), this);
    m_index = new QPushButton(QStringLiteral("索引目录…"), this);
    m_indexHome = new QPushButton(QStringLiteral("索引用户目录"), this);
    m_cancelIndex = new QPushButton(QStringLiteral("取消索引"), this);
    m_cancelIndex->setEnabled(false);
    m_open = new QPushButton(QStringLiteral("打开"), this);
    m_reveal = new QPushButton(QStringLiteral("定位"), this);
    m_tagChat = new QPushButton(QStringLiteral("标记聊天…"), this);
    m_copyPaths = new QPushButton(QStringLiteral("复制路径"), this);
    m_open->setEnabled(false);
    m_reveal->setEnabled(false);
    m_tagChat->setEnabled(false);
    m_copyPaths->setEnabled(false);

    auto *top = new QHBoxLayout;
    top->addWidget(m_query, 1);
    top->addWidget(m_type);
    top->addWidget(m_onlyReal);
    top->addWidget(m_search);
    top->addWidget(m_index);
    top->addWidget(m_indexHome);
    top->addWidget(m_cancelIndex);

    m_summary = new QLabel(QStringLiteral("先点“索引目录…”建立索引，再搜索。索引只读。"), this);
    m_summary->setWordWrap(true);

    auto *layout = new QVBoxLayout(this);
    if (!m_context.isEmpty()) {
        auto *contextLabel = new QLabel(QStringLiteral("当前窗口：%1（聊天过滤后续接入）").arg(m_context), this);
        contextLabel->setWordWrap(true);
        contextLabel->setStyleSheet(QStringLiteral("color:#8A5A3B; padding:2px 0;"));
        layout->addWidget(contextLabel);
    }

    m_table = new QTableWidget(this);
    m_table->setColumnCount(8);
    m_table->setHorizontalHeaderLabels({
        QStringLiteral("文件名"),
        QStringLiteral("大小"),
        QStringLiteral("修改时间"),
        QStringLiteral("重复份数"),
        QStringLiteral("真实可省"),
        QStringLiteral("已共享"),
        QStringLiteral("聊天标签"),
        QStringLiteral("路径")
    });
    m_table->horizontalHeader()->setStretchLastSection(true);
    for (int c = 0; c < 7; ++c) {
        m_table->horizontalHeader()->setSectionResizeMode(c, QHeaderView::Interactive);
    }
    m_table->horizontalHeader()->setSectionResizeMode(7, QHeaderView::Stretch);
    m_table->horizontalHeader()->setMinimumSectionSize(40);
    m_table->setColumnWidth(0, 300);
    m_table->setColumnWidth(1, 70);
    m_table->setColumnWidth(2, 135);
    m_table->setColumnWidth(3, 70);
    m_table->setColumnWidth(4, 80);
    m_table->setColumnWidth(5, 70);
    m_table->setColumnWidth(6, 100);
    m_table->setMinimumWidth(0);
    m_table->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    m_table->verticalHeader()->setVisible(false);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_table->setAlternatingRowColors(true);
    m_table->setIconSize(QSize(48, 48));
    m_table->verticalHeader()->setDefaultSectionSize(54);

    m_grid = new QListWidget(this);
    m_grid->setViewMode(QListView::IconMode);
    m_grid->setIconSize(QSize(112, 112));
    m_grid->setGridSize(QSize(150, 164));
    m_grid->setResizeMode(QListView::Adjust);
    m_grid->setMovement(QListView::Static);
    m_grid->setWordWrap(true);
    m_grid->setUniformItemSizes(true);
    m_grid->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_grid->setSpacing(6);

    m_stack = new QStackedWidget(this);
    m_stack->addWidget(m_table);
    m_stack->addWidget(m_grid);

    m_viewMode = new QComboBox(this);
    m_viewMode->addItems({QStringLiteral("列表"), QStringLiteral("缩略图")});

    m_recent = new QComboBox(this);
    m_recent->addItem(QStringLiteral("全部时间"), 0);
    m_recent->addItem(QStringLiteral("最近 7 天"), 7);
    m_recent->addItem(QStringLiteral("最近 30 天"), 30);

    m_tree = new QTreeWidget(this);
    m_tree->setHeaderLabel(QStringLiteral("索引目录"));
    m_tree->setMinimumWidth(220);
    m_tree->setUniformRowHeights(true);
    m_tree->setSelectionMode(QAbstractItemView::SingleSelection);

    auto *split = new QSplitter(Qt::Horizontal, this);
    split->addWidget(m_tree);
    split->addWidget(m_stack);
    split->setStretchFactor(0, 0);
    split->setStretchFactor(1, 1);
    split->setSizes({220, 1100});

    m_chatFilter = new QComboBox(this);

    auto *bottom = new QHBoxLayout;
    bottom->addWidget(new QLabel(QStringLiteral("视图"), this));
    bottom->addWidget(m_viewMode);
    bottom->addSpacing(10);
    bottom->addWidget(new QLabel(QStringLiteral("时间"), this));
    bottom->addWidget(m_recent);
    bottom->addSpacing(10);
    bottom->addWidget(new QLabel(QStringLiteral("聊天"), this));
    bottom->addWidget(m_chatFilter);
    bottom->addWidget(m_tagChat);
    bottom->addWidget(m_copyPaths);
    bottom->addSpacing(12);
    bottom->addWidget(m_open);
    bottom->addWidget(m_reveal);
    bottom->addStretch(1);
    auto *closeBtn = new QPushButton(QStringLiteral("关闭"), this);
    bottom->addWidget(closeBtn);

    layout->addLayout(top);
    layout->addWidget(m_summary);
    layout->addWidget(split, 1);
    layout->addLayout(bottom);

    m_debounce = new QTimer(this);
    m_debounce->setSingleShot(true);
    m_debounce->setInterval(280);

    connect(m_debounce, &QTimer::timeout, this, &SearchDialog::doSearch);
    connect(m_query, &QLineEdit::textChanged, this, [this]() { m_debounce->start(); });
    connect(m_query, &QLineEdit::returnPressed, this, &SearchDialog::doSearch);
    connect(m_onlyReal, &QCheckBox::stateChanged, this, [this]() { m_debounce->start(); });
    connect(m_search, &QPushButton::clicked, this, &SearchDialog::doSearch);
    connect(m_index, &QPushButton::clicked, this, &SearchDialog::indexDirectory);
    connect(m_indexHome, &QPushButton::clicked, this, &SearchDialog::indexHome);
    connect(m_cancelIndex, &QPushButton::clicked, this, &SearchDialog::cancelIndex);
    connect(m_open, &QPushButton::clicked, this, &SearchDialog::openSelected);
    connect(m_reveal, &QPushButton::clicked, this, &SearchDialog::revealSelected);
    connect(m_tagChat, &QPushButton::clicked, this, &SearchDialog::markChat);
    connect(m_copyPaths, &QPushButton::clicked, this, &SearchDialog::copyPaths);
    connect(m_table, &QTableWidget::doubleClicked, this, &SearchDialog::openSelected);
    connect(m_table, &QTableWidget::itemSelectionChanged, this, &SearchDialog::updateSelectionButtons);
    connect(m_grid, &QListWidget::doubleClicked, this, &SearchDialog::openSelected);
    connect(m_grid, &QListWidget::itemSelectionChanged, this, &SearchDialog::updateSelectionButtons);
    m_table->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_table, &QWidget::customContextMenuRequested, this,
            [this](const QPoint &p) { showItemMenu(m_table, p); });
    m_grid->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_grid, &QWidget::customContextMenuRequested, this,
            [this](const QPoint &p) { showItemMenu(m_grid, p); });
    connect(m_chatFilter, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this]() { m_debounce->start(); });
    connect(m_viewMode, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int index) { m_stack->setCurrentIndex(index); });
    connect(m_recent, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this]() { m_debounce->start(); });
    connect(m_tree, &QTreeWidget::itemSelectionChanged, this, &SearchDialog::onTreeSelectionChanged);
    connect(m_tree, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem *item) {
        populateTreeItem(item);
    });

    m_table->viewport()->installEventFilter(this);
    m_grid->viewport()->installEventFilter(this);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);

    m_indexProc = new QProcess(this);
    connect(m_indexProc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &SearchDialog::onIndexFinished);

    if (openDatabase()) {
        reloadRoots();
        reloadChatTags();
        refresh(QString());
    } else {
        m_summary->setText(QStringLiteral("无法打开索引数据库；请先建立索引。"));
    }
}

SearchDialog::~SearchDialog()
{
    if (m_db) {
        sqlite3_close(m_db);
        m_db = nullptr;
    }
}

QString SearchDialog::databasePath() const
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (dir.isEmpty()) dir = QDir::tempPath();
    QDir().mkpath(dir);
    return QDir(dir).filePath(QStringLiteral("dunscan-cache.db"));
}

bool SearchDialog::openDatabase()
{
    const QByteArray path = databasePath().toUtf8();
    if (sqlite3_open_v2(path.constData(), &m_db,
                        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr) != SQLITE_OK) {
        if (m_db) {
            sqlite3_close(m_db);
            m_db = nullptr;
        }
        return false;
    }
    sqlite3_busy_timeout(m_db, 3000);

    const char *schema =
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
        "CREATE INDEX IF NOT EXISTS idx_dup_members_path ON dup_members(path);"
        "CREATE TABLE IF NOT EXISTS chat_tags("
        "  path TEXT PRIMARY KEY,"
        "  chat TEXT NOT NULL,"
        "  updated_at INTEGER NOT NULL"
        ");";
    return sqlite3_exec(m_db, schema, nullptr, nullptr, nullptr) == SQLITE_OK;
}

QString SearchDialog::findDunscan() const
{
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        QDir(appDir).filePath(QStringLiteral("dunscan.exe")),
        QDir(appDir).filePath(QStringLiteral("../build/dunscan.exe")),
        QDir(QDir::currentPath()).filePath(QStringLiteral("build/dunscan.exe")),
        QDir(QDir::currentPath()).filePath(QStringLiteral("../build/dunscan.exe"))
    };
    for (const QString &p : candidates) {
        if (QFileInfo::exists(p)) return QDir::cleanPath(p);
    }
    return QString();
}

void SearchDialog::indexDirectory()
{
    const QString dir = QFileDialog::getExistingDirectory(
        this, QStringLiteral("选择要建立索引的目录"), QDir::homePath());
    if (dir.isEmpty()) return;
    startIndex({dir});
}

void SearchDialog::indexHome()
{
    startIndex({QDir::homePath()});
}

void SearchDialog::cancelIndex()
{
    if (m_indexProc->state() != QProcess::NotRunning) {
        m_indexProc->kill();
        m_summary->setText(QStringLiteral("已请求取消索引。"));
    }
}

void SearchDialog::startIndex(const QStringList &paths)
{
    if (paths.isEmpty()) return;

    const QString exe = findDunscan();
    if (exe.isEmpty()) {
        QMessageBox::critical(this, QStringLiteral("找不到 dunscan.exe"),
                              QStringLiteral("请把 dunscan.exe 放到 DunDun.exe 同目录。"));
        return;
    }

    m_index->setEnabled(false);
    m_indexHome->setEnabled(false);
    m_cancelIndex->setEnabled(true);
    m_search->setEnabled(false);
    m_summary->setText(QStringLiteral("正在索引 %1 个目录…（可点“取消索引”；整个用户目录可能几分钟）").arg(paths.size()));

    QStringList args;
    args << QStringLiteral("index");
    for (const QString &p : paths) {
        args << QDir::toNativeSeparators(p);
    }
    args << QStringLiteral("--db")
         << QDir::toNativeSeparators(databasePath());
    m_indexProc->setProgram(exe);
    m_indexProc->setArguments(args);
    m_indexProc->start();
}

void SearchDialog::onIndexFinished(int exitCode, QProcess::ExitStatus status)
{
    m_index->setEnabled(true);
    m_indexHome->setEnabled(true);
    m_cancelIndex->setEnabled(false);
    m_search->setEnabled(true);

    const QByteArray err = m_indexProc->readAllStandardError();
    if (status != QProcess::NormalExit || exitCode != 0) {
        m_summary->setText(QStringLiteral("索引失败（退出码 %1）。").arg(exitCode));
        if (!err.isEmpty()) {
            QMessageBox::warning(this, QStringLiteral("索引失败"), QString::fromUtf8(err));
        }
        return;
    }

    m_summary->setText(QStringLiteral("索引完成。"));
    reloadRoots();
    reloadChatTags();
    refresh(m_query->text().trimmed());
}

void SearchDialog::doSearch()
{
    m_debounce->stop();
    refresh(m_query->text().trimmed());
}

void SearchDialog::reloadRoots()
{
    if (!m_db) return;

    const bool blocked = m_tree->blockSignals(true);
    m_tree->clear();

    auto *all = new QTreeWidgetItem(m_tree);
    all->setText(0, QStringLiteral("全部文件"));
    all->setData(0, Qt::UserRole, QString());
    m_tree->addTopLevelItem(all);

    sqlite3_stmt *stmt = nullptr;
    const char *sql =
        "SELECT DISTINCT root FROM search_files "
        "WHERE root IS NOT NULL AND root <> '' ORDER BY root";
    if (sqlite3_prepare_v2(m_db, sql, -1, &stmt, nullptr) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            const QString root = QString::fromUtf8((const char *)sqlite3_column_text(stmt, 0));
            if (root.isEmpty()) continue;
            auto *item = new QTreeWidgetItem(m_tree);
            item->setText(0, QDir::toNativeSeparators(root));
            item->setToolTip(0, QDir::toNativeSeparators(root));
            item->setData(0, Qt::UserRole, root);
            item->addChild(new QTreeWidgetItem(QStringList{QStringLiteral("…")}));
            m_tree->addTopLevelItem(item);
        }
        sqlite3_finalize(stmt);
    }

    m_tree->setCurrentItem(all);
    all->setSelected(true);
    m_scopePath.clear();
    m_tree->blockSignals(blocked);
}

void SearchDialog::onTreeSelectionChanged()
{
    const QList<QTreeWidgetItem *> selected = m_tree->selectedItems();
    if (selected.isEmpty()) return;
    m_scopePath = selected.first()->data(0, Qt::UserRole).toString();
    m_debounce->start();
}

void SearchDialog::populateTreeItem(QTreeWidgetItem *item)
{
    if (!item) return;
    const QString path = item->data(0, Qt::UserRole).toString();
    if (path.isEmpty()) return;

    if (item->childCount() == 1
        && item->child(0)->data(0, Qt::UserRole).toString().isEmpty()) {
        delete item->takeChild(0);
    } else if (item->childCount() > 0) {
        return;
    }

    const QFileInfoList dirs = QDir(path).entryInfoList(
        QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    int count = 0;
    for (const QFileInfo &fi : dirs) {
        if (++count > 300) break;
        if (fi.isSymLink()) continue;
        auto *child = new QTreeWidgetItem(item);
        child->setText(0, fi.fileName());
        child->setToolTip(0, QDir::toNativeSeparators(fi.absoluteFilePath()));
        child->setData(0, Qt::UserRole, fi.absoluteFilePath());
        child->addChild(new QTreeWidgetItem(QStringList{QStringLiteral("…")}));
    }
}

void SearchDialog::reloadChatTags()
{
    if (!m_db || !m_chatFilter) return;

    const QString previous = m_chatFilter->currentData().toString();
    const bool blocked = m_chatFilter->blockSignals(true);
    m_chatFilter->clear();
    m_chatFilter->addItem(QStringLiteral("全部聊天"), QString());
    m_chatFilter->addItem(QStringLiteral("未标记"), QStringLiteral("__untagged__"));

    sqlite3_stmt *stmt = nullptr;
    const char *sql = "SELECT DISTINCT chat FROM chat_tags ORDER BY chat";
    if (sqlite3_prepare_v2(m_db, sql, -1, &stmt, nullptr) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            const QString chat = QString::fromUtf8((const char *)sqlite3_column_text(stmt, 0));
            if (!chat.isEmpty()) m_chatFilter->addItem(chat, chat);
        }
        sqlite3_finalize(stmt);
    }
    const int index = m_chatFilter->findData(previous);
    m_chatFilter->setCurrentIndex(index >= 0 ? index : 0);
    m_chatFilter->blockSignals(blocked);
}

void SearchDialog::updateSelectionButtons()
{
    const int count = selectedPaths().size();
    const bool has = count > 0;
    m_open->setEnabled(has);
    m_reveal->setEnabled(has);
    m_tagChat->setEnabled(has);
    m_copyPaths->setEnabled(has);
    m_tagChat->setText(count > 1
                           ? QStringLiteral("标记聊天（%1）…").arg(count)
                           : QStringLiteral("标记聊天…"));
}

void SearchDialog::markChat()
{
    const QStringList paths = selectedPaths();
    if (paths.isEmpty() || !m_db) return;

    QString current;
    if (paths.size() == 1) {
        sqlite3_stmt *stmt = nullptr;
        if (sqlite3_prepare_v2(m_db, "SELECT chat FROM chat_tags WHERE path=?", -1, &stmt, nullptr) == SQLITE_OK) {
            const QByteArray p = paths.first().toUtf8();
            sqlite3_bind_text(stmt, 1, p.constData(), -1, SQLITE_TRANSIENT);
            if (sqlite3_step(stmt) == SQLITE_ROW) {
                current = QString::fromUtf8((const char *)sqlite3_column_text(stmt, 0));
            }
            sqlite3_finalize(stmt);
        }
    }

    bool ok = false;
    const QString chat = QInputDialog::getText(
        this, QStringLiteral("标记聊天"),
        QStringLiteral("将 %1 个文件标记为聊天/联系人/群名（留空清除标签）：").arg(paths.size()),
        QLineEdit::Normal, current, &ok).trimmed();
    if (!ok) return;

    sqlite3_stmt *stmt = nullptr;
    if (chat.isEmpty()) {
        sqlite3_prepare_v2(m_db, "DELETE FROM chat_tags WHERE path=?", -1, &stmt, nullptr);
    } else {
        sqlite3_prepare_v2(m_db,
            "INSERT OR REPLACE INTO chat_tags(path,chat,updated_at)"
            " VALUES(?,?,strftime('%s','now'))",
            -1, &stmt, nullptr);
    }

    if (stmt) {
        for (const QString &path : paths) {
            sqlite3_reset(stmt);
            sqlite3_clear_bindings(stmt);
            const QByteArray p = path.toUtf8();
            sqlite3_bind_text(stmt, 1, p.constData(), -1, SQLITE_TRANSIENT);
            if (!chat.isEmpty()) {
                const QByteArray c = chat.toUtf8();
                sqlite3_bind_text(stmt, 2, c.constData(), -1, SQLITE_TRANSIENT);
            }
            sqlite3_step(stmt);
        }
        sqlite3_finalize(stmt);
    }

    reloadChatTags();
    refresh(m_query->text().trimmed());
}

void SearchDialog::copyPaths()
{
    const QStringList paths = selectedPaths();
    if (paths.isEmpty()) return;
    QApplication::clipboard()->setText(paths.join(QLatin1Char('\n')));
    m_summary->setText(QStringLiteral("已复制 %1 条路径").arg(paths.size()));
}

void SearchDialog::refresh(const QString &query)
{
    if (!m_db) return;

    QStringList exts;
    const int type = m_type->currentIndex();
    if (type == 1) exts << "jpg" << "jpeg" << "png" << "gif" << "bmp" << "webp" << "heic" << "tif" << "tiff";
    else if (type == 2) exts << "mp4" << "mov" << "mkv" << "avi" << "wmv" << "flv" << "webm" << "m4v";
    else if (type == 3) exts << "pdf" << "doc" << "docx" << "xls" << "xlsx" << "ppt" << "pptx" << "txt" << "md" << "csv";
    else if (type == 4) exts << "mp3" << "wav" << "flac" << "m4a" << "ogg" << "aac";
    else if (type == 5) exts << "zip" << "rar" << "7z" << "tar" << "gz" << "bz2" << "xz";

    QString scopePattern;
    if (!m_scopePath.isEmpty()) {
        QString escaped = m_scopePath;
        escaped.replace(QStringLiteral("\\"), QStringLiteral("\\\\"));
        escaped.replace(QStringLiteral("%"), QStringLiteral("\\%"));
        escaped.replace(QStringLiteral("_"), QStringLiteral("\\_"));
        scopePattern = escaped + QStringLiteral("\\\\%");
    }
    const int recentDays = m_recent->currentData().toInt();
    const QString chatFilter = m_chatFilter->currentData().toString();

    QString sql = QStringLiteral(
        "SELECT sf.name,sf.size,sf.mtime,sf.path,"
        "COALESCE(dg.count,0),COALESCE(dg.real_bytes,0),COALESCE(dg.shared_bytes,0),"
        "COALESCE(ct.chat,'') "
        "FROM search_files sf "
        "LEFT JOIN dup_members dm ON dm.path=sf.path "
        "LEFT JOIN dup_groups dg ON dg.id=dm.group_id "
        "LEFT JOIN chat_tags ct ON ct.path=sf.path "
        "WHERE 1=1 ");
    if (!query.isEmpty()) {
        sql += QStringLiteral("AND (sf.name LIKE ? OR sf.path LIKE ?) ");
    }
    if (!scopePattern.isEmpty()) {
        sql += QStringLiteral("AND sf.path LIKE ? ESCAPE '\\' ");
    }
    if (recentDays > 0) {
        sql += QStringLiteral("AND sf.mtime >= ? ");
    }
    if (chatFilter == QStringLiteral("__untagged__")) {
        sql += QStringLiteral("AND ct.chat IS NULL ");
    } else if (!chatFilter.isEmpty()) {
        sql += QStringLiteral("AND ct.chat = ? ");
    }
    if (!exts.isEmpty()) {
        QStringList quoted;
        for (const QString &e : exts) quoted << QStringLiteral("'%1'").arg(e);
        sql += QStringLiteral("AND sf.ext IN (%1) ").arg(quoted.join(QStringLiteral(",")));
    }
    if (m_onlyReal->isChecked()) {
        sql += QStringLiteral("AND dg.real_bytes > 0 ");
    }
    sql += QStringLiteral("ORDER BY sf.mtime DESC LIMIT 500");

    sqlite3_stmt *stmt = nullptr;
    if (sqlite3_prepare_v2(m_db, sql.toUtf8().constData(), -1, &stmt, nullptr) != SQLITE_OK) {
        m_summary->setText(QStringLiteral("查询失败：%1").arg(QString::fromUtf8(sqlite3_errmsg(m_db))));
        return;
    }

    int bindIndex = 1;
    if (!query.isEmpty()) {
        const QByteArray pat = QStringLiteral("%%1%").arg(query).toUtf8();
        sqlite3_bind_text(stmt, bindIndex++, pat.constData(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, bindIndex++, pat.constData(), -1, SQLITE_TRANSIENT);
    }
    if (!scopePattern.isEmpty()) {
        const QByteArray pat = scopePattern.toUtf8();
        sqlite3_bind_text(stmt, bindIndex++, pat.constData(), -1, SQLITE_TRANSIENT);
    }
    if (recentDays > 0) {
        const qint64 ms = QDateTime::currentDateTime().addDays(-recentDays).toMSecsSinceEpoch();
        const qint64 cutoff = (ms + 11644473600000LL) * 10000LL;
        sqlite3_bind_int64(stmt, bindIndex++, cutoff);
    }
    if (chatFilter != QStringLiteral("__untagged__") && !chatFilter.isEmpty()) {
        const QByteArray c = chatFilter.toUtf8();
        sqlite3_bind_text(stmt, bindIndex++, c.constData(), -1, SQLITE_TRANSIENT);
    }

    m_table->setRowCount(0);
    m_grid->clear();
    m_paths.clear();
    int row = 0;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        const QString name = QString::fromUtf8((const char *)sqlite3_column_text(stmt, 0));
        const qint64 size = sqlite3_column_int64(stmt, 1);
        const qint64 ft = sqlite3_column_int64(stmt, 2);
        const QString path = QString::fromUtf8((const char *)sqlite3_column_text(stmt, 3));
        const int dupCount = (int)sqlite3_column_int(stmt, 4);
        const qint64 dupReal = sqlite3_column_int64(stmt, 5);
        const qint64 dupShared = sqlite3_column_int64(stmt, 6);
        const QString chat = QString::fromUtf8((const char *)sqlite3_column_text(stmt, 7));

        const qint64 msecs = (ft / 10000LL) - 11644473600000LL;
        const QString when = QDateTime::fromMSecsSinceEpoch(msecs).toString("yyyy-MM-dd HH:mm");

        m_table->insertRow(row);
        auto *nameItem = new QTableWidgetItem(name);
        const QIcon smallIcon = fileIcon(path, QSize(48, 48), this);
        if (!smallIcon.isNull()) {
            nameItem->setIcon(smallIcon);
            m_table->setRowHeight(row, 54);
        }
        m_table->setItem(row, 0, nameItem);
        m_table->setItem(row, 1, new QTableWidgetItem(formatBytes(size)));
        m_table->setItem(row, 2, new QTableWidgetItem(when));
        m_table->setItem(row, 3, new QTableWidgetItem(dupCount > 0 ? QString::number(dupCount) : QStringLiteral("—")));
        m_table->setItem(row, 4, new QTableWidgetItem(dupCount > 0 ? formatBytes(dupReal) : QStringLiteral("—")));
        m_table->setItem(row, 5, new QTableWidgetItem(dupCount > 0 ? formatBytes(dupShared) : QStringLiteral("—")));
        m_table->setItem(row, 6, new QTableWidgetItem(chat.isEmpty() ? QStringLiteral("—") : chat));
        auto *pathItem = new QTableWidgetItem(path);
        pathItem->setToolTip(path);
        m_table->setItem(row, 7, pathItem);

        auto *gridItem = new QListWidgetItem(
            fileIcon(path, QSize(112, 112), this),
            name + QLatin1Char('\n') + formatBytes(size));
        gridItem->setData(Qt::UserRole, path);
        QString tip = path;
        if (!chat.isEmpty()) tip += QStringLiteral("\n聊天：") + chat;
        if (dupCount > 0) {
            tip += QStringLiteral("\n重复 %1 份 | 真实 %2 | 已共享 %3")
                       .arg(dupCount)
                       .arg(formatBytes(dupReal))
                       .arg(formatBytes(dupShared));
        }
        gridItem->setToolTip(tip);
        gridItem->setTextAlignment(Qt::AlignHCenter);
        m_grid->addItem(gridItem);

        m_paths << path;
        ++row;
    }
    sqlite3_finalize(stmt);

    m_table->horizontalHeader()->setStretchLastSection(true);
    updateSelectionButtons();
    m_summary->setText(QStringLiteral("匹配 %1 条（最多 500）。双击打开；可把结果直接拖到微信/QQ 窗口发送。").arg(row));
}

bool SearchDialog::eventFilter(QObject *watched, QEvent *event)
{
    const bool isTable = (watched == m_table->viewport());
    const bool isGrid = (watched == m_grid->viewport());
    if (!isTable && !isGrid) {
        return QDialog::eventFilter(watched, event);
    }

    if (event->type() == QEvent::MouseButtonPress) {
        auto *me = static_cast<QMouseEvent *>(event);
        if (me->button() == Qt::LeftButton) {
            m_dragStart = me->pos();
            const QString clicked = isTable ? pathAtTable(me->pos()) : pathAtGrid(me->pos());
            const QStringList selected = selectedPaths();
            m_dragPaths = selected.contains(clicked) ? selected : QStringList{clicked};
        }
    } else if (event->type() == QEvent::MouseMove) {
        auto *me = static_cast<QMouseEvent *>(event);
        if ((me->buttons() & Qt::LeftButton)
            && !m_dragPaths.isEmpty()
            && (me->pos() - m_dragStart).manhattanLength() >= QApplication::startDragDistance()) {
            const QStringList paths = m_dragPaths;
            m_dragPaths.clear();
            startFileDrag(paths);
            return true;
        }
    } else if (event->type() == QEvent::MouseButtonRelease) {
        m_dragPaths.clear();
    }

    return QDialog::eventFilter(watched, event);
}

QString SearchDialog::pathAtTable(const QPoint &pos) const
{
    const QTableWidgetItem *item = m_table->itemAt(pos);
    if (!item) return QString();
    const int row = item->row();
    return (row >= 0 && row < m_paths.size()) ? m_paths.at(row) : QString();
}

QString SearchDialog::pathAtGrid(const QPoint &pos) const
{
    const QListWidgetItem *item = m_grid->itemAt(pos);
    return item ? item->data(Qt::UserRole).toString() : QString();
}

void SearchDialog::startFileDrag(const QStringList &paths)
{
    QList<QUrl> urls;
    for (const QString &path : paths) {
        if (!path.isEmpty() && QFileInfo::exists(path)) urls << QUrl::fromLocalFile(path);
    }
    if (urls.isEmpty()) return;

    auto *mime = new QMimeData;
    mime->setUrls(urls);

    auto *drag = new QDrag(this);
    drag->setMimeData(mime);
    const QIcon icon = fileIcon(urls.first().toLocalFile(), QSize(64, 64), this);
    const QPixmap pix = icon.pixmap(64, 64);
    if (!pix.isNull()) {
        drag->setPixmap(pix);
        drag->setHotSpot(QPoint(32, 32));
    }
    drag->exec(Qt::CopyAction, Qt::CopyAction);
    delete drag;
}

QString SearchDialog::selectedPath() const
{
    if (m_stack && m_stack->currentWidget() == m_grid) {
        const QListWidgetItem *item = m_grid->currentItem();
        return item ? item->data(Qt::UserRole).toString() : QString();
    }
    const int row = m_table->currentRow();
    if (row < 0 || row >= m_paths.size()) return QString();
    return m_paths.at(row);
}

QStringList SearchDialog::selectedPaths() const
{
    QStringList paths;
    if (m_stack && m_stack->currentWidget() == m_grid) {
        for (const QListWidgetItem *item : m_grid->selectedItems()) {
            const QString path = item->data(Qt::UserRole).toString();
            if (!path.isEmpty() && !paths.contains(path)) paths << path;
        }
        return paths;
    }

    const QModelIndexList rows = m_table->selectionModel()->selectedRows();
    for (const QModelIndex &index : rows) {
        const int row = index.row();
        if (row >= 0 && row < m_paths.size() && !paths.contains(m_paths.at(row))) {
            paths << m_paths.at(row);
        }
    }
    return paths;
}

void SearchDialog::showItemMenu(QWidget *view, const QPoint &pos)
{
    QStringList paths;
    if (view == m_table) {
        const int row = m_table->rowAt(pos.y());
        if (row >= 0 && !m_table->selectionModel()->isRowSelected(row, QModelIndex())) {
            m_table->clearSelection();
            m_table->selectRow(row);
        }
    } else if (view == m_grid) {
        QListWidgetItem *item = m_grid->itemAt(pos);
        if (item && !item->isSelected()) {
            m_grid->clearSelection();
            item->setSelected(true);
            m_grid->setCurrentItem(item);
        }
    }

    paths = selectedPaths();
    if (paths.isEmpty()) return;

    QMenu menu(this);
    QAction *openAct = menu.addAction(QStringLiteral("打开"));
    QAction *revealAct = menu.addAction(QStringLiteral("打开所在文件夹"));
    QAction *copyAct = menu.addAction(QStringLiteral("复制路径"));
    menu.addSeparator();
    QAction *tagAct = menu.addAction(paths.size() > 1
                                         ? QStringLiteral("批量标记聊天（%1）…").arg(paths.size())
                                         : QStringLiteral("标记聊天…"));
    QWidget *viewport = (view == m_table) ? m_table->viewport() : m_grid->viewport();
    QAction *chosen = menu.exec(viewport->mapToGlobal(pos));
    if (chosen == openAct) {
        openSelected();
    } else if (chosen == revealAct) {
        revealSelected();
    } else if (chosen == copyAct) {
        copyPaths();
    } else if (chosen == tagAct) {
        markChat();
    }
}

void SearchDialog::openSelected()
{
    const QString path = selectedPath();
    if (!path.isEmpty()) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    }
}

void SearchDialog::revealSelected()
{
    const QString path = selectedPath();
    if (path.isEmpty()) return;
    QProcess::startDetached(QStringLiteral("explorer.exe"),
                            QStringList() << (QStringLiteral("/select,") + QDir::toNativeSeparators(path)));
}

QString SearchDialog::formatBytes(qint64 bytes)
{
    if (bytes < 0) return QStringLiteral("?");
    if (bytes >= 1024LL * 1024 * 1024)
        return QString::number(bytes / (1024.0 * 1024 * 1024), 'f', 2) + QStringLiteral(" GB");
    if (bytes >= 1024LL * 1024)
        return QString::number(bytes / (1024.0 * 1024), 'f', 1) + QStringLiteral(" MB");
    if (bytes >= 1024)
        return QString::number(bytes / 1024.0, 'f', 1) + QStringLiteral(" KB");
    return QString::number(bytes) + QStringLiteral(" B");
}
