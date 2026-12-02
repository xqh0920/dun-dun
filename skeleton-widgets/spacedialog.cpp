#include "spacedialog.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStringConverter>
#include <QTableWidget>
#include <QTextCursor>
#include <QTextEdit>
#include <QTextStream>
#include <QUrl>
#include <QVBoxLayout>

namespace {

QString formatBytes(qint64 bytes)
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

} // namespace

SpaceDialog::SpaceDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("囤囤鼠 · 空间地图"));
    resize(980, 640);

    m_path = new QLineEdit(this);
    m_path->setPlaceholderText(QStringLiteral("选择要分析的目录，例如 C:\\Users\\你"));

    const QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    m_path->setText(docs.isEmpty() ? QDir::homePath() : docs);

    m_browse = new QPushButton(QStringLiteral("浏览…"), this);
    connect(m_browse, &QPushButton::clicked, this, &SpaceDialog::browse);

    m_top = new QSpinBox(this);
    m_top->setRange(1, 500);
    m_top->setValue(20);
    m_top->setToolTip(QStringLiteral("显示前 N 个子项"));

    m_start = new QPushButton(QStringLiteral("开始分析"), this);
    m_start->setDefault(true);
    connect(m_start, &QPushButton::clicked, this, &SpaceDialog::startScan);

    m_cancel = new QPushButton(QStringLiteral("取消"), this);
    m_cancel->setEnabled(false);
    connect(m_cancel, &QPushButton::clicked, this, &SpaceDialog::cancelScan);

    m_openCsv = new QPushButton(QStringLiteral("打开 CSV"), this);
    m_openCsv->setEnabled(false);
    connect(m_openCsv, &QPushButton::clicked, this, &SpaceDialog::openCsv);

    auto *pathRow = new QHBoxLayout;
    pathRow->addWidget(new QLabel(QStringLiteral("目录"), this));
    pathRow->addWidget(m_path, 1);
    pathRow->addWidget(m_browse);

    auto *optRow = new QHBoxLayout;
    optRow->addWidget(new QLabel(QStringLiteral("Top"), this));
    optRow->addWidget(m_top);
    optRow->addStretch(1);
    optRow->addWidget(m_start);
    optRow->addWidget(m_cancel);
    optRow->addWidget(m_openCsv);

    m_progress = new QProgressBar(this);
    m_progress->setRange(0, 0);
    m_progress->setVisible(false);

    m_summary = new QLabel(QStringLiteral("按第一层目录/文件统计；硬链接会重复计算。只读，不删除文件。"), this);
    m_summary->setWordWrap(true);

    m_table = new QTableWidget(this);
    m_table->setColumnCount(5);
    m_table->setHorizontalHeaderLabels({
        QStringLiteral("类型"),
        QStringLiteral("名称"),
        QStringLiteral("大小"),
        QStringLiteral("文件数"),
        QStringLiteral("路径")
    });
    m_table->horizontalHeader()->setStretchLastSection(true);
    for (int c = 0; c < 4; ++c) {
        m_table->horizontalHeader()->setSectionResizeMode(c, QHeaderView::ResizeToContents);
    }
    m_table->verticalHeader()->setVisible(false);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setAlternatingRowColors(true);

    m_log = new QTextEdit(this);
    m_log->setReadOnly(true);
    m_log->setMaximumHeight(110);
    m_log->setPlaceholderText(QStringLiteral("分析日志…"));

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(pathRow);
    layout->addLayout(optRow);
    layout->addWidget(m_progress);
    layout->addWidget(m_summary);
    layout->addWidget(m_table, 1);
    layout->addWidget(m_log);

    m_process = new QProcess(this);
    connect(m_process, &QProcess::readyReadStandardOutput, this, &SpaceDialog::onReadyRead);
    connect(m_process, &QProcess::readyReadStandardError, this, &SpaceDialog::onReadyRead);
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &SpaceDialog::onFinished);
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        appendLog(QStringLiteral("进程错误: ") + m_process->errorString());
    });
}

QString SpaceDialog::findDunscan() const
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

void SpaceDialog::browse()
{
    const QString dir = QFileDialog::getExistingDirectory(
        this, QStringLiteral("选择目录"), m_path->text());
    if (!dir.isEmpty()) m_path->setText(QDir::toNativeSeparators(dir));
}

