#include "quarantinedialog.h"

#include <algorithm>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QSplitter>
#include <QStandardPaths>
#include <QStringConverter>
#include <QTableWidget>
#include <QTextStream>
#include <QUrl>
#include <QVBoxLayout>

namespace {

QString formatBytes(qint64 bytes)
{
    if (bytes >= 1024LL * 1024 * 1024)
        return QString::number(bytes / (1024.0 * 1024 * 1024), 'f', 2) + QStringLiteral(" GB");
    if (bytes >= 1024LL * 1024)
        return QString::number(bytes / (1024.0 * 1024), 'f', 1) + QStringLiteral(" MB");
    if (bytes >= 1024)
        return QString::number(bytes / 1024.0, 'f', 1) + QStringLiteral(" KB");
    return QString::number(bytes) + QStringLiteral(" B");
}

QStringList parseCsvLine(const QString &line)
{
    QStringList fields;
    QString current;
    bool inQuotes = false;
    for (int i = 0; i < line.size(); ++i) {
        const QChar c = line.at(i);
        if (inQuotes) {
            if (c == QLatin1Char('"')) {
                if (i + 1 < line.size() && line.at(i + 1) == QLatin1Char('"')) {
                    current += QLatin1Char('"');
                    ++i;
                } else {
                    inQuotes = false;
                }
            } else {
                current += c;
            }
        } else if (c == QLatin1Char('"')) {
            inQuotes = true;
        } else if (c == QLatin1Char(',')) {
            fields << current;
            current.clear();
        } else {
            current += c;
        }
    }
    fields << current;
    return fields;
}

QString csvQuote(const QString &s)
{
    QString out = s;
    out.replace(QLatin1Char('"'), QStringLiteral("\"\""));
    return QStringLiteral("\"%1\"").arg(out);
}

} // namespace

QuarantineDialog::QuarantineDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("囤囤鼠 · 隔离区"));
    resize(1080, 600);

    auto *title = new QLabel(QStringLiteral("隔离区"), this);
    title->setStyleSheet(QStringLiteral("font-size:16px; font-weight:600;"));
    m_capacity = new QLabel(this);
    m_capacity->setStyleSheet(QStringLiteral("color:#6F6B7C;"));
    m_batchInfo = new QLabel(this);
    m_batchInfo->setStyleSheet(QStringLiteral("color:#6F6B7C;"));

    m_batches = new QListWidget(this);
    m_batches->setMinimumWidth(250);
    m_batches->setMaximumWidth(320);
    m_batches->setAlternatingRowColors(true);
    connect(m_batches, &QListWidget::currentRowChanged, this, &QuarantineDialog::loadCurrentBatch);

    m_entries = new QTableWidget(this);
    m_entries->setColumnCount(5);
    m_entries->setHorizontalHeaderLabels({
        QStringLiteral("状态"),
        QStringLiteral("时间"),
        QStringLiteral("大小"),
        QStringLiteral("原始路径"),
        QStringLiteral("隔离文件")
    });
    m_entries->horizontalHeader()->setStretchLastSection(true);
    m_entries->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    m_entries->verticalHeader()->setVisible(false);
    m_entries->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_entries->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_entries->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_entries->setAlternatingRowColors(true);

    auto *splitter = new QSplitter(Qt::Horizontal, this);
    splitter->addWidget(m_batches);
    splitter->addWidget(m_entries);
    splitter->setStretchFactor(1, 1);

    m_retention = new QSpinBox(this);
    m_retention->setRange(1, 3650);
    m_retention->setSuffix(QStringLiteral(" 天"));
    m_retention->setValue(QSettings().value(QStringLiteral("quarantine/retentionDays"), 30).toInt());
    m_retention->setToolTip(QStringLiteral("清理早于该天数的隔离批次"));

    auto *refresh = new QPushButton(QStringLiteral("刷新"), this);
    auto *open = new QPushButton(QStringLiteral("打开隔离区"), this);
    auto *cleanup = new QPushButton(QStringLiteral("清理过期…"), this);
    m_restore = new QPushButton(QStringLiteral("恢复选中"), this);
    m_delete = new QPushButton(QStringLiteral("永久删除选中"), this);
    auto *restoreAll = new QPushButton(QStringLiteral("恢复整批"), this);
    auto *deleteAll = new QPushButton(QStringLiteral("删除整批"), this);
    connect(refresh, &QPushButton::clicked, this, &QuarantineDialog::refreshBatches);
    connect(open, &QPushButton::clicked, this, &QuarantineDialog::openFolder);
    connect(cleanup, &QPushButton::clicked, this, &QuarantineDialog::cleanupExpired);
    connect(m_restore, &QPushButton::clicked, this, &QuarantineDialog::restoreSelected);
    connect(m_delete, &QPushButton::clicked, this, &QuarantineDialog::deleteSelected);
    connect(restoreAll, &QPushButton::clicked, this, &QuarantineDialog::restoreAll);
    connect(deleteAll, &QPushButton::clicked, this, &QuarantineDialog::deleteAll);

    m_status = new QLabel(this);
    m_status->setWordWrap(true);
    m_status->setStyleSheet(QStringLiteral("color:#5E596A;"));

    auto *top = new QHBoxLayout;
    top->addWidget(title);
    top->addSpacing(10);
    top->addWidget(m_capacity, 1);
    top->addWidget(m_batchInfo);

    auto *actions = new QHBoxLayout;
    actions->addWidget(refresh);
    actions->addWidget(open);
    actions->addSpacing(12);
    actions->addWidget(new QLabel(QStringLiteral("保留"), this));
    actions->addWidget(m_retention);
    actions->addWidget(cleanup);
    actions->addStretch(1);
    actions->addWidget(m_restore);
    actions->addWidget(m_delete);
    actions->addWidget(restoreAll);
    actions->addWidget(deleteAll);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(top);
    layout->addWidget(splitter, 1);
    layout->addLayout(actions);
    layout->addWidget(m_status);

    refreshBatches();
}

