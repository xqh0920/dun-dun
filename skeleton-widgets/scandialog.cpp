#include "scandialog.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSet>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStringConverter>
#include <QTableWidget>
#include <QTextCursor>
#include <QTextEdit>
#include <QTextStream>
#include <QThread>
#include <QUrl>
#include <QVBoxLayout>

namespace {

QString formatBytes(qint64 bytes)
{
    if (bytes < 0) return QStringLiteral("?");
    if (bytes >= 1024LL * 1024 * 1024) {
        return QString::number(bytes / (1024.0 * 1024 * 1024), 'f', 2) + QStringLiteral(" GB");
    }
    if (bytes >= 1024LL * 1024) {
        return QString::number(bytes / (1024.0 * 1024), 'f', 1) + QStringLiteral(" MB");
    }
    if (bytes >= 1024) {
        return QString::number(bytes / 1024.0, 'f', 1) + QStringLiteral(" KB");
    }
    return QString::number(bytes) + QStringLiteral(" B");
}

QString quarantineBase()
{
    QString app = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (app.isEmpty()) app = QDir::tempPath();
    return QDir(app).filePath(QStringLiteral("Quarantine"));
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
        } else {
            if (c == QLatin1Char('"')) {
                inQuotes = true;
            } else if (c == QLatin1Char(',')) {
                fields << current;
                current.clear();
            } else {
                current += c;
            }
        }
    }
    fields << current;
    return fields;
}

} // namespace

ScanDialog::ScanDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("囤囤鼠 · 扫描重复"));
    resize(900, 620);

    m_path = new QLineEdit(this);
    m_path->setPlaceholderText(QStringLiteral("选择要扫描的目录，例如 C:\\Users\\你\\Documents\\xwechat_files"));

    const QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const QString wechat = QDir(docs).filePath(QStringLiteral("xwechat_files"));
    if (QDir(wechat).exists()) {
        m_path->setText(wechat);
    } else {
        m_path->setText(QDir::currentPath());
    }

    m_browse = new QPushButton(QStringLiteral("浏览…"), this);
    connect(m_browse, &QPushButton::clicked, this, &ScanDialog::browse);

    m_minSize = new QSpinBox(this);
    m_minSize->setRange(0, 1024 * 1024);
    m_minSize->setValue(1);
    m_minSize->setSuffix(QStringLiteral(" MB"));
    m_minSize->setToolTip(QStringLiteral("只扫描不小于该大小的文件；0 表示全部"));

    m_start = new QPushButton(QStringLiteral("开始扫描"), this);
    m_start->setDefault(true);
    connect(m_start, &QPushButton::clicked, this, &ScanDialog::startScan);

    m_cancel = new QPushButton(QStringLiteral("取消"), this);
    m_cancel->setEnabled(false);
    connect(m_cancel, &QPushButton::clicked, this, &ScanDialog::cancelScan);

    m_openCsv = new QPushButton(QStringLiteral("打开 CSV"), this);
    m_openCsv->setEnabled(false);
    connect(m_openCsv, &QPushButton::clicked, this, &ScanDialog::openCsv);

    m_quarantine = new QPushButton(QStringLiteral("隔离重复…"), this);
    m_quarantine->setEnabled(false);
    m_quarantine->setToolTip(QStringLiteral("移动到隔离区，保留每组 1 份；不永久删除"));
    connect(m_quarantine, &QPushButton::clicked, this, &ScanDialog::quarantineDuplicates);

    auto *pathRow = new QHBoxLayout;
    pathRow->addWidget(new QLabel(QStringLiteral("目录"), this));
    pathRow->addWidget(m_path, 1);
    pathRow->addWidget(m_browse);

    auto *optRow = new QHBoxLayout;
    optRow->addWidget(new QLabel(QStringLiteral("最小"), this));
    optRow->addWidget(m_minSize);
    optRow->addStretch(1);
    optRow->addWidget(m_start);
    optRow->addWidget(m_cancel);

    m_progress = new QProgressBar(this);
    m_progress->setRange(0, 0);
    m_progress->setVisible(false);

    m_summary = new QLabel(QStringLiteral("选择目录后点“开始扫描”。扫描只读，不会删除文件。"), this);
    m_summary->setWordWrap(true);

    m_table = new QTableWidget(this);
    m_table->setColumnCount(8);
    m_table->setHorizontalHeaderLabels({
        QStringLiteral("组"),
        QStringLiteral("大小"),
        QStringLiteral("份数"),
        QStringLiteral("逻辑可省"),
        QStringLiteral("真实可省"),
        QStringLiteral("已共享"),
        QStringLiteral("File ID 数"),
        QStringLiteral("路径（首份）")
    });
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->verticalHeader()->setVisible(false);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setAlternatingRowColors(true);

    m_log = new QTextEdit(this);
    m_log->setReadOnly(true);
    m_log->setMaximumHeight(120);
    m_log->setPlaceholderText(QStringLiteral("扫描日志…"));

    auto *actionRow = new QHBoxLayout;
    actionRow->addStretch(1);
    actionRow->addWidget(m_openCsv);
    actionRow->addWidget(m_quarantine);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(pathRow);
    layout->addLayout(optRow);
    layout->addWidget(m_progress);
    layout->addWidget(m_summary);
    layout->addWidget(m_table, 1);
    layout->addLayout(actionRow);
    layout->addWidget(m_log);

    m_process = new QProcess(this);
    connect(m_process, &QProcess::readyReadStandardOutput, this, &ScanDialog::onReadyRead);
    connect(m_process, &QProcess::readyReadStandardError, this, &ScanDialog::onReadyRead);
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &ScanDialog::onFinished);
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        appendLog(QStringLiteral("进程错误: ") + m_process->errorString());
    });
}

