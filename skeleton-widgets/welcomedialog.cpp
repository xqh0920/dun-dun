#include "welcomedialog.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QTextCursor>
#include <QTextEdit>
#include <QVBoxLayout>

WelcomeDialog::WelcomeDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("欢迎使用囤囤鼠"));
    setMinimumWidth(560);

    auto *title = new QLabel(QStringLiteral("囤囤鼠 · DunDun"), this);
    title->setStyleSheet(QStringLiteral("font-size:22px; font-weight:700;"));

    auto *subtitle = new QLabel(
        QStringLiteral("把微信/QQ 里散落的文件找回来：先建一次索引，之后随时搜索。"), this);
    subtitle->setWordWrap(true);
    subtitle->setStyleSheet(QStringLiteral("color:#5E596A;"));

    auto *step1 = new QLabel(
        QStringLiteral("<b>1 · 建立索引</b><br>"
                       "索引你的用户目录，文件名、大小、路径会保存在本地缓存；只读，不改文件。"), this);
    step1->setWordWrap(true);
    auto *step2 = new QLabel(
        QStringLiteral("<b>2 · 随时搜索</b><br>"
                       "按 <b>Ctrl+Alt+Space</b> 呼出快速搜索；Enter 打开，Esc 关闭。"), this);
    step2->setWordWrap(true);
    auto *step3 = new QLabel(
        QStringLiteral("<b>3 · 整理文件</b><br>"
                       "托盘菜单 → 文件工具：扫描重复、空间地图、隔离区、索引状态。"), this);
    step3->setWordWrap(true);

    m_index = new QPushButton(QStringLiteral("索引用户目录"), this);
    m_index->setDefault(true);
    m_cancel = new QPushButton(QStringLiteral("取消索引"), this);
    m_cancel->setEnabled(false);
    m_finish = new QPushButton(QStringLiteral("完成"), this);
    m_skip = new QPushButton(QStringLiteral("以后再说"), this);

    connect(m_index, &QPushButton::clicked, this, &WelcomeDialog::startIndex);
    connect(m_cancel, &QPushButton::clicked, this, &WelcomeDialog::cancelIndex);
    connect(m_finish, &QPushButton::clicked, this, &WelcomeDialog::finishNow);
    connect(m_skip, &QPushButton::clicked, this, &WelcomeDialog::finishNow);

    m_progress = new QProgressBar(this);
    m_progress->setRange(0, 0);
    m_progress->setVisible(false);

    m_status = new QLabel(QStringLiteral("还没有索引。建议先点“索引用户目录”。"), this);
    m_status->setWordWrap(true);
    m_status->setStyleSheet(QStringLiteral("color:#5E596A;"));

    auto *stepRow = new QHBoxLayout;
    stepRow->addWidget(m_index);
    stepRow->addWidget(m_cancel);
    stepRow->addStretch(1);

    auto *bottom = new QHBoxLayout;
    bottom->addWidget(m_skip);
    bottom->addStretch(1);
    bottom->addWidget(m_finish);

    m_process = new QProcess(this);
    connect(m_process, &QProcess::readyReadStandardOutput, this, &WelcomeDialog::onIndexOutput);
    connect(m_process, &QProcess::readyReadStandardError, this, &WelcomeDialog::onIndexOutput);
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &WelcomeDialog::onIndexFinished);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(title);
    layout->addWidget(subtitle);
    layout->addSpacing(12);
    layout->addWidget(step1);
    layout->addLayout(stepRow);
    layout->addSpacing(8);
    layout->addWidget(step2);
    layout->addWidget(step3);
    layout->addSpacing(10);
    layout->addWidget(m_progress);
    layout->addWidget(m_status);
    layout->addLayout(bottom);
}

WelcomeDialog::~WelcomeDialog()
{
    if (m_process && m_process->state() != QProcess::NotRunning) {
        m_process->kill();
        m_process->waitForFinished(1500);
    }
}

QString WelcomeDialog::cacheDir() const
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (dir.isEmpty()) dir = QDir::tempPath();
    QDir().mkpath(dir);
    return dir;
}

QString WelcomeDialog::findDunscan() const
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

void WelcomeDialog::setBusy(bool busy)
{
    m_index->setEnabled(!busy);
    m_cancel->setEnabled(busy);
    m_skip->setEnabled(!busy);
    m_progress->setVisible(busy);
}

void WelcomeDialog::appendStatus(const QString &text)
{
    if (text.isEmpty()) return;
    m_status->setText(text);
}

void WelcomeDialog::startIndex()
{
    if (m_process->state() != QProcess::NotRunning) return;

    const QString exe = findDunscan();
    if (exe.isEmpty()) {
        QMessageBox::critical(this, QStringLiteral("找不到 dunscan.exe"),
                              QStringLiteral("请把 dunscan.exe 放到 DunDun.exe 同目录。"));
        return;
    }

    const QString home = QDir::toNativeSeparators(QDir::homePath());
    const QString cache = QDir(cacheDir()).filePath(QStringLiteral("dunscan-cache.db"));
    QStringList args;
    args << QStringLiteral("index")
         << home
         << QStringLiteral("--db")
         << QDir::toNativeSeparators(cache);

    appendStatus(QStringLiteral("正在索引：%1\n完成后即可搜索。").arg(home));
    setBusy(true);
    m_indexOk = false;
    m_process->setProgram(exe);
    m_process->setArguments(args);
    m_process->start();
    if (!m_process->waitForStarted(3000)) {
        appendStatus(QStringLiteral("索引进程启动失败：%1").arg(m_process->errorString()));
        setBusy(false);
    }
}

void WelcomeDialog::cancelIndex()
{
    if (m_process->state() != QProcess::NotRunning) {
        m_process->kill();
        appendStatus(QStringLiteral("已取消索引；之后可在“高级搜索…”里重新建立。"));
    }
    setBusy(false);
}

void WelcomeDialog::onIndexOutput()
{
    m_process->readAllStandardOutput();
    m_process->readAllStandardError();
}

void WelcomeDialog::onIndexFinished(int exitCode, QProcess::ExitStatus status)
{
    setBusy(false);
    if (status == QProcess::NormalExit && exitCode == 0) {
        m_indexOk = true;
        appendStatus(QStringLiteral("索引完成。现在按 Ctrl+Alt+Space 试试。"));
        m_finish->setDefault(true);
    } else {
        appendStatus(QStringLiteral("索引没有完成（退出码 %1）；可稍后在高级搜索里重试。").arg(exitCode));
    }
}

void WelcomeDialog::finishNow()
{
    markDone();
    accept();
}

void WelcomeDialog::markDone()
{
    QSettings().setValue(QStringLiteral("onboarding/done"), true);
}
