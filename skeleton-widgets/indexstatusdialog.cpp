#include "indexstatusdialog.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QProgressBar>
#include <QProcess>
#include <QTextCursor>
#include <QTextEdit>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QStandardPaths>
#include <QTableWidget>
#include <QUrl>
#include <QVBoxLayout>

#include "sqlite3.h"

IndexStatusDialog::IndexStatusDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("囤囤鼠 · 索引状态"));
    resize(760, 520);

    auto *title = new QLabel(QStringLiteral("索引状态"), this);
    title->setStyleSheet(QStringLiteral("font-size:18px; font-weight:600;"));

    m_path = new QLabel(this);
    m_path->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_path->setStyleSheet(QStringLiteral("color:#5E596A;"));
    m_path->setWordWrap(true);

    m_fileInfo = new QLabel(this);
    m_fileInfo->setStyleSheet(QStringLiteral("color:#777385;"));

    m_summary = new QLabel(this);
    m_summary->setStyleSheet(QStringLiteral("font-size:16px; font-weight:600;"));

    m_last = new QLabel(this);
    m_last->setWordWrap(true);
    m_last->setStyleSheet(QStringLiteral("color:#5E596A;"));

    m_roots = new QTableWidget(this);
    m_roots->setColumnCount(2);
    m_roots->setHorizontalHeaderLabels({
        QStringLiteral("索引根目录"),
        QStringLiteral("文件数")
    });
    m_roots->horizontalHeader()->setStretchLastSection(false);
    m_roots->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_roots->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_roots->verticalHeader()->setVisible(false);
    m_roots->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_roots->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_roots->setAlternatingRowColors(true);

    auto *refreshBtn = new QPushButton(QStringLiteral("刷新"), this);
    auto *openBtn = new QPushButton(QStringLiteral("打开缓存目录"), this);
    m_removeButton = new QPushButton(QStringLiteral("移除选中根"), this);
    m_cleanButton = new QPushButton(QStringLiteral("清理失效根"), this);
    m_rebuildButton = new QPushButton(QStringLiteral("重建选中根"), this);
    auto *closeBtn = new QPushButton(QStringLiteral("关闭"), this);
    connect(refreshBtn, &QPushButton::clicked, this, &IndexStatusDialog::refresh);
    connect(openBtn, &QPushButton::clicked, this, &IndexStatusDialog::openFolder);
    connect(m_removeButton, &QPushButton::clicked, this, &IndexStatusDialog::removeSelectedRoot);
    connect(m_cleanButton, &QPushButton::clicked, this, &IndexStatusDialog::cleanupMissingRoots);
    connect(m_rebuildButton, &QPushButton::clicked, this, &IndexStatusDialog::rebuildSelectedRoots);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);

    m_progress = new QProgressBar(this);
    m_progress->setRange(0, 0);
    m_progress->setVisible(false);

    m_log = new QTextEdit(this);
    m_log->setReadOnly(true);
    m_log->setMaximumHeight(90);
    m_log->setPlaceholderText(QStringLiteral("索引重建日志…"));

    m_process = new QProcess(this);
    connect(m_process, &QProcess::readyReadStandardOutput, this, &IndexStatusDialog::onRebuildOutput);
    connect(m_process, &QProcess::readyReadStandardError, this, &IndexStatusDialog::onRebuildOutput);
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &IndexStatusDialog::onRebuildFinished);

    auto *buttons = new QHBoxLayout;
    buttons->addWidget(refreshBtn);
    buttons->addWidget(openBtn);
    buttons->addSpacing(12);
    buttons->addWidget(m_removeButton);
    buttons->addWidget(m_cleanButton);
    buttons->addWidget(m_rebuildButton);
    buttons->addStretch(1);
    buttons->addWidget(closeBtn);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(title);
    layout->addWidget(m_path);
    layout->addWidget(m_fileInfo);
    layout->addSpacing(8);
    layout->addWidget(m_summary);
    layout->addWidget(m_last);
    layout->addSpacing(8);
    layout->addWidget(m_roots, 1);
    layout->addWidget(m_progress);
    layout->addWidget(m_log);
    layout->addLayout(buttons);

    refresh();
}

IndexStatusDialog::~IndexStatusDialog()
{
    if (m_db) {
        sqlite3_close(m_db);
        m_db = nullptr;
    }
}