void ScanDialog::browse()
{
    const QString dir = QFileDialog::getExistingDirectory(
        this,
        QStringLiteral("选择要扫描的目录"),
        m_path->text());
    if (!dir.isEmpty()) {
        m_path->setText(QDir::toNativeSeparators(dir));
    }
}

QString ScanDialog::findDunscan() const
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

void ScanDialog::setBusy(bool busy)
{
    m_start->setEnabled(!busy);
    m_cancel->setEnabled(busy);
    m_browse->setEnabled(!busy);
    m_minSize->setEnabled(!busy);
    m_progress->setVisible(busy);
}

void ScanDialog::startScan()
{
    const QString root = m_path->text().trimmed();
    if (root.isEmpty() || !QDir(root).exists()) {
        QMessageBox::warning(this, QStringLiteral("目录不存在"), QStringLiteral("请选择有效的目录。"));
        return;
    }

    const QString exe = findDunscan();
    if (exe.isEmpty()) {
        QMessageBox::critical(this,
                              QStringLiteral("找不到 dunscan.exe"),
                              QStringLiteral("请把 build\\dunscan.exe 放到 DunDun.exe 同目录。"));
        return;
    }

    m_csvPath = QDir(QDir::tempPath()).filePath(
        QStringLiteral("dunscan-%1.csv").arg(QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss")));

    m_table->setRowCount(0);
    m_groupPaths.clear();
    m_groupSizes.clear();
    m_quarantine->setEnabled(false);
    m_log->clear();
    m_summary->setText(QStringLiteral("扫描中…"));
    appendLog(QStringLiteral("运行: ") + exe);
    appendLog(QStringLiteral("目录: ") + root);
    appendLog(QStringLiteral("最小: %1 MB").arg(m_minSize->value()));

    setBusy(true);

    QString cacheDir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (cacheDir.isEmpty()) {
        cacheDir = QDir::tempPath();
    }
    QDir().mkpath(cacheDir);
    const QString cacheFile = QDir(cacheDir).filePath(QStringLiteral("dunscan-cache.db"));

    QStringList args;
    args << QStringLiteral("dups")
         << QDir::toNativeSeparators(root)
         << QString::number(m_minSize->value())
         << QDir::toNativeSeparators(m_csvPath)
         << QStringLiteral("--db")
         << QDir::toNativeSeparators(cacheFile)
         << QStringLiteral("--threads")
         << QString::number(qMax(1, QThread::idealThreadCount()))
         << QStringLiteral("--exclude")
         << QDir::toNativeSeparators(quarantineBase());

    m_process->setProgram(exe);
    m_process->setArguments(args);
    m_process->start();
}

void ScanDialog::cancelScan()
{
    if (m_process->state() != QProcess::NotRunning) {
        m_process->kill();
        appendLog(QStringLiteral("已请求取消。"));
    }
}

void ScanDialog::onReadyRead()
{
    const QByteArray out = m_process->readAllStandardOutput();
    const QByteArray err = m_process->readAllStandardError();
    if (!out.isEmpty()) appendLog(QString::fromUtf8(out));
    if (!err.isEmpty()) appendLog(QString::fromUtf8(err));
}

void ScanDialog::onFinished(int exitCode, QProcess::ExitStatus status)
{
    setBusy(false);
    appendLog(QStringLiteral("扫描结束，退出码 %1").arg(exitCode));

    if (status != QProcess::NormalExit || exitCode != 0) {
        m_summary->setText(QStringLiteral("扫描失败，请看日志。"));
        return;
    }
    if (!QFileInfo::exists(m_csvPath)) {
        m_summary->setText(QStringLiteral("没有生成 CSV，请看日志。"));
        return;
    }

    loadCsv(m_csvPath);
    m_openCsv->setEnabled(true);
}

void ScanDialog::loadCsv(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        m_summary->setText(QStringLiteral("无法读取 CSV。"));
        return;
    }

    QTextStream in(&file);
    in.setEncoding(QStringConverter::Utf8);
    QString header = in.readLine();
    if (header.startsWith(QChar(0xFEFF))) header.remove(0, 1);

    int row = 0;
    qint64 totalLogical = 0;
    qint64 totalReal = 0;
    m_groupPaths.clear();
    m_groupSizes.clear();
    while (!in.atEnd()) {
        const QString line = in.readLine();
        if (line.trimmed().isEmpty()) continue;

        const QStringList f = parseCsvLine(line);
        if (f.size() < 9) continue;

        const qint64 size = f.at(1).toLongLong();
        const int count = f.at(2).toInt();
        const qint64 logical = f.at(3).toLongLong();
        const qint64 real = f.at(4).toLongLong();
        const qint64 shared = f.at(5).toLongLong();
        const int ids = f.at(6).toInt();
        const QString paths = f.at(8);
        const QString firstPath = paths.split(QStringLiteral(" | ")).value(0);

        totalLogical += logical;
        if (real >= 0) totalReal += real;

        m_table->insertRow(row);
        m_table->setItem(row, 0, new QTableWidgetItem(f.at(0)));
        m_table->setItem(row, 1, new QTableWidgetItem(formatBytes(size)));
        m_table->setItem(row, 2, new QTableWidgetItem(QString::number(count)));
        m_table->setItem(row, 3, new QTableWidgetItem(formatBytes(logical)));
        m_table->setItem(row, 4, new QTableWidgetItem(real >= 0 ? formatBytes(real) : QStringLiteral("?")));
        m_table->setItem(row, 5, new QTableWidgetItem(shared >= 0 ? formatBytes(shared) : QStringLiteral("?")));
        m_table->setItem(row, 6, new QTableWidgetItem(QString::number(ids)));
        auto *pathItem = new QTableWidgetItem(firstPath);
        pathItem->setToolTip(paths);
        m_table->setItem(row, 7, pathItem);

        m_groupPaths.push_back(paths.split(QStringLiteral(" | "), Qt::SkipEmptyParts));
        m_groupSizes.push_back(size);
        ++row;
    }
    m_quarantine->setEnabled(row > 0);

    m_table->resizeColumnsToContents();
    m_table->horizontalHeader()->setStretchLastSection(true);

    m_summary->setText(
        QStringLiteral("完成：%1 组；逻辑可省 %2；真实可省 %3。")
            .arg(row)
            .arg(formatBytes(totalLogical))
            .arg(formatBytes(totalReal)));
}

void ScanDialog::quarantineDuplicates()
{
    if (m_groupPaths.isEmpty()) return;

    struct Item {
        QString path;
        qint64 size = 0;
    };
    QVector<Item> toMove;
    QSet<QString> seen;

    for (int i = 0; i < m_groupPaths.size(); ++i) {
        const QStringList paths = m_groupPaths.at(i);
        QString keep;
        for (const QString &p : paths) {
            const QFileInfo fi(p);
            if (fi.exists() && fi.isFile() && !fi.isSymLink()) {
                keep = QDir::cleanPath(p);
                break;
            }
        }
        if (keep.isEmpty()) continue;

        for (const QString &p : paths) {
            const QString clean = QDir::cleanPath(p);
            if (clean.compare(keep, Qt::CaseInsensitive) == 0) continue;
            const QFileInfo fi(clean);
            if (!fi.exists() || !fi.isFile() || fi.isSymLink()) continue;
            const QString key = clean.toLower();
            if (seen.contains(key)) continue;
            seen.insert(key);
            toMove.push_back({clean, m_groupSizes.value(i, fi.size())});
        }
    }

    if (toMove.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("没有可隔离项"),
                                 QStringLiteral("没有找到仍然存在的重复文件。"));
        return;
    }

    qint64 bytes = 0;
    for (const Item &item : toMove) bytes += item.size;

    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    QString quarantineRoot = QDir(quarantineBase()).filePath(stamp);

    const auto answer = QMessageBox::warning(
        this, QStringLiteral("确认隔离重复文件"),
        QStringLiteral("将把 %1 个重复文件移动到隔离区，保留每组 1 份。\n\n"
                       "占用约 %2；不会永久删除，可从隔离区恢复。\n\n"
                       "隔离区：%3\n\n继续？")
            .arg(toMove.size())
            .arg(formatBytes(bytes))
            .arg(QDir::toNativeSeparators(quarantineRoot)),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) return;

    if (!QDir().mkpath(quarantineRoot)) {
        QMessageBox::critical(this, QStringLiteral("无法创建隔离区"),
                              QStringLiteral("请检查磁盘空间/权限：\n%1")
                                  .arg(QDir::toNativeSeparators(quarantineRoot)));
        return;
    }

    const QString manifestPath = QDir(quarantineRoot).filePath(QStringLiteral("manifest.csv"));
    QFile manifest(manifestPath);
    const bool manifestOpen = manifest.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text);
    QTextStream manifestOut(&manifest);
    if (manifestOpen) {
        manifestOut.setEncoding(QStringConverter::Utf8);
        if (manifest.size() == 0) {
            manifestOut << QChar(0xFEFF)
                        << QStringLiteral("time,sizeBytes,original,quarantine,status\n");
        }
    }

    auto csvQuote = [](const QString &s) {
        QString out = s;
        out.replace(QLatin1Char('"'), QStringLiteral("\"\""));
        return QStringLiteral("\"%1\"").arg(out);
    };

    int moved = 0;
    int failed = 0;
    for (const Item &item : toMove) {
        QString rel = QDir::fromNativeSeparators(item.path);
        rel.replace(QLatin1Char(':'), QLatin1Char('_'));
        QString dest = QDir(quarantineRoot).filePath(rel);
        QDir().mkpath(QFileInfo(dest).absolutePath());

        QString target = dest;
        int suffix = 1;
        while (QFileInfo::exists(target)) {
            target = QStringLiteral("%1-%2").arg(dest).arg(suffix++);
        }

        bool ok = QFile::rename(item.path, target);
        QString status = QStringLiteral("moved");
        if (!ok) {
            // Different volume: copy, verify size, then remove source.
            if (QFile::copy(item.path, target)) {
                const qint64 srcSize = QFileInfo(item.path).size();
                const qint64 dstSize = QFileInfo(target).size();
                if (srcSize == dstSize && QFile::remove(item.path)) {
                    ok = true;
                    status = QStringLiteral("copied-then-removed");
                } else {
                    QFile::remove(target);
                    status = QStringLiteral("copy-verify-failed");
                }
            } else {
                status = QStringLiteral("move-failed");
            }
        }

        if (ok) ++moved;
        else ++failed;

        const QString when = QDateTime::currentDateTime().toString(Qt::ISODate);
        if (manifestOpen) {
            manifestOut << csvQuote(when) << ','
                        << item.size << ','
                        << csvQuote(item.path) << ','
                        << csvQuote(ok ? target : QString()) << ','
                        << csvQuote(status) << '\n';
        }
        appendLog(QStringLiteral("%1: %2 -> %3")
                      .arg(status, item.path, ok ? target : QStringLiteral("(未移动)")));
    }
    if (manifestOpen) manifest.close();

    m_quarantine->setEnabled(false);
    m_summary->setText(
        QStringLiteral("已隔离 %1 个，失败 %2 个；保留每组首份。")
            .arg(moved).arg(failed));

    QMessageBox::information(
        this, QStringLiteral("隔离完成"),
        QStringLiteral("已隔离 %1 个文件，失败 %2 个。\n\n"
                       "隔离区：%3\n"
                       "清单：%4\n\n"
                       "源文件未永久删除；确认后可重新扫描。")
            .arg(moved).arg(failed)
            .arg(QDir::toNativeSeparators(quarantineRoot))
            .arg(QDir::toNativeSeparators(manifestPath)));

    if (QMessageBox::question(this, QStringLiteral("重新扫描"),
                              QStringLiteral("是否立即重新扫描，刷新重复列表？"))
        == QMessageBox::Yes) {
        startScan();
    }
}

void ScanDialog::openCsv()
{
    if (!m_csvPath.isEmpty() && QFileInfo::exists(m_csvPath)) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(m_csvPath));
    }
}

void ScanDialog::appendLog(const QString &text)
{
    if (text.isEmpty()) return;
    m_log->moveCursor(QTextCursor::End);
    m_log->insertPlainText(text);
    if (!text.endsWith(QLatin1Char('\n'))) m_log->insertPlainText(QStringLiteral("\n"));
    m_log->moveCursor(QTextCursor::End);
}