QuarantineDialog::~QuarantineDialog()
{
    QSettings().setValue(QStringLiteral("quarantine/retentionDays"),
                         m_retention ? m_retention->value() : 30);
}

QString QuarantineDialog::baseDir() const
{
    QString app = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (app.isEmpty()) app = QDir::tempPath();
    return QDir(app).filePath(QStringLiteral("Quarantine"));
}

QString QuarantineDialog::selectedBatchDir() const
{
    const QListWidgetItem *item = m_batches->currentItem();
    return item ? item->data(Qt::UserRole).toString() : QString();
}

void QuarantineDialog::refreshBatches()
{
    const QString current = selectedBatchDir();
    m_batches->clear();

    QDir base(baseDir());
    const QFileInfoList dirs = base.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot,
                                                  QDir::Name | QDir::Reversed);
    qint64 totalBytes = 0;
    int totalEntries = 0;
    for (const QFileInfo &fi : dirs) {
        QVector<QStringList> rows;
        readManifest(fi.absoluteFilePath(), rows);
        qint64 bytes = 0;
        int pending = 0;
        for (const QStringList &r : rows) {
            if (r.size() < 5) continue;
            bytes += r.at(1).toLongLong();
            totalBytes += r.at(1).toLongLong();
            ++totalEntries;
            if (r.at(4) != QStringLiteral("deleted")
                && r.at(4) != QStringLiteral("restored")) {
                ++pending;
            }
        }
        auto *item = new QListWidgetItem(
            QStringLiteral("%1\n%2 个待处理 · %3")
                .arg(fi.fileName())
                .arg(pending)
                .arg(formatBytes(bytes)),
            m_batches);
        item->setData(Qt::UserRole, fi.absoluteFilePath());
        item->setToolTip(fi.absoluteFilePath());
    }
    m_capacity->setText(
        QStringLiteral("隔离区：%1 批 · %2 项 · %3")
            .arg(dirs.size())
            .arg(totalEntries)
            .arg(formatBytes(totalBytes)));

    int row = 0;
    if (!current.isEmpty()) {
        for (int i = 0; i < m_batches->count(); ++i) {
            if (m_batches->item(i)->data(Qt::UserRole).toString() == current) {
                row = i;
                break;
            }
        }
    }
    if (m_batches->count() > 0) {
        m_batches->setCurrentRow(row);
        loadCurrentBatch();
    } else {
        m_entries->setRowCount(0);
        m_rows.clear();
        m_batchRows.clear();
        m_status->setText(QStringLiteral("隔离区为空。"));
        m_batchInfo->setText(QDir::toNativeSeparators(baseDir()));
        m_restore->setEnabled(false);
        m_delete->setEnabled(false);
    }
}