QString IndexStatusDialog::databasePath() const
{
    QString app = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (app.isEmpty()) app = QDir::tempPath();
    return QDir(app).filePath(QStringLiteral("dunscan-cache.db"));
}

QString IndexStatusDialog::formatBytes(qint64 bytes) const
{
    if (bytes >= 1024LL * 1024 * 1024)
        return QString::number(bytes / (1024.0 * 1024 * 1024), 'f', 2) + QStringLiteral(" GB");
    if (bytes >= 1024LL * 1024)
        return QString::number(bytes / (1024.0 * 1024), 'f', 1) + QStringLiteral(" MB");
    if (bytes >= 1024)
        return QString::number(bytes / 1024.0, 'f', 1) + QStringLiteral(" KB");
    return QString::number(bytes) + QStringLiteral(" B");
}

void IndexStatusDialog::refresh()
{
    if (m_db) {
        sqlite3_close(m_db);
        m_db = nullptr;
    }
    m_roots->setRowCount(0);

    const QString path = databasePath();
    m_path->setText(QStringLiteral("缓存：") + QDir::toNativeSeparators(path));

    const QFileInfo fi(path);
    if (!fi.exists()) {
        m_fileInfo->setText(QStringLiteral("尚未建立缓存。去“高级搜索…”里索引目录。"));
        m_summary->setText(QStringLiteral("还没有索引"));
        m_last->clear();
        return;
    }

    m_fileInfo->setText(
        QStringLiteral("大小 %1  ·  文件更新时间 %2")
            .arg(formatBytes(fi.size()))
            .arg(fi.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm"))));

    const QByteArray p = path.toUtf8();
    if (sqlite3_open_v2(p.constData(), &m_db, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) {
        m_summary->setText(QStringLiteral("无法打开缓存"));
        return;
    }
    sqlite3_busy_timeout(m_db, 2000);

    qint64 count = 0;
    qint64 bytes = 0;
    sqlite3_stmt *stmt = nullptr;
    if (sqlite3_prepare_v2(m_db,
            "SELECT COUNT(*),COALESCE(SUM(size),0) FROM search_files",
            -1, &stmt, nullptr) == SQLITE_OK) {
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            count = sqlite3_column_int64(stmt, 0);
            bytes = sqlite3_column_int64(stmt, 1);
        }
        sqlite3_finalize(stmt);
    }

    int rootCount = 0;
    if (sqlite3_prepare_v2(m_db,
            "SELECT COALESCE(root,''),COUNT(*) FROM search_files GROUP BY root"
            " ORDER BY COUNT(*) DESC",
            -1, &stmt, nullptr) == SQLITE_OK) {
        int row = 0;
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            const QString root = QString::fromUtf8((const char *)sqlite3_column_text(stmt, 0));
            m_roots->insertRow(row);
            auto *r = new QTableWidgetItem(root.isEmpty() ? QStringLiteral("(未知)") : root);
            r->setToolTip(root);
            m_roots->setItem(row, 0, r);
            m_roots->setItem(row, 1, new QTableWidgetItem(
                QString::number(sqlite3_column_int64(stmt, 1))));
            ++row;
            ++rootCount;
        }
        sqlite3_finalize(stmt);
    }

    m_summary->setText(
        QStringLiteral("已索引 %1 个文件  ·  %2  ·  %3 个根目录")
            .arg(count).arg(formatBytes(bytes)).arg(rootCount));

    QString lastRun;
    QString stats;
    if (sqlite3_prepare_v2(m_db,
            "SELECT key,value FROM meta WHERE key IN ('index_last_run','index_last_stats')",
            -1, &stmt, nullptr) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            const QString key = QString::fromUtf8((const char *)sqlite3_column_text(stmt, 0));
            const QString value = QString::fromUtf8((const char *)sqlite3_column_text(stmt, 1));
            if (key == QStringLiteral("index_last_run")) lastRun = value;
            else if (key == QStringLiteral("index_last_stats")) stats = value;
        }
        sqlite3_finalize(stmt);
    }

    if (!lastRun.isEmpty()) {
        const qint64 secs = lastRun.toLongLong();
        lastRun = QDateTime::fromSecsSinceEpoch(secs).toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    } else {
        lastRun = fi.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    }

    QString statsText;
    const QStringList parts = stats.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (const QString &part : parts) {
        const QStringList kv = part.split(QLatin1Char('='));
        if (kv.size() != 2) continue;
        QString label = kv.at(0);
        if (label == QStringLiteral("files")) label = QStringLiteral("文件");
        else if (label == QStringLiteral("skipped")) label = QStringLiteral("跳过");
        else if (label == QStringLiteral("updated")) label = QStringLiteral("新增/更新");
        else if (label == QStringLiteral("removed")) label = QStringLiteral("删除");
        else if (label == QStringLiteral("seconds")) label = QStringLiteral("耗时（秒）");
        if (!statsText.isEmpty()) statsText += QStringLiteral("  ·  ");
        statsText += label + QStringLiteral(" ") + kv.at(1);
    }
    m_last->setText(
        QStringLiteral("上次索引：%1\n%2")
            .arg(lastRun, statsText.isEmpty() ? QStringLiteral("（旧版本索引，无统计）") : statsText));
}