void SpaceDialog::setBusy(bool busy)
{
    m_start->setEnabled(!busy);
    m_cancel->setEnabled(busy);
    m_browse->setEnabled(!busy);
    m_top->setEnabled(!busy);
    m_progress->setVisible(busy);
}

void SpaceDialog::startScan()
{
    const QString root = m_path->text().trimmed();
    if (root.isEmpty() || !QDir(root).exists()) {
        QMessageBox::warning(this, QStringLiteral("目录不存在"), QStringLiteral("请选择有效目录。"));
        return;
    }

    const QString exe = findDunscan();
    if (exe.isEmpty()) {
        QMessageBox::critical(this, QStringLiteral("找不到 dunscan.exe"),
                              QStringLiteral("请把 dunscan.exe 放到 DunDun.exe 同目录。"));
        return;
    }

    m_csvPath = QDir(QDir::tempPath()).filePath(
        QStringLiteral("dunscan-space-%1.csv")
            .arg(QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss")));
    m_table->setRowCount(0);
    m_log->clear();
    m_summary->setText(QStringLiteral("分析中…"));
    setBusy(true);

    QStringList args;
    args << QStringLiteral("space")
         << QDir::toNativeSeparators(root)
         << QString::number(m_top->value())
         << QDir::toNativeSeparators(m_csvPath);
    m_process->setProgram(exe);
    m_process->setArguments(args);
    m_process->start();
}

void SpaceDialog::cancelScan()
{
    if (m_process->state() != QProcess::NotRunning) {
        m_process->kill();
        appendLog(QStringLiteral("已请求取消。"));
    }
}

void SpaceDialog::onReadyRead()
{
    const QByteArray out = m_process->readAllStandardOutput();
    const QByteArray err = m_process->readAllStandardError();
    if (!out.isEmpty()) appendLog(QString::fromUtf8(out));
    if (!err.isEmpty()) appendLog(QString::fromUtf8(err));
}

void SpaceDialog::onFinished(int exitCode, QProcess::ExitStatus status)
{
    setBusy(false);
    appendLog(QStringLiteral("分析结束，退出码 %1").arg(exitCode));
    if (status != QProcess::NormalExit || exitCode != 0) {
        m_summary->setText(QStringLiteral("分析失败，请看日志。"));
        return;
    }
    if (!QFileInfo::exists(m_csvPath)) {
        m_summary->setText(QStringLiteral("没有生成 CSV，请看日志。"));
        return;
    }
    loadCsv(m_csvPath);
    m_openCsv->setEnabled(true);
}

void SpaceDialog::loadCsv(const QString &path)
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

    qint64 total = 0;
    qint64 files = 0;
    int row = 0;
    while (!in.atEnd()) {
        const QString line = in.readLine();
        if (line.trimmed().isEmpty()) continue;
        const QStringList f = parseCsvLine(line);
        if (f.size() < 5) continue;

        const qint64 bytes = f.at(2).toLongLong();
        const qint64 count = f.at(3).toLongLong();
        total += bytes;
        files += count;

        m_table->insertRow(row);
        m_table->setItem(row, 0, new QTableWidgetItem(f.at(0)));
        m_table->setItem(row, 1, new QTableWidgetItem(f.at(1)));
        m_table->setItem(row, 2, new QTableWidgetItem(formatBytes(bytes)));
        m_table->setItem(row, 3, new QTableWidgetItem(QString::number(count)));
        auto *pathItem = new QTableWidgetItem(f.at(4));
        pathItem->setToolTip(f.at(4));
        m_table->setItem(row, 4, pathItem);
        ++row;
    }

    m_table->resizeColumnsToContents();
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_summary->setText(
        QStringLiteral("合计 %1 / %2 个文件；Top %3 子项。")
            .arg(formatBytes(total))
            .arg(files)
            .arg(row));
}

void SpaceDialog::openCsv()
{
    if (!m_csvPath.isEmpty() && QFileInfo::exists(m_csvPath)) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(m_csvPath));
    }
}

void SpaceDialog::appendLog(const QString &text)
{
    if (text.isEmpty()) return;
    m_log->moveCursor(QTextCursor::End);
    m_log->insertPlainText(text);
    if (!text.endsWith(QLatin1Char('\n'))) m_log->insertPlainText(QStringLiteral("\n"));
    m_log->moveCursor(QTextCursor::End);
}