void QuarantineDialog::loadCurrentBatch()
{
    const QString dir = selectedBatchDir();
    m_loadedBatch = dir;
    m_entries->setRowCount(0);
    m_rows.clear();
    m_batchRows.clear();

    if (dir.isEmpty()) {
        m_status->setText(QStringLiteral("没有选择批次。"));
        return;
    }

    if (!readManifest(dir, m_rows)) {
        m_status->setText(QStringLiteral("无法读取批次 manifest.csv。"));
        m_restore->setEnabled(false);
        m_delete->setEnabled(false);
        return;
    }

    int tableRow = 0;
    qint64 bytes = 0;
    for (int i = 0; i < m_rows.size(); ++i) {
        const QStringList &r = m_rows.at(i);
        if (r.size() < 5) continue;
        const qint64 size = r.at(1).toLongLong();
        bytes += size;

        m_entries->insertRow(tableRow);
        m_entries->setItem(tableRow, 0, new QTableWidgetItem(r.at(4)));
        m_entries->setItem(tableRow, 1, new QTableWidgetItem(r.at(0)));
        m_entries->setItem(tableRow, 2, new QTableWidgetItem(formatBytes(size)));
        auto *original = new QTableWidgetItem(r.at(2));
        original->setToolTip(r.at(2));
        m_entries->setItem(tableRow, 3, original);
        auto *quarantine = new QTableWidgetItem(r.at(3));
        quarantine->setToolTip(r.at(3));
        m_entries->setItem(tableRow, 4, quarantine);

        m_batchRows.push_back(i);
        ++tableRow;
    }

    m_entries->resizeColumnsToContents();
    m_entries->horizontalHeader()->setStretchLastSection(true);
    m_entries->setColumnWidth(3, qMax(240, m_entries->width() - 500));

    m_batchInfo->setText(
        QStringLiteral("%1  ·  %2 个 · %3")
            .arg(QDir(dir).dirName())
            .arg(m_batchRows.size())
            .arg(formatBytes(bytes)));
    m_restore->setEnabled(!m_batchRows.isEmpty());
    m_delete->setEnabled(!m_batchRows.isEmpty());
    updateStatus();
}

void QuarantineDialog::updateStatus()
{
    int pending = 0;
    int restored = 0;
    int deleted = 0;
    for (const QStringList &r : m_rows) {
        if (r.size() < 5) continue;
        if (r.at(4) == QStringLiteral("restored")) ++restored;
        else if (r.at(4) == QStringLiteral("deleted")) ++deleted;
        else ++pending;
    }
    m_status->setText(
        QStringLiteral("待处理 %1，已恢复 %2，已永久删除 %3。\n"
                       "恢复只在原路径不存在时进行；永久删除只删除隔离区副本。")
            .arg(pending).arg(restored).arg(deleted));
}

bool QuarantineDialog::readManifest(const QString &batchDir, QVector<QStringList> &rows)
{
    rows.clear();
    QFile file(QDir(batchDir).filePath(QStringLiteral("manifest.csv")));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return false;

    QTextStream in(&file);
    in.setEncoding(QStringConverter::Utf8);
    QString header = in.readLine();
    if (header.startsWith(QChar(0xFEFF))) header.remove(0, 1);
    while (!in.atEnd()) {
        const QString line = in.readLine();
        if (line.trimmed().isEmpty()) continue;
        QStringList fields = parseCsvLine(line);
        if (fields.size() < 5) continue;
        rows.push_back(fields.mid(0, 5));
    }
    return true;
}

bool QuarantineDialog::writeManifest(const QString &batchDir, const QVector<QStringList> &rows)
{
    const QString path = QDir(batchDir).filePath(QStringLiteral("manifest.csv"));
    const bool existed = QFileInfo::exists(path);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) return false;

    QTextStream out(&file);
    out.setEncoding(QStringConverter::Utf8);
    if (!existed) out << QChar(0xFEFF);
    out << QStringLiteral("time,sizeBytes,original,quarantine,status\n");
    for (const QStringList &r : rows) {
        if (r.size() < 5) continue;
        out << csvQuote(r.at(0)) << ','
            << r.at(1) << ','
            << csvQuote(r.at(2)) << ','
            << csvQuote(r.at(3)) << ','
            << csvQuote(r.at(4)) << '\n';
    }
    return true;
}

QVector<int> QuarantineDialog::selectedRows() const
{
    QVector<int> rows;
    const QModelIndexList selected = m_entries->selectionModel()->selectedRows();
    for (const QModelIndex &index : selected) {
        const int row = index.row();
        if (row >= 0 && row < m_batchRows.size()) rows << m_batchRows.at(row);
    }
    std::sort(rows.begin(), rows.end());
    return rows;
}