bool IndexStatusDialog::removeRoots(const QStringList &rootsIn)
{
    QStringList roots = rootsIn;
    roots.removeDuplicates();
    roots.removeAll(QString());
    if (roots.isEmpty()) return false;

    if (m_db) {
        sqlite3_close(m_db);
        m_db = nullptr;
    }

    sqlite3 *writeDb = nullptr;
    const QByteArray p = databasePath().toUtf8();
    if (sqlite3_open_v2(p.constData(), &writeDb, SQLITE_OPEN_READWRITE, nullptr) != SQLITE_OK) {
        if (writeDb) sqlite3_close(writeDb);
        QMessageBox::critical(this, QStringLiteral("无法写入索引"),
                              QStringLiteral("缓存可能被占用，请稍后重试。"));
        return false;
    }
    sqlite3_busy_timeout(writeDb, 3000);
    sqlite3_exec(writeDb, "BEGIN", nullptr, nullptr, nullptr);

    sqlite3_stmt *stmt = nullptr;
    bool ok = sqlite3_prepare_v2(writeDb,
        "DELETE FROM search_files WHERE root=?", -1, &stmt, nullptr) == SQLITE_OK;
    if (ok) {
        for (const QString &root : roots) {
            sqlite3_reset(stmt);
            sqlite3_clear_bindings(stmt);
            const QByteArray r = root.toUtf8();
            sqlite3_bind_text(stmt, 1, r.constData(), -1, SQLITE_TRANSIENT);
            if (sqlite3_step(stmt) != SQLITE_DONE) { ok = false; break; }
        }
        sqlite3_finalize(stmt);
    }
    sqlite3_exec(writeDb, ok ? "COMMIT" : "ROLLBACK", nullptr, nullptr, nullptr);
    sqlite3_close(writeDb);

    refresh();
    return ok;
}

void IndexStatusDialog::removeSelectedRoot()
{
    const QModelIndexList selected = m_roots->selectionModel()->selectedRows();
    QStringList roots;
    for (const QModelIndex &index : selected) {
        const QTableWidgetItem *item = m_roots->item(index.row(), 0);
        if (item && item->text() != QStringLiteral("(未知)")) roots << item->text();
    }
    if (roots.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("未选择"),
                                 QStringLiteral("请先在根目录表中选择要移除的根。"));
        return;
    }
    if (QMessageBox::warning(
            this, QStringLiteral("移除索引根"),
            QStringLiteral("从索引中移除 %1 个根目录？\n\n"
                           "只删除索引记录，不会删除磁盘上的文件。").arg(roots.size()),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
        != QMessageBox::Yes) {
        return;
    }
    if (removeRoots(roots)) {
        QMessageBox::information(this, QStringLiteral("已移除"),
                                 QStringLiteral("索引根记录已移除；文件未删除。"));
    }
}

void IndexStatusDialog::cleanupMissingRoots()
{
    QStringList missing;
    for (int row = 0; row < m_roots->rowCount(); ++row) {
        const QTableWidgetItem *item = m_roots->item(row, 0);
        if (!item || item->text() == QStringLiteral("(未知)")) continue;
        if (!QDir(item->text()).exists()) missing << item->text();
    }
    if (missing.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("没有失效根"),
                                 QStringLiteral("所有索引根目录都仍然存在。"));
        return;
    }
    if (QMessageBox::warning(
            this, QStringLiteral("清理失效根"),
            QStringLiteral("有 %1 个索引根目录已不存在：\n%2\n\n"
                           "从索引中移除这些记录？不会删除磁盘文件。")
                .arg(missing.size())
                .arg(missing.join(QLatin1Char('\n'))),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
        != QMessageBox::Yes) {
        return;
    }
    if (removeRoots(missing)) {
        QMessageBox::information(this, QStringLiteral("已清理"),
                                 QStringLiteral("失效索引根已移除；文件未删除。"));
    }
}

