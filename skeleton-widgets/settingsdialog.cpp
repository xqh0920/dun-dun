#include "settingsdialog.h"
#include "version.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QStandardPaths>
#include <QUrl>
#include <QVBoxLayout>

namespace {

QString cacheDirectory()
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (dir.isEmpty()) dir = QDir::tempPath();
    return dir;
}

QString appExePath()
{
    return QDir::toNativeSeparators(QCoreApplication::applicationDirPath()
                                    + QStringLiteral("/DunDun.exe"));
}

QSettings autostartSettings()
{
    return QSettings(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run"),
                     QSettings::NativeFormat);
}

} // namespace

SettingsDialog::SettingsDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("囤囤鼠 · 设置"));
    setMinimumWidth(620);

    m_theme = new QComboBox(this);
    m_theme->addItem(QStringLiteral("深色玻璃"), QStringLiteral("dark"));
    m_theme->addItem(QStringLiteral("浅色玻璃"), QStringLiteral("light"));
    m_theme->addItem(QStringLiteral("午夜紫"), QStringLiteral("midnight"));
    m_theme->addItem(QStringLiteral("暖棕"), QStringLiteral("warm"));
    const QString theme = QSettings().value(QStringLiteral("quicksearch/theme"),
                                            QStringLiteral("dark")).toString();
    const int themeIndex = m_theme->findData(theme);
    m_theme->setCurrentIndex(themeIndex >= 0 ? themeIndex : 0);

    m_hotkey = new QComboBox(this);
    m_hotkey->addItem(QStringLiteral("Ctrl+Alt+Space"), 0);
    m_hotkey->addItem(QStringLiteral("Ctrl+Shift+Space"), 1);
    m_hotkey->addItem(QStringLiteral("Alt+Space"), 2);
    m_hotkey->addItem(QStringLiteral("禁用"), 3);
    const int preset = QSettings().value(QStringLiteral("hotkey/preset"), 0).toInt();
    const int hotkeyIndex = m_hotkey->findData(preset);
    m_hotkey->setCurrentIndex(hotkeyIndex >= 0 ? hotkeyIndex : 0);

    m_reminderGB = new QSpinBox(this);
    m_reminderGB->setRange(0, 1024);
    m_reminderGB->setSuffix(QStringLiteral(" GB"));
    m_reminderGB->setSpecialValueText(QStringLiteral("关闭"));
    m_reminderGB->setValue(QSettings().value(QStringLiteral("quarantine/reminderGB"), 1).toInt());
    m_reminderGB->setToolTip(QStringLiteral("隔离区超过该大小或有过期批次时，启动后托盘提醒；0=关闭"));

    m_retention = new QSpinBox(this);
    m_retention->setRange(1, 3650);
    m_retention->setSuffix(QStringLiteral(" 天"));
    m_retention->setValue(QSettings().value(QStringLiteral("quarantine/retentionDays"), 30).toInt());
    m_retention->setToolTip(QStringLiteral("隔离区默认保留天数"));

    m_indexStaleDays = new QSpinBox(this);
    m_indexStaleDays->setRange(0, 3650);
    m_indexStaleDays->setSuffix(QStringLiteral(" 天"));
    m_indexStaleDays->setSpecialValueText(QStringLiteral("关闭"));
    m_indexStaleDays->setValue(QSettings().value(QStringLiteral("index/staleDays"), 7).toInt());
    m_indexStaleDays->setToolTip(QStringLiteral("索引超过该天数未更新时，托盘提醒；0=关闭"));

    m_autostart = new QCheckBox(QStringLiteral("开机自启（当前用户）"), this);
    m_autostart->setChecked(autostartSettings().contains(QStringLiteral("DunDun")));

    m_cache = new QLineEdit(QDir::toNativeSeparators(cacheDirectory()), this);
    m_cache->setReadOnly(true);
    m_cache->setFrame(false);
    m_cache->setCursorPosition(0);
    m_cache->setStyleSheet(QStringLiteral("QLineEdit { background:transparent; color:#55515F; }"));
    auto *openCache = new QPushButton(QStringLiteral("打开缓存目录"), this);
    connect(openCache, &QPushButton::clicked, this, &SettingsDialog::openCacheDirectory);
    auto *cacheRow = new QHBoxLayout;
    cacheRow->addWidget(m_cache, 1);
    cacheRow->addWidget(openCache);

    auto *versionLabel = new QLabel(
        QStringLiteral("囤囤鼠 %1 · 桌宠 Comi（可米） · MIT · 本地处理").arg(QStringLiteral(DUNDUN_VERSION_DISPLAY)), this);
    auto *changelog = new QPushButton(QStringLiteral("更新日志"), this);
    connect(changelog, &QPushButton::clicked, this, []() {
        const QString appDir = QCoreApplication::applicationDirPath();
        const QStringList candidates = {
            QDir(appDir).filePath(QStringLiteral("CHANGELOG.md")),
            QDir(appDir).filePath(QStringLiteral("../../CHANGELOG.md")),
            QDir(QDir::currentPath()).filePath(QStringLiteral("CHANGELOG.md"))
        };
        for (const QString &p : candidates) {
            if (QFileInfo::exists(p)) {
                QDesktopServices::openUrl(QUrl::fromLocalFile(QDir::cleanPath(p)));
                return;
            }
        }
        QMessageBox::information(nullptr, QStringLiteral("更新日志"),
                                 QStringLiteral("未找到 CHANGELOG.md。"));
    });
    auto *credit = new QLabel(
        QStringLiteral("桌宠角色 Comi（可米）来自 IvenKooLab/desktop-pet，MIT；非官方集成。"), this);
    credit->setWordWrap(true);
    credit->setOpenExternalLinks(true);
    credit->setTextFormat(Qt::RichText);
    credit->setText(QStringLiteral(
        "桌宠角色 <b>Comi（可米）</b> 来自 "
        "<a href=\"https://github.com/IvenKooLab/desktop-pet\">IvenKooLab/desktop-pet</a>"
        "，MIT；本项目为非官方集成。"));

    auto *versionRow = new QHBoxLayout;
    versionRow->addWidget(versionLabel, 1);
    versionRow->addWidget(changelog);

    auto *form = new QFormLayout;
    form->addRow(QStringLiteral("版本"), versionRow);
    form->addRow(QStringLiteral("素材"), credit);
    form->addRow(QStringLiteral("搜索框主题"), m_theme);
    form->addRow(QStringLiteral("全局快捷键"), m_hotkey);
    form->addRow(QStringLiteral("隔离区提醒"), m_reminderGB);
    form->addRow(QStringLiteral("隔离区保留"), m_retention);
    form->addRow(QStringLiteral("索引过期提醒"), m_indexStaleDays);
    form->addRow(QString(), m_autostart);
    form->addRow(QStringLiteral("缓存目录"), cacheRow);

    auto *hint = new QLabel(
        QStringLiteral("快捷键修改后立即生效；主题对下一次/已打开的快速搜索都会生效。\n"
                       "扫描/索引均为只读，不会删除文件。"), this);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color:#777385;"));

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &SettingsDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(hint);
    layout->addStretch(1);
    layout->addWidget(buttons);
}

void SettingsDialog::accept()
{
    QSettings settings;
    settings.setValue(QStringLiteral("quicksearch/theme"), m_theme->currentData().toString());
    settings.setValue(QStringLiteral("hotkey/preset"), m_hotkey->currentData().toInt());
    settings.setValue(QStringLiteral("quarantine/reminderGB"), m_reminderGB->value());
    settings.setValue(QStringLiteral("quarantine/retentionDays"), m_retention->value());
    settings.setValue(QStringLiteral("index/staleDays"), m_indexStaleDays->value());
    settings.sync();

    QSettings run = autostartSettings();
    if (m_autostart->isChecked()) {
        const QString exe = appExePath();
        if (QFileInfo::exists(exe)) {
            run.setValue(QStringLiteral("DunDun"), QStringLiteral("\"%1\"").arg(exe));
        }
    } else {
        run.remove(QStringLiteral("DunDun"));
    }
    run.sync();

    QDialog::accept();
}

void SettingsDialog::openCacheDirectory()
{
    QDesktopServices::openUrl(QUrl::fromLocalFile(cacheDirectory()));
}