bool QuarantineDialog::moveFile(const QString &src, const QString &dst, QString &error)
{
    if (!QFileInfo::exists(src)) {
        error = QStringLiteral("源文件不存在");
        return false;
    }
    if (QFileInfo::exists(dst)) {
        error = QStringLiteral("目标已存在，不覆盖");
        return false;
    }
    const QString parent = QFileInfo(dst).absolutePath();
    if (!QDir().mkpath(parent)) {
        error = QStringLiteral("无法创建目标目录");
        return false;
    }

    if (QFile::rename(src, dst)) return true;

    if (!QFile::copy(src, dst)) {
        error = QStringLiteral("复制失败");
        return false;
    }
    if (QFileInfo(src).size() != QFileInfo(dst).size() || !QFile::remove(src)) {
        QFile::remove(dst);
        error = QStringLiteral("复制校验/删除源失败");
        return false;
    }
    return true;
}

bool QuarantineDialog::confirmRestore(const QVector<int> &rows)
{
    if (rows.isEmpty()) return false;

    int ready = 0;
    int exists = 0;
    int missing = 0;
    QStringList sample;
    for (int index : rows) {
        if (index < 0 || index >= m_rows.size()) continue;
        const QStringList &r = m_rows.at(index);
        if (r.size() < 5) continue;
        if (r.at(4) == QStringLiteral("restored")
            || r.at(4) == QStringLiteral("deleted")) {
            continue;
        }
        const QString src = QDir::fromNativeSeparators(r.at(3));
        const QString dst = QDir::fromNativeSeparators(r.at(2));
        if (!QFileInfo::exists(src)) {
            ++missing;
        } else if (QFileInfo::exists(dst)) {
            ++exists;
        } else {
            ++ready;
            if (sample.size() < 10) sample << dst;
        }
    }

    if (ready == 0) {
        QMessageBox::information(this, QStringLiteral("没有可恢复项"),
                                 QStringLiteral("可恢复 0 个。\n"
                                                "原路径已存在 %1 个，隔离文件缺失 %2 个。")
                                     .arg(exists).arg(missing));
        return false;
    }

    QString text = QStringLiteral("将恢复 %1 个文件到原路径。\n\n"
                                  "跳过：原路径已存在 %2 个，隔离文件缺失 %3 个。\n"
                                  "恢复不会覆盖已有文件。")
                       .arg(ready).arg(exists).arg(missing);
    if (!sample.isEmpty()) {
        text += QStringLiteral("\n\n示例：\n") + sample.join(QLatin1Char('\n'));
    }
    return QMessageBox::question(this, QStringLiteral("恢复预览"), text,
                                 QMessageBox::Yes | QMessageBox::No,
                                 QMessageBox::Yes)
           == QMessageBox::Yes;
}

bool QuarantineDialog::restoreRows(const QVector<int> &rows)
{
    if (m_loadedBatch.isEmpty() || rows.isEmpty()) return false;

    int restored = 0;
    int failed = 0;
    for (int index : rows) {
        if (index < 0 || index >= m_rows.size()) continue;
        QStringList &r = m_rows[index];
        if (r.size() < 5) continue;
        if (r.at(4) == QStringLiteral("restored")
            || r.at(4) == QStringLiteral("deleted")) {
            continue;
        }

        const QString src = QDir::fromNativeSeparators(r.at(3));
        const QString dst = QDir::fromNativeSeparators(r.at(2));
        QString error;
        if (src.isEmpty() || !QFileInfo::exists(src)) {
            error = QStringLiteral("隔离文件不存在");
        } else if (dst.isEmpty() || QFileInfo::exists(dst)) {
            error = QStringLiteral("原路径已存在，不覆盖");
        } else if (moveFile(src, dst, error)) {
            r[4] = QStringLiteral("restored");
            ++restored;
            continue;
        }
        r[4] = QStringLiteral("restore-failed");
        ++failed;
    }

    writeManifest(m_loadedBatch, m_rows);
    loadCurrentBatch();
    QMessageBox::information(this, QStringLiteral("恢复结果"),
                             QStringLiteral("已恢复 %1 个，失败/跳过 %2 个。")
                                 .arg(restored).arg(failed));
    return restored > 0;
}

bool QuarantineDialog::deleteRows(const QVector<int> &rows)
{
    if (m_loadedBatch.isEmpty() || rows.isEmpty()) return false;

    const QString base = QDir::cleanPath(baseDir()).toLower();
    int deleted = 0;
    int failed = 0;
    for (int index : rows) {
        if (index < 0 || index >= m_rows.size()) continue;
        QStringList &r = m_rows[index];
        if (r.size() < 5) continue;
        if (r.at(4) == QStringLiteral("deleted")) continue;

        const QString src = QDir::cleanPath(QDir::fromNativeSeparators(r.at(3)));
        if (src.isEmpty() || !src.toLower().startsWith(base)) {
            r[4] = QStringLiteral("delete-failed");
            ++failed;
            continue;
        }
        if (!QFileInfo::exists(src) || QFile::remove(src)) {
            r[4] = QStringLiteral("deleted");
            ++deleted;
        } else {
            r[4] = QStringLiteral("delete-failed");
            ++failed;
        }
    }

    writeManifest(m_loadedBatch, m_rows);
    loadCurrentBatch();
    QMessageBox::information(this, QStringLiteral("删除结果"),
                             QStringLiteral("已永久删除 %1 个隔离副本，失败 %2 个。")
                                 .arg(deleted).arg(failed));
    return deleted > 0;
}