QString IndexStatusDialog::findDunscan() const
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

void IndexStatusDialog::setBusy(bool busy)
{
    m_rebuildButton->setEnabled(!busy);
    m_removeButton->setEnabled(!busy);
    m_cleanButton->setEnabled(!busy);
    m_progress->setVisible(busy);
}

void IndexStatusDialog::rebuildSelectedRoots()
{
    if (m_process && m_process->state() != QProcess::NotRunning) return;

    const QModelIndexList selected = m_roots->selectionModel()->selectedRows();
    QStringList roots;
    for (const QModelIndex &index : selected) {
        const QTableWidgetItem *item = m_roots->item(index.row(), 0);
        if (item && item->text() != QStringLiteral("(未知)")) roots << item->text();
    }
    if (roots.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("未选择"),
                                 QStringLiteral("请先在根目录表中选择要重建的根。"));
        return;
    }
    if (QMessageBox::question(
            this, QStringLiteral("重建索引"),
            QStringLiteral("重建 %1 个根目录的索引？\n\n"
                           "会重新枚举并更新这些根，不删除磁盘文件。").arg(roots.size()),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes)
        != QMessageBox::Yes) {
        return;
    }

    const QString exe = findDunscan();
    if (exe.isEmpty()) {
        QMessageBox::critical(this, QStringLiteral("找不到 dunscan.exe"),
                              QStringLiteral("请把 dunscan.exe 放到 DunDun.exe 同目录。"));
        return;
    }

    if (m_db) {
        sqlite3_close(m_db);
        m_db = nullptr;
    }

    QStringList args;
    args << QStringLiteral("index");
    for (const QString &root : roots) args << QDir::toNativeSeparators(root);
    args << QStringLiteral("--db") << QDir::toNativeSeparators(databasePath());

    m_log->clear();
    appendLog(QStringLiteral("运行: ") + exe);
    for (const QString &root : roots) appendLog(QStringLiteral("根: ") + root);
    setBusy(true);
    m_process->setProgram(exe);
    m_process->setArguments(args);
    m_process->start();
    if (!m_process->waitForStarted(3000)) {
        appendLog(QStringLiteral("进程启动失败: ") + m_process->errorString());
        setBusy(false);
    }
}

void IndexStatusDialog::onRebuildOutput()
{
    const QByteArray out = m_process->readAllStandardOutput();
    const QByteArray err = m_process->readAllStandardError();
    if (!out.isEmpty()) appendLog(QString::fromUtf8(out));
    if (!err.isEmpty()) appendLog(QString::fromUtf8(err));
}

void IndexStatusDialog::appendLog(const QString &text)
{
    if (text.isEmpty()) return;
    m_log->moveCursor(QTextCursor::End);
    m_log->insertPlainText(text);
    if (!text.endsWith(QLatin1Char('\n'))) m_log->insertPlainText(QStringLiteral("\n"));
    m_log->moveCursor(QTextCursor::End);
}

void IndexStatusDialog::onRebuildFinished(int exitCode, QProcess::ExitStatus status)
{
    setBusy(false);
    appendLog(QStringLiteral("重建结束，退出码 %1").arg(exitCode));
    refresh();
    if (status != QProcess::NormalExit || exitCode != 0) {
        QMessageBox::warning(this, QStringLiteral("重建失败"),
                             QStringLiteral("索引重建失败，请看日志。"));
    }
}

void IndexStatusDialog::closeEvent(QCloseEvent *event)
{
    if (m_process && m_process->state() != QProcess::NotRunning) {
        m_process->kill();
        m_process->waitForFinished(2000);
    }
    QDialog::closeEvent(event);
}

void IndexStatusDialog::openFolder()
{
    QString app = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (app.isEmpty()) app = QDir::tempPath();
    QDir().mkpath(app);
    QDesktopServices::openUrl(QUrl::fromLocalFile(app));
}