void QuarantineDialog::restoreSelected()
{
    const QVector<int> rows = selectedRows();
    if (!confirmRestore(rows)) return;
    restoreRows(rows);
}

void QuarantineDialog::deleteSelected()
{
    const QVector<int> rows = selectedRows();
    if (rows.isEmpty()) return;
    if (QMessageBox::warning(this, QStringLiteral("确认永久删除"),
                             QStringLiteral("永久删除选中的 %1 个隔离副本？\n"
                                            "不会影响原路径的保留副本，删除后不可恢复。")
                                 .arg(rows.size()),
                             QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
        != QMessageBox::Yes) {
        return;
    }
    deleteRows(rows);
}

void QuarantineDialog::restoreAll()
{
    QVector<int> rows;
    for (int i = 0; i < m_batchRows.size(); ++i) rows << m_batchRows.at(i);
    if (!confirmRestore(rows)) return;
    restoreRows(rows);
}

void QuarantineDialog::deleteAll()
{
    if (m_batchRows.isEmpty()) return;
    if (QMessageBox::warning(this, QStringLiteral("确认删除整批"),
                             QStringLiteral("永久删除这一批的全部隔离副本？\n"
                                            "不会影响原路径的保留副本。"),
                             QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
        != QMessageBox::Yes) {
        return;
    }
    QVector<int> rows;
    for (int i = 0; i < m_batchRows.size(); ++i) rows << m_batchRows.at(i);
    deleteRows(rows);
}

void QuarantineDialog::openFolder()
{
    QDir().mkpath(baseDir());
    QDesktopServices::openUrl(QUrl::fromLocalFile(baseDir()));
}

void QuarantineDialog::cleanupExpired()
{
    const int days = m_retention->value();
    QSettings().setValue(QStringLiteral("quarantine/retentionDays"), days);
    const QDateTime cutoff = QDateTime::currentDateTime().addDays(-days);

    QDir base(baseDir());
    const QFileInfoList dirs = base.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot,
                                                  QDir::Name);
    QFileInfoList expired;
    qint64 bytes = 0;
    int entries = 0;
    for (const QFileInfo &fi : dirs) {
        QDateTime when = QDateTime::fromString(fi.fileName(), QStringLiteral("yyyyMMdd-HHmmss"));
        if (!when.isValid()) when = fi.lastModified();
        if (when >= cutoff) continue;

        QVector<QStringList> rows;
        readManifest(fi.absoluteFilePath(), rows);
        int pending = 0;
        for (const QStringList &r : rows) {
            if (r.size() < 5) continue;
            bytes += r.at(1).toLongLong();
            if (r.at(4) != QStringLiteral("deleted")
                && r.at(4) != QStringLiteral("restored")) {
                ++pending;
            }
        }
        entries += pending > 0 ? pending : rows.size();
        expired << fi;
    }

    if (expired.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("没有过期批次"),
                                 QStringLiteral("没有超过 %1 天的隔离批次。").arg(days));
        return;
    }

    if (QMessageBox::warning(
            this, QStringLiteral("清理过期批次"),
            QStringLiteral("将永久删除 %1 个早于 %2 天的批次（约 %3 个文件 / %4）。\n\n"
                           "只删除隔离区副本；原路径保留文件不受影响。\n"
                           "删除后不可恢复，继续？")
                .arg(expired.size()).arg(days).arg(entries).arg(formatBytes(bytes)),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
        != QMessageBox::Yes) {
        return;
    }

    const QString baseClean = QDir::cleanPath(baseDir()).toLower();
    int removed = 0;
    int failed = 0;
    for (const QFileInfo &fi : expired) {
        const QString path = QDir::cleanPath(fi.absoluteFilePath());
        if (!path.toLower().startsWith(baseClean) || path.toLower() == baseClean) {
            ++failed;
            continue;
        }
        if (QDir(path).removeRecursively()) ++removed;
        else ++failed;
    }

    refreshBatches();
    QMessageBox::information(this, QStringLiteral("清理完成"),
                             QStringLiteral("已删除 %1 个过期批次，失败 %2 个。")
                                 .arg(removed).arg(failed));
}
