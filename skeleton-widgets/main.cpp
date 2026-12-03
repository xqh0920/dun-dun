#define NOMINMAX
#include <windows.h>

#include <QApplication>
#include <QCursor>
#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QEnterEvent>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QPixmap>
#include <QRandomGenerator>
#include <QSettings>
#include <QStandardPaths>
#include <QVector>
#include <QWidget>
#include <QWindow>
#include <QPainter>
#include <QTimer>
#include <QMouseEvent>
#include <QSystemTrayIcon>
#include <QMenu>
#include <QAction>
#include <QScreen>
#include <QGuiApplication>
#include <QIcon>
#include <QFont>
#include <QFontMetrics>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtMath>

#include <functional>
#include <string>

#include "scandialog.h"
#include "searchdialog.h"
#include "settingsdialog.h"
#include "quarantinedialog.h"
#include "indexstatusdialog.h"
#include "welcomedialog.h"
#include "version.h"
#include "visioncapture.h"
#include "visiondialog.h"
#include "sqlite3.h"
#include "spacedialog.h"
#include "quicksearch.h"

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

QString processBaseName(DWORD pid)
{
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return QString();
    wchar_t buf[1024];
    DWORD size = 1024;
    QString name;
    if (QueryFullProcessImageNameW(h, 0, buf, &size)) {
        name = QFileInfo(QString::fromWCharArray(buf, (int)size)).fileName();
    }
    CloseHandle(h);
    return name;
}

QString chatWindowAtCursor(HWND *outHwnd = nullptr)
{
    if (outHwnd) *outHwnd = nullptr;

    POINT pt{};
    if (!GetCursorPos(&pt)) return QString();
    HWND hwnd = WindowFromPoint(pt);
    if (!hwnd) return QString();
    hwnd = GetAncestor(hwnd, GA_ROOT);
    if (!hwnd) return QString();

    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == 0 || pid == GetCurrentProcessId()) return QString();

    const QString exe = processBaseName(pid);
    const QString lower = exe.toLower();
    const bool isChat = lower.contains(QStringLiteral("weixin"))
        || lower.contains(QStringLiteral("wechat"))
        || lower == QStringLiteral("qq.exe")
        || lower == QStringLiteral("tim.exe")
        || lower == QStringLiteral("qqnt.exe");

    const int len = GetWindowTextLengthW(hwnd);
    QString title;
    if (len > 0) {
        std::wstring buf((size_t)len + 1, L'\0');
        GetWindowTextW(hwnd, &buf[0], len + 1);
        title = QString::fromWCharArray(buf.c_str(), len);
    }
    if (title.trimmed().isEmpty()) title = exe;

    if (!isChat) {
        return QString();
    }
    if (outHwnd) *outHwnd = hwnd;
    return title;
}

} // namespace

class KeyboardWatcher
{
public:
    ~KeyboardWatcher()
    {
        if (m_hook) UnhookWindowsHookEx(m_hook);
        if (s_instance == this) s_instance = nullptr;
    }

    bool start(std::function<void()> callback)
    {
        m_callback = std::move(callback);
        s_instance = this;
        m_hook = SetWindowsHookExW(WH_KEYBOARD_LL, &KeyboardWatcher::proc,
                                   GetModuleHandleW(nullptr), 0);
        return m_hook != nullptr;
    }

private:
    static LRESULT CALLBACK proc(int code, WPARAM wParam, LPARAM lParam)
    {
        if (code == HC_ACTION && s_instance
            && (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN)) {
            auto *kb = reinterpret_cast<KBDLLHOOKSTRUCT *>(lParam);
            if (kb->vkCode != VK_CONTROL && kb->vkCode != VK_SHIFT
                && kb->vkCode != VK_MENU && kb->vkCode != VK_LWIN
                && kb->vkCode != VK_RWIN) {
                const ULONGLONG now = GetTickCount64();
                if (now - s_instance->m_lastEvent > 80) {
                    s_instance->m_lastEvent = now;
                    if (s_instance->m_callback) s_instance->m_callback();
                }
            }
        }
        return CallNextHookEx(nullptr, code, wParam, lParam);
    }

    static KeyboardWatcher *s_instance;
    HHOOK m_hook = nullptr;
    ULONGLONG m_lastEvent = 0;
    std::function<void()> m_callback;
};

KeyboardWatcher *KeyboardWatcher::s_instance = nullptr;

class PetWindow : public QWidget
{
    Q_OBJECT

public:
    explicit PetWindow(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setWindowTitle(QStringLiteral("桌宠：Comi（可米）"));
        setWindowFlags(Qt::FramelessWindowHint
                       | Qt::WindowStaysOnTopHint
                       | Qt::Tool
                       | Qt::NoDropShadowWindowHint);
        setAttribute(Qt::WA_TranslucentBackground, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setFixedSize(240, 240);

        QScreen *screen = QGuiApplication::primaryScreen();
        if (screen) {
            const QRect g = screen->availableGeometry();
            move(g.right() - width() - 40, g.bottom() - height() - 60);
        }

        m_timer.setInterval(100);
        connect(&m_timer, &QTimer::timeout, this, &PetWindow::tick);
        m_timer.start();

        m_dockHideTimer.setSingleShot(true);
        connect(&m_dockHideTimer, &QTimer::timeout, this, [this]() {
            if (m_dockSide != 0) {
                m_dockTargetX = m_dockHiddenX;
                m_dockAnimating = true;
            }
        });

        m_keyboardReact = QSettings().value(QStringLiteral("pet/keyboardReact"), true).toBool();
        m_followCursor = QSettings().value(QStringLiteral("pet/followCursor"), false).toBool();
        m_autoSleep = QSettings().value(QStringLiteral("pet/autoSleep"), true).toBool();
        setupTray();
        loadFrames();
        m_keyboard.start([this]() { onUserTyping(); });
        QTimer::singleShot(1500, this, &PetWindow::checkQuarantineReminder);
        QTimer::singleShot(2400, this, &PetWindow::checkIndexReminder);
    }

    void runActivity(const QString &name) { triggerActivity(name); }

    void showSettings()
    {
        if (m_settingsDlg) {
            m_settingsDlg->raise();
            m_settingsDlg->activateWindow();
            return;
        }
        auto *dlg = new SettingsDialog(nullptr);
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        m_settingsDlg = dlg;
        connect(dlg, &QDialog::accepted, this, [this]() {
            if (m_quickSearch) m_quickSearch->reloadTheme();
            emit settingsChanged();
        });
        dlg->show();
        dlg->raise();
        dlg->activateWindow();
    }

    void startVisionCapture()
    {
        if (!QSettings().value(QStringLiteral("vision/enabled"), false).toBool()) {
            notify(QStringLiteral("本地识屏未启用：右键 → 设置 → 本地视觉。"));
            return;
        }
        if (m_capture) {
            m_capture->raise();
            m_capture->activateWindow();
            return;
        }
        auto *overlay = new ScreenCaptureOverlay(nullptr);
        m_capture = overlay;
        connect(overlay, &ScreenCaptureOverlay::captured, this,
                [this](const QImage &image) {
                    VisionPreviewDialog dlg(image, this);
                    dlg.exec();
                });
    }

    void showQuickSearch(const QString &context = QString())
    {
        if (!m_quickSearch) {
            m_quickSearch = new QuickSearch(nullptr);
        }
        m_quickSearch->setContext(context);
        m_quickSearch->focusInput();
    }

    void toggleQuickSearch()
    {
        if (m_quickSearch && m_quickSearch->isVisible()) {
            m_quickSearch->close();
        } else {
            showQuickSearch();
        }
    }

    void notify(const QString &text)
    {
        if (m_tray) {
            m_tray->showMessage(QStringLiteral("桌宠：Comi（可米）"), text,
                                QSystemTrayIcon::Information, 3000);
        }
    }

    void checkIndexReminder()
    {
        const int staleDays = QSettings().value(QStringLiteral("index/staleDays"), 7).toInt();
        if (staleDays <= 0) return;

        QString app = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
        if (app.isEmpty()) app = QDir::tempPath();
        const QString dbPath = QDir(app).filePath(QStringLiteral("dunscan-cache.db"));
        const QFileInfo dbInfo(dbPath);
        if (!dbInfo.exists()) return;

        qint64 lastRun = 0;
        sqlite3 *db = nullptr;
        const QByteArray pathUtf8 = dbPath.toUtf8();
        if (sqlite3_open_v2(pathUtf8.constData(), &db, SQLITE_OPEN_READONLY, nullptr) == SQLITE_OK) {
            sqlite3_stmt *stmt = nullptr;
            if (sqlite3_prepare_v2(db,
                    "SELECT value FROM meta WHERE key='index_last_run'",
                    -1, &stmt, nullptr) == SQLITE_OK) {
                if (sqlite3_step(stmt) == SQLITE_ROW) {
                    const unsigned char *v = sqlite3_column_text(stmt, 0);
                    if (v) lastRun = QString::fromUtf8((const char *)v).toLongLong();
                }
                sqlite3_finalize(stmt);
            }
            sqlite3_close(db);
        }
        if (lastRun <= 0) lastRun = dbInfo.lastModified().toSecsSinceEpoch();
        if (lastRun <= 0) return;

        const QDateTime last = QDateTime::fromSecsSinceEpoch(lastRun);
        const int ageDays = last.date().daysTo(QDate::currentDate());
        if (ageDays < staleDays) return;

        const QString today = QDate::currentDate().toString(Qt::ISODate);
        if (QSettings().value(QStringLiteral("index/lastReminder")).toString() == today) return;
        QSettings().setValue(QStringLiteral("index/lastReminder"), today);

        notify(QStringLiteral("索引已 %1 天未更新（上次 %2）。右键托盘 → 索引状态… 可重建。")
                   .arg(ageDays).arg(last.toString(QStringLiteral("yyyy-MM-dd"))));
    }

    void checkQuarantineReminder()
    {
        QString app = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
        if (app.isEmpty()) app = QDir::tempPath();
        const QString base = QDir(app).filePath(QStringLiteral("Quarantine"));
        QDir dir(base);
        if (!dir.exists()) return;

        qint64 bytes = 0;
        int files = 0;
        QDirIterator it(base, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            const QFileInfo fi = it.fileInfo();
            bytes += fi.size();
            ++files;
        }

        const int reminderGB = QSettings().value(QStringLiteral("quarantine/reminderGB"), 1).toInt();
        if (reminderGB <= 0) return; // reminders disabled
        const int retention = QSettings().value(QStringLiteral("quarantine/retentionDays"), 30).toInt();
        const QDateTime cutoff = QDateTime::currentDateTime().addDays(-qMax(1, retention));
        int oldBatches = 0;
        const QFileInfoList batches = dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot,
                                                        QDir::Name);
        for (const QFileInfo &fi : batches) {
            QDateTime when = QDateTime::fromString(fi.fileName(), QStringLiteral("yyyyMMdd-HHmmss"));
            if (!when.isValid()) when = fi.lastModified();
            if (when < cutoff) ++oldBatches;
        }

        const bool tooBig = bytes >= static_cast<qint64>(reminderGB) * 1024LL * 1024 * 1024;
        if (!tooBig && oldBatches == 0) return;

        const QString today = QDate::currentDate().toString(Qt::ISODate);
        if (QSettings().value(QStringLiteral("quarantine/lastReminder")).toString() == today) {
            return;
        }
        QSettings().setValue(QStringLiteral("quarantine/lastReminder"), today);

        QString msg = QStringLiteral("隔离区已占用 %1（%2 个文件）")
                          .arg(formatBytes(bytes))
                          .arg(files);
        if (oldBatches > 0) {
            msg += QStringLiteral("，有 %1 个批次超过 %2 天").arg(oldBatches).arg(retention);
        }
        msg += QStringLiteral("。右键托盘 → 隔离区… 可恢复或清理。");
        notify(msg);
    }

signals:
    void settingsChanged();

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        p.save();
        // 呼吸 + 动作倾斜/缩放 + 走路浮动
        p.translate(width() / 2.0, height() / 2.0);
        p.rotate(m_tilt);
        p.scale(m_breath * m_scale, m_breath * m_scale);
        p.translate(-width() / 2.0, -height() / 2.0 + m_bob);
        const bool directional = (m_mood == Walk || m_mood == Run);
        if (m_facingLeft && !directional) {
            p.translate(width(), 0);
            p.scale(-1, 1);
        }

        if (!m_frames.isEmpty()) {
            p.setRenderHint(QPainter::SmoothPixmapTransform, true);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0, 0, 0, 45));
            p.drawEllipse(QRectF(62, 210, 116, 16));

            const QVector<QPixmap> &frames = framesForMood();
            const QPixmap &pix = frames.at(m_animFrame % frames.size());
            const QPixmap scaled = pix.scaled(QSize(216, 216),
                                              Qt::KeepAspectRatio,
                                              Qt::SmoothTransformation);
            const int x = (width() - scaled.width()) / 2;
            const int y = 18;
            p.drawPixmap(x, y, scaled);
        } else {
            // 影子
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0, 0, 0, 30));
            p.drawEllipse(QRectF(55, 205, 130, 18));

            // 身体
            p.setBrush(QColor("#E8B26A"));
            p.drawEllipse(QRectF(65, 120, 110, 90));

            // 耳朵
            p.setBrush(QColor("#F2C98A"));
            p.drawEllipse(QRectF(58, 45, 42, 42));
            p.drawEllipse(QRectF(140, 45, 42, 42));
            p.setBrush(QColor("#F6A6B8"));
            p.drawEllipse(QRectF(68, 55, 22, 22));
            p.drawEllipse(QRectF(150, 55, 22, 22));

            // 头
            p.setBrush(QColor("#F2C98A"));
            p.drawEllipse(QRectF(60, 55, 120, 105));

            // 腮红
            p.setBrush(QColor(246, 166, 184, 120));
            p.drawEllipse(QRectF(72, 118, 30, 18));
            p.drawEllipse(QRectF(138, 118, 30, 18));

            // 眼睛
            p.setBrush(QColor("#3A2E22"));
            if (m_blink) {
                p.setPen(QPen(QColor("#3A2E22"), 3, Qt::SolidLine, Qt::RoundCap));
                p.drawLine(QPointF(96, 102), QPointF(112, 102));
                p.drawLine(QPointF(128, 102), QPointF(144, 102));
            } else {
                p.setPen(Qt::NoPen);
                p.drawEllipse(QRectF(98, 92, 12, 16));
                p.drawEllipse(QRectF(130, 92, 12, 16));
                p.setBrush(Qt::white);
                p.drawEllipse(QRectF(101, 95, 4, 5));
                p.drawEllipse(QRectF(133, 95, 4, 5));
            }

            // 鼻子
            p.setPen(Qt::NoPen);
            p.setBrush(QColor("#C97B84"));
            p.drawEllipse(QRectF(116, 116, 8, 6));

            // 嘴
            p.setPen(QPen(QColor("#8A5A3B"), 2, Qt::SolidLine, Qt::RoundCap));
            p.drawArc(QRectF(108, 120, 12, 10), 200 * 16, 140 * 16);
            p.drawArc(QRectF(120, 120, 12, 10), 200 * 16, 140 * 16);

            // 前爪
            p.setPen(Qt::NoPen);
            p.setBrush(QColor("#F2C98A"));
            p.drawEllipse(QRectF(82, 175, 28, 18));
            p.drawEllipse(QRectF(130, 175, 28, 18));
        }
        p.restore();

        if (m_mood == Walk || m_mood == Run) {
            p.setPen(Qt::NoPen);
            const int phase = (m_animFrame / 2) % 2;
            p.setBrush(QColor(150, 145, 170, m_mood == Run ? 95 : 65));
            if (m_mood == Run) {
                for (int i = 0; i < 3; ++i) {
                    const qreal y = 176 + i * 12;
                    const qreal x = m_facingLeft ? 42 : 154;
                    p.drawRoundedRect(QRectF(x, y, 34 + i * 12, 4), 2, 2);
                }
            }
            p.drawEllipse(phase ? QRectF(56, 216, 20, 7)
                                : QRectF(164, 216, 20, 7));
        }

        if (m_dockSide != 0) {
            const bool hidden = (m_dockSide < 0)
                ? (x() <= m_dockShownX - 20)
                : (x() >= m_dockShownX + 20);
            if (hidden) {
                const QRectF tab = (m_dockSide < 0)
                    ? QRectF(width() - 28, height() / 2.0 - 22, 20, 44)
                    : QRectF(8, height() / 2.0 - 22, 20, 44);
                p.setPen(QPen(QColor(255, 255, 255, 180), 1));
                p.setBrush(QColor(250, 248, 255, 210));
                p.drawRoundedRect(tab, 8, 8);
                QFont f(QStringLiteral("Microsoft YaHei"));
                f.setPixelSize(16);
                f.setBold(true);
                p.setFont(f);
                p.setPen(QColor("#6F5BD0"));
                p.drawText(tab, Qt::AlignCenter,
                           m_dockSide < 0 ? QStringLiteral("›") : QStringLiteral("‹"));
            }
        }

        if (m_mood == Sleep) {
            QFont f(QStringLiteral("Microsoft YaHei"));
            f.setPixelSize(15);
            f.setBold(true);
            p.setFont(f);
            p.setPen(QColor("#8B7CFF"));
            p.drawText(QRect(170, 24, 60, 28), Qt::AlignLeft | Qt::AlignVCenter,
                       QStringLiteral("Z z z"));
        } else if (m_mood == Dance) {
            QFont f(QStringLiteral("Segoe UI Symbol"));
            f.setPixelSize(22);
            p.setFont(f);
            p.setPen(QColor("#B98CFF"));
            p.drawText(QRect(168, 20, 60, 30), Qt::AlignLeft, QStringLiteral("♪  ♫"));
            p.drawText(QRect(150, 62, 40, 28), Qt::AlignLeft, QStringLiteral("♬"));
        } else if (m_mood == Swim) {
            p.setPen(QPen(QColor(110, 190, 255, 170), 3, Qt::SolidLine, Qt::RoundCap));
            p.drawArc(QRectF(34, 204, 172, 24), 0, 180 * 16);
            p.drawArc(QRectF(58, 218, 124, 18), 0, 180 * 16);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(150, 215, 255, 150));
            p.drawEllipse(QRectF(186, 118, 10, 10));
            p.drawEllipse(QRectF(200, 96, 6, 6));
        } else if (m_mood == Mischief) {
            QFont f(QStringLiteral("Segoe UI Emoji"));
            f.setPixelSize(24);
            p.setFont(f);
            p.setPen(QColor("#F2C14E"));
            p.drawText(QRect(166, 20, 60, 36), Qt::AlignLeft, QStringLiteral("😜"));
        } else if (m_mood == Typing) {
            // 小键盘 + 两只爪子交替敲击 + 飘起的固定键帽（不映射真实按键）
            const QRectF kb(52, 192, 136, 34);
            p.setPen(QPen(QColor(139, 124, 255, 210), 2));
            p.setBrush(QColor(29, 27, 42, 238));
            p.drawRoundedRect(kb, 8, 8);
            for (int row = 0; row < 2; ++row) {
                for (int col = 0; col < 6; ++col) {
                    const QRectF key(kb.left() + 8 + col * 20,
                                     kb.top() + 6 + row * 12, 16, 8);
                    const bool active = ((m_tick / 2 + row * 3 + col) % 6 == 0);
                    p.setPen(Qt::NoPen);
                    p.setBrush(active ? QColor(185, 167, 255) : QColor(210, 207, 224));
                    p.drawRoundedRect(key, 2, 2);
                }
            }

            const int phase = (m_tick / 2) % 2;
            p.setPen(Qt::NoPen);
            p.setBrush(QColor("#F2C98A"));
            p.drawEllipse(QRectF(43, 184 - phase * 4, 18, 12));
            p.drawEllipse(QRectF(179, 184 - (1 - phase) * 4, 18, 12));

            const QStringList keys = {
                QStringLiteral("A"), QStringLiteral("S"), QStringLiteral("D"),
                QStringLiteral("J"), QStringLiteral("K"), QStringLiteral("L")
            };
            QFont kf(QStringLiteral("Consolas"));
            kf.setPixelSize(9);
            kf.setBold(true);
            p.setFont(kf);
            for (int i = 0; i < 4; ++i) {
                const qreal y = 174 - ((m_tick * 4 + i * 13) % 54);
                const qreal x = 64 + i * 30 + qSin((m_tick + i * 7) / 3.0) * 5;
                const QRectF key(x, y, 16, 16);
                p.setPen(QPen(QColor(255, 255, 255, 90), 1));
                p.setBrush(QColor(250, 249, 255, 220));
                p.drawRoundedRect(key, 4, 4);
                p.setPen(QColor("#5E4DB2"));
                p.drawText(key, Qt::AlignCenter, keys.at((i + m_tick / 4) % keys.size()));
            }

            QFont tf(QStringLiteral("Microsoft YaHei"));
            tf.setPixelSize(10);
            p.setFont(tf);
            const QRectF tip(146, 14, 82, 22);
            p.setPen(QPen(QColor(255, 255, 255, 50), 1));
            p.setBrush(QColor(35, 33, 48, 230));
            p.drawRoundedRect(tip, 9, 9);
            p.setPen(QColor("#C9BEFF"));
            p.drawText(tip, Qt::AlignCenter, QStringLiteral("噼里啪啦…"));
        } else if (m_mood == CoverEyes) {
            QFont f(QStringLiteral("Segoe UI Emoji"));
            f.setPixelSize(22);
            p.setFont(f);
            p.setPen(QColor("#C9A27E"));
            p.drawText(QRect(166, 20, 60, 36), Qt::AlignLeft, QStringLiteral("🙈"));
        }

        // 气泡
        if (m_showBubble || m_dragging) {
            const QString text = m_dragging
                ? QStringLiteral("拖到聊天窗口松手搜索")
                : QStringLiteral("点我：搜索 / 整理");
            QFont font(QStringLiteral("Microsoft YaHei"));
            font.setPixelSize(13);
            p.setFont(font);
            QFontMetrics fm(font);
            const int tw = fm.horizontalAdvance(text);
            const QRectF bubble(20, 8, qMin(200, tw + 28), 36);
            p.setBrush(QColor("#FFF7E6"));
            p.setPen(QPen(QColor("#E8D5B7"), 1));
            p.drawRoundedRect(bubble, 12, 12);
            p.setPen(QColor("#3A2E22"));
            p.drawText(bubble, Qt::AlignCenter, text);
        }
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton) {
            m_dragging = true;
            m_autoSleeping = false;
            m_dragMoved = false;
            m_pressPos = event->position().toPoint();
            m_dockHideTimer.stop();
            undock();
            m_mood = Idle;
            m_bob = 0;
            m_tilt = 0;
            m_scale = 1.0;
            m_actionTicks = 0;
            m_nextActionTicks = 80;
            m_showBubble = true;
            m_dragOffset = event->globalPosition().toPoint() - frameGeometry().topLeft();
            update();
            event->accept();
        } else if (event->button() == Qt::RightButton) {
            m_mood = Idle;
            m_bob = 0;
            m_tilt = 0;
            m_scale = 1.0;
            m_nextActionTicks = 80;
            showMenu(event->globalPosition().toPoint());
            event->accept();
        } else {
            QWidget::mousePressEvent(event);
        }
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (m_dragging) {
            if ((event->position().toPoint() - m_pressPos).manhattanLength() > 4) {
                m_dragMoved = true;
            }
            move(event->globalPosition().toPoint() - m_dragOffset);
            update();
            event->accept();
        } else {
            QWidget::mouseMoveEvent(event);
        }
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton) {
            m_dragging = false;
            m_mood = Idle;
            m_bob = 0;
            m_tilt = 0;
            m_scale = 1.0;
            m_actionTicks = 0;
            m_nextActionTicks = 80;

            if (!m_dragMoved) {
                m_showBubble = true;
                m_mood = Idle;
                m_bob = 0;
                m_tilt = 0;
                m_scale = 1.0;
                update();
                showMenu(event->globalPosition().toPoint());
                event->accept();
                return;
            }

            // 桌宠在自己的窗口上；先隐藏，才能用 WindowFromPoint 找到下面的聊天窗口
            hide();
            QApplication::processEvents();
            const QString chat = chatWindowAtCursor();
            show();
            raise();

            if (!chat.isEmpty()) {
                showQuickSearch(chat);
            } else {
                const QRect area = availableArea();
                if (frameGeometry().left() <= area.left() + 24) {
                    dockTo(-1);
                } else if (frameGeometry().right() >= area.right() - 24) {
                    dockTo(1);
                } else {
                    undock();
                    update();
                }
            }
            event->accept();
        } else {
            QWidget::mouseReleaseEvent(event);
        }
    }

    void showEvent(QShowEvent *event) override
    {
        if (!m_screenSignalConnected && windowHandle()) {
            connect(windowHandle(), &QWindow::screenChanged, this, [this](QScreen *) {
                if (m_dockSide != 0) dockTo(m_dockSide);
            });
            m_screenSignalConnected = true;
        }
        QWidget::showEvent(event);
    }

    void mouseDoubleClickEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton) {
            m_showBubble = !m_showBubble;
            update();
            event->accept();
        } else {
            QWidget::mouseDoubleClickEvent(event);
        }
    }

private slots:
    void tick()
    {
        m_tick++;
        int every = 1;
        if (m_mood == Idle) every = 2;
        else if (m_mood == Dance) every = 2;
        else if (m_mood == Swim) every = 3;
        else if (m_mood == Sleep) every = 5;
        if (m_tick % every == 0) {
            // 跑步用更快的帧切换，和走路区分开。
            m_animFrame += (m_mood == Run) ? 2 : 1;
        }
        m_breath = 1.0 + 0.018 * qSin(m_tick / 11.0);
        m_blink = (m_tick % 38) < 3;
        if (!m_dragging) updateBehavior();
        update();
    }

    QRect availableArea() const
    {
        QScreen *s = screen();
        if (!s) s = QGuiApplication::primaryScreen();
        return s ? s->availableGeometry() : QRect(0, 0, 1280, 720);
    }

    qint64 systemIdleMs() const
    {
        LASTINPUTINFO info{};
        info.cbSize = sizeof(info);
        if (!GetLastInputInfo(&info)) return 0;
        return static_cast<qint64>(GetTickCount64() - info.dwTime);
    }

    void animateDockTo(int targetX)
    {
        m_dockTargetX = targetX;
        m_dockAnimating = true;
    }

    void dockTo(int side)
    {
        const QRect area = availableArea();
        m_dockSide = side;
        m_dockY = qBound(area.top() + 8, y(), area.bottom() - height() - 8);
        if (side < 0) {
            m_dockShownX = area.left() + 8;
            m_dockHiddenX = area.left() - width() + 34;
        } else {
            m_dockShownX = area.right() - width() - 8;
            m_dockHiddenX = area.right() - 34;
        }
        m_mood = Idle;
        m_bob = 0;
        m_tilt = 0;
        m_scale = 1.0;
        m_dockAt = QDateTime::currentMSecsSinceEpoch();
        m_dockHoverLocked = true;
        move(x(), m_dockY);
        animateDockTo(m_dockHiddenX);
        update();
    }

    void undock()
    {
        m_dockSide = 0;
        m_dockAnimating = false;
        m_dockHoverLocked = false;
        m_dockHideTimer.stop();
    }

    void enterEvent(QEnterEvent *) override
    {
        if (m_dockSide != 0) {
            if (m_dockHoverLocked
                || QDateTime::currentMSecsSinceEpoch() - m_dockAt < 600) {
                return;
            }
            m_dockHideTimer.stop();
            animateDockTo(m_dockShownX);
            update();
        }
    }

    void leaveEvent(QEvent *) override
    {
        if (m_dockSide != 0 && !m_dragging) {
            m_dockHoverLocked = false;
            m_dockHideTimer.start(650);
        }
    }

    void goIdle()
    {
        m_mood = Idle;
        m_autoSleeping = false;
        m_animFrame = 0;
        m_bob = 0;
        m_tilt = 0;
        m_scale = 1.0;
        m_actionTicks = 0;
        // 3–9 秒后就换下一个动作，避免长时间只在走/跑。
        m_nextActionTicks = 30 + QRandomGenerator::global()->bounded(60);
    }

    void chooseActivity()
    {
        const int r = QRandomGenerator::global()->bounded(100);
        if (r < 22) startWalk(4, 240);
        else if (r < 30) startWalk(8, 180);       // 跑步
        else if (r < 44) startDance();
        else if (r < 54) startSwim();
        else if (r < 64) startSleep();
        else if (r < 74) startLook();
        else if (r < 84) startStretch();
        else if (r < 90) startSpin();
        else if (r < 97) {
            static const QStringList dailyClips = {
                QStringLiteral("greet"), QStringLiteral("happy"),
                QStringLiteral("shy"), QStringLiteral("cheer"),
                QStringLiteral("bounce"), QStringLiteral("yawn"),
                QStringLiteral("thinking"), QStringLiteral("relieved"),
                QStringLiteral("celebrate"), QStringLiteral("search")
            };
            const int i = QRandomGenerator::global()->bounded(dailyClips.size());
            startClip(dailyClips.at(i), 65);
        } else {
            startMischief();
        }
    }

    void startClip(const QString &name, int ticks)
    {
        if (!m_clips.contains(name)) return;
        m_mood = Clip;
        m_clipName = name;
        m_animFrame = 0;
        m_actionTicks = ticks;
        m_bob = 0;
        m_tilt = 0;
        m_scale = 1.0;
        m_showBubble = false;
    }

    void startWalk(int speed, int ticks)
    {
        const QRect area = availableArea();
        const int minX = area.left() + 10;
        const int maxX = qMax(minX, area.right() - width() - 10);
        const int minY = qMax(area.top() + 40, area.bottom() - height() - 240);
        const int maxY = qMax(minY, area.bottom() - height() - 16);
        m_target = QPoint(
            minX + QRandomGenerator::global()->bounded(maxX - minX + 1),
            minY + QRandomGenerator::global()->bounded(maxY - minY + 1));
        m_facingLeft = m_target.x() < x();
        m_walkSpeed = speed;
        m_mood = (speed > 4) ? Run : Walk;
        m_animFrame = 0;
        m_actionTicks = ticks;
        m_showBubble = false;
    }

    void startDance()
    {
        m_mood = Dance;
        m_animFrame = 0;
        m_actionTicks = 55 + QRandomGenerator::global()->bounded(35);
        m_showBubble = false;
    }

    void startSwim()
    {
        m_mood = Swim;
        m_animFrame = 0;
        m_actionTicks = 75 + QRandomGenerator::global()->bounded(45);
        m_showBubble = false;
    }

    void startSleep()
    {
        m_mood = Sleep;
        m_animFrame = 0;
        m_actionTicks = 110 + QRandomGenerator::global()->bounded(100);
        m_showBubble = false;
    }

    void startMischief()
    {
        m_mood = Mischief;
        m_animFrame = 0;
        m_actionTicks = 30;
        m_showBubble = false;
    }

    void startLook()
    {
        m_mood = Look;
        m_animFrame = 0;
        m_facingLeft = !m_facingLeft;
        m_actionTicks = 18;
        m_bob = 0;
        m_tilt = 0;
        m_scale = 1.0;
    }

    void startStretch()
    {
        m_mood = Stretch;
        m_animFrame = 0;
        m_actionTicks = 28;
        m_showBubble = false;
    }

    void startSpin()
    {
        m_mood = Spin;
        m_animFrame = 0;
        m_actionTicks = 24;
        m_showBubble = false;
    }

    void onUserTyping()
    {
        if (m_dragging || !m_keyboardReact) return;
        m_autoSleeping = false;
        if (m_mood == Typing) {
            // 连续输入只延长打字状态，不要每按一键重置帧，否则会闪。
            m_actionTicks = 22;
            return;
        }
        m_mood = Typing;
        m_animFrame = 0;
        m_actionTicks = 22;
        m_tilt = 0;
        m_scale = 1.0;
        m_showBubble = false;
        update();
    }

    void triggerActivity(const QString &name)
    {
        if (name == QStringLiteral("vision")) {
            startVisionCapture();
            return;
        }
        if (name == QStringLiteral("walk")) startWalk(4, 240);
        else if (name == QStringLiteral("run")) startWalk(8, 180);
        else if (name == QStringLiteral("dance")) startDance();
        else if (name == QStringLiteral("swim")) startSwim();
        else if (name == QStringLiteral("sleep")) startSleep();
        else if (name == QStringLiteral("mischief")) startMischief();
        else if (name == QStringLiteral("stretch")) startStretch();
        else if (name == QStringLiteral("spin")) startSpin();
        else if (name == QStringLiteral("cover")) {
            m_mood = CoverEyes;
            m_animFrame = 0;
            m_actionTicks = 40;
            m_tilt = 0;
            m_scale = 1.0;
        } else if (m_clips.contains(name)) {
            m_mood = Clip;
            m_clipName = name;
            m_animFrame = 0;
            m_actionTicks = 80;
            m_bob = 0;
            m_tilt = 0;
            m_scale = 1.0;
            m_showBubble = false;
        }
    }

    void updateBehavior()
    {
        if (m_dockAnimating) {
            const int dx = m_dockTargetX - x();
            if (qAbs(dx) <= 18) {
                move(m_dockTargetX, y());
                m_dockAnimating = false;
            } else {
                move(x() + qBound(-18, dx, 18), y());
            }
            return;
        }
        if (m_dockSide != 0) {
            m_bob = 0;
            m_tilt = 0;
            m_scale = 1.0;
            return;
        }

        if (m_autoSleep) {
            const qint64 idle = systemIdleMs();
            if (!m_autoSleeping && m_mood == Idle && idle > 120000) {
                startSleep();
                m_autoSleeping = true;
                return;
            }
            if (m_autoSleeping && idle < 1500) {
                m_autoSleeping = false;
                goIdle();
                return;
            }
        }

        if (m_mood == Idle) {
            if (m_followCursor && --m_followCooldown <= 0) {
                m_followCooldown = 30;
                const QPoint cursor = QCursor::pos();
                const QRect area = availableArea();
                if (area.contains(cursor)) {
                    const QPoint center(x() + width() / 2, y() + height() / 2);
                    if ((cursor - center).manhattanLength() > 140) {
                        QPoint target = cursor - QPoint(width() / 2, height() * 3 / 4);
                        target.setX(qBound(area.left() + 10, target.x(),
                                           area.right() - width() - 10));
                        target.setY(qBound(area.top() + 40, target.y(),
                                           area.bottom() - height() - 16));
                        m_target = target;
                        m_facingLeft = target.x() < x();
                        m_walkSpeed = 5;
                        m_mood = Walk;
                        m_animFrame = 0;
                        m_actionTicks = 160;
                        m_showBubble = false;
                        return;
                    }
                }
            }
            if (--m_nextActionTicks <= 0) chooseActivity();
            return;
        }

        if (m_mood == Walk || m_mood == Run) {
            const int dx = m_target.x() - x();
            const int dy = m_target.y() - y();
            if ((qAbs(dx) <= m_walkSpeed && qAbs(dy) <= 3) || --m_actionTicks <= 0) {
                goIdle();
                return;
            }
            m_facingLeft = dx < 0;
            move(x() + qBound(-m_walkSpeed, dx, m_walkSpeed),
                 y() + qBound(-3, dy, 3));
            m_bob = 0;
            m_tilt = 0;
            m_scale = 1.0;
            return;
        }

        if (m_mood == Dance) {
            m_bob = -qAbs(qSin(m_tick / 3.0)) * 9.0;
            m_tilt = qSin(m_tick / 3.0) * 10.0;
            m_scale = 1.0 + 0.015 * qSin(m_tick / 2.0);
            if (--m_actionTicks <= 0) goIdle();
            return;
        }

        if (m_mood == Swim) {
            m_bob = qSin(m_tick / 4.0) * 6.0;
            m_tilt = 10.0 + qSin(m_tick / 6.0) * 4.0;
            m_scale = 0.94;
            if (--m_actionTicks <= 0) goIdle();
            return;
        }

        if (m_mood == Sleep) {
            m_bob = 0;
            m_tilt = -3.0;
            m_scale = 0.97;
            if (--m_actionTicks <= 0) goIdle();
            return;
        }

        if (m_mood == Mischief) {
            m_bob = -qAbs(qSin(m_tick / 2.0)) * 5.0;
            m_tilt = qSin(m_tick / 2.0) * 9.0;
            m_scale = 1.0 + 0.03 * qAbs(qSin(m_tick / 2.0));
            if (--m_actionTicks <= 0) goIdle();
            return;
        }

        if (m_mood == Stretch) {
            m_bob = 0;
            m_tilt = qSin(m_tick / 4.0) * 3.0;
            m_scale = 1.0 + 0.03 * qAbs(qSin(m_tick / 4.0));
            if (--m_actionTicks <= 0) goIdle();
            return;
        }

        if (m_mood == Spin) {
            m_bob = -qAbs(qSin(m_tick / 2.0)) * 4.0;
            m_tilt = qSin(m_tick / 5.0) * 4.0;
            m_scale = 1.0;
            if (--m_actionTicks <= 0) goIdle();
            return;
        }

        if (m_mood == Typing) {
            m_tilt = qSin(m_tick / 3.0) * 1.2;
            m_bob = -1.5 + qSin(m_tick / 3.0) * 1.0;
            m_scale = 1.0;
            if (--m_actionTicks <= 0) goIdle();
            return;
        }

        if (m_mood == CoverEyes) {
            m_tilt = 0;
            m_bob = 0;
            m_scale = 1.0;
            if (--m_actionTicks <= 0) goIdle();
            return;
        }

        if (m_mood == Clip) {
            m_tilt = 0;
            m_bob = 0;
            m_scale = 1.0;
            if (--m_actionTicks <= 0) goIdle();
            return;
        }

        if (m_mood == Look) {
            m_bob = 0;
            m_tilt = 0;
            m_scale = 1.0;
            if (--m_actionTicks <= 0) goIdle();
        }
    }

    const QVector<QPixmap> &framesForMood() const
    {
        QString key;
        switch (m_mood) {
        case Walk:
        case Run:
            key = m_facingLeft ? QStringLiteral("walk_l") : QStringLiteral("walk_r");
            break;
        case Dance:
            key = QStringLiteral("dance");
            break;
        case Swim:
            key = QStringLiteral("swim");
            break;
        case Sleep:
            key = QStringLiteral("doze");
            break;
        case Mischief:
            key = QStringLiteral("jump");
            break;
        case Typing:
            key = QStringLiteral("work");
            break;
        case CoverEyes:
            key = QStringLiteral("waiting");
            break;
        case Look:
            key = QStringLiteral("look");
            break;
        case Stretch:
            key = QStringLiteral("stretch");
            break;
        case Spin:
            key = QStringLiteral("look");
            break;
        case Clip:
            key = m_clipName;
            break;
        case Idle:
        default:
            break;
        }
        if (!key.isEmpty()) {
            auto it = m_clips.constFind(key);
            if (it != m_clips.constEnd() && !it.value().isEmpty()) return it.value();
        }
        return m_frames;
    }

    void loadFrames()
    {
        const QString appDir = QCoreApplication::applicationDirPath();
        const QStringList dirs = {
            QDir(appDir).filePath(QStringLiteral("assets/pet3d")),
            QDir(appDir).filePath(QStringLiteral("../../assets/pet3d")),
            QDir(QDir::currentPath()).filePath(QStringLiteral("skeleton-widgets/assets/pet3d")),
            QDir(QDir::currentPath()).filePath(QStringLiteral("assets/pet3d"))
        };

        for (const QString &dirPath : dirs) {
            QDir dir(dirPath);
            if (!dir.exists()) continue;
            QVector<QPixmap> frames;
            for (int i = 0; i < 32; ++i) {
                const QString file = dir.filePath(QStringLiteral("idle_%1.png").arg(i, 2, 10, QLatin1Char('0')));
                if (!QFileInfo::exists(file)) continue;
                QPixmap pix(file);
                if (!pix.isNull()) frames.push_back(pix);
            }
            if (frames.isEmpty()) continue;

            m_frames = frames;
            m_frame = 0;
            m_animFrame = 0;

            QFile manifest(dir.filePath(QStringLiteral("animation.json")));
            if (manifest.open(QIODevice::ReadOnly)) {
                const QJsonObject root = QJsonDocument::fromJson(manifest.readAll()).object();
                const QJsonObject clips = root.value(QStringLiteral("clips")).toObject();
                for (auto it = clips.constBegin(); it != clips.constEnd(); ++it) {
                    const QJsonArray frameNames = it.value().toObject()
                        .value(QStringLiteral("frames")).toArray();
                    QVector<QPixmap> clip;
                    for (const QJsonValue &value : frameNames) {
                        const QString name = value.toString();
                        QPixmap pix(dir.filePath(name + QStringLiteral(".png")));
                        if (pix.isNull() && name.startsWith(QStringLiteral("idle_"))) {
                            const int n = name.mid(5).toInt();
                            pix = QPixmap(dir.filePath(
                                QStringLiteral("idle_%1.png").arg(n, 2, 10, QLatin1Char('0'))));
                        }
                        if (!pix.isNull()) clip.push_back(pix);
                    }
                    if (!clip.isEmpty()) m_clips.insert(it.key().toLower(), clip);
                }
            }

            auto loadClip = [&](const QString &key, const QString &prefix, int count) {
                QVector<QPixmap> clip;
                for (int i = 0; i < count; ++i) {
                    const QString file = dir.filePath(
                        QStringLiteral("%1_%2.png").arg(prefix).arg(i));
                    QPixmap pix(file);
                    if (!pix.isNull()) clip.push_back(pix);
                }
                if (!clip.isEmpty()) m_clips.insert(key, clip);
            };
            loadClip(QStringLiteral("walk_r"), QStringLiteral("right"), 8);
            loadClip(QStringLiteral("walk_l"), QStringLiteral("left"), 8);
            loadClip(QStringLiteral("wave"), QStringLiteral("wave"), 4);
            loadClip(QStringLiteral("jump"), QStringLiteral("jump"), 5);
            loadClip(QStringLiteral("doze"), QStringLiteral("doze"), 4);
            loadClip(QStringLiteral("work"), QStringLiteral("work"), 6);
            loadClip(QStringLiteral("look"), QStringLiteral("look"), 16);
            loadClip(QStringLiteral("waiting"), QStringLiteral("waiting"), 6);
            loadClip(QStringLiteral("stretch"), QStringLiteral("stretch"), 4);

            auto loadPattern = [&](const QString &key, const QString &prefix) {
                QVector<QPixmap> clip;
                for (int i = 0; i < 128; ++i) {
                    const QString file = dir.filePath(
                        QStringLiteral("%1_%2.png").arg(prefix).arg(i));
                    if (!QFileInfo::exists(file)) break;
                    QPixmap pix(file);
                    if (!pix.isNull()) clip.push_back(pix);
                }
                if (!clip.isEmpty()) m_clips.insert(key, clip);
            };
            loadPattern(QStringLiteral("dance"), QStringLiteral("dance"));
            loadPattern(QStringLiteral("swim"), QStringLiteral("swim"));

            if (!m_clips.contains(QStringLiteral("dance"))) {
                QVector<QPixmap> dance;
                if (m_clips.contains(QStringLiteral("wave"))) dance += m_clips.value(QStringLiteral("wave"));
                if (m_clips.contains(QStringLiteral("jump"))) dance += m_clips.value(QStringLiteral("jump"));
                if (m_clips.contains(QStringLiteral("look"))) {
                    const QVector<QPixmap> look = m_clips.value(QStringLiteral("look"));
                    for (int i = 0; i < look.size() && i < 8; ++i) dance += look.at(i);
                }
                if (m_clips.contains(QStringLiteral("wave"))) dance += m_clips.value(QStringLiteral("wave"));
                if (!dance.isEmpty()) m_clips.insert(QStringLiteral("dance"), dance);
            }

            if (!m_clips.contains(QStringLiteral("swim"))) {
                QVector<QPixmap> swim;
                if (m_clips.contains(QStringLiteral("stretch"))) swim += m_clips.value(QStringLiteral("stretch"));
                if (m_clips.contains(QStringLiteral("waiting"))) swim += m_clips.value(QStringLiteral("waiting"));
                if (!swim.isEmpty()) m_clips.insert(QStringLiteral("swim"), swim);
            }
            return;
        }
    }

private:
    void populateMenu(QMenu *menu)
    {
        QAction *showAct = menu->addAction(QStringLiteral("显示 / 隐藏"));
        connect(showAct, &QAction::triggered, this, [this]() {
            setVisible(!isVisible());
        });

        menu->addSeparator();
        QMenu *searchMenu = menu->addMenu(QStringLiteral("搜索"));
        QAction *quickAct = searchMenu->addAction(QStringLiteral("快速搜索…"));
        connect(quickAct, &QAction::triggered, this, [this]() { showQuickSearch(); });
        QAction *advancedAct = searchMenu->addAction(QStringLiteral("高级搜索…"));
        connect(advancedAct, &QAction::triggered, this, [this]() {
            SearchDialog dlg(this);
            dlg.exec();
        });

        QMenu *toolsMenu = menu->addMenu(QStringLiteral("文件工具"));
        QAction *scanAct = toolsMenu->addAction(QStringLiteral("扫描重复…"));
        connect(scanAct, &QAction::triggered, this, [this]() {
            ScanDialog dlg(this);
            dlg.exec();
        });
        QAction *spaceAct = toolsMenu->addAction(QStringLiteral("空间地图…"));
        connect(spaceAct, &QAction::triggered, this, [this]() {
            SpaceDialog dlg(this);
            dlg.exec();
        });
        toolsMenu->addSeparator();
        QAction *quarantineAct = toolsMenu->addAction(QStringLiteral("隔离区…"));
        connect(quarantineAct, &QAction::triggered, this, [this]() {
            QuarantineDialog dlg(this);
            dlg.exec();
        });
        QAction *indexStatusAct = toolsMenu->addAction(QStringLiteral("索引状态…"));
        connect(indexStatusAct, &QAction::triggered, this, [this]() {
            IndexStatusDialog dlg(this);
            dlg.exec();
        });

        QMenu *funMenu = menu->addMenu(QStringLiteral("互动"));
        auto addTo = [this](QMenu *target, const QString &label, const QString &id) {
            QAction *act = target->addAction(label);
            connect(act, &QAction::triggered, this, [this, id]() { triggerActivity(id); });
        };

        QMenu *daily = funMenu->addMenu(QStringLiteral("日常"));
        addTo(daily, QStringLiteral("散步"), QStringLiteral("walk"));
        addTo(daily, QStringLiteral("跑步"), QStringLiteral("run"));
        addTo(daily, QStringLiteral("跳舞"), QStringLiteral("dance"));
        addTo(daily, QStringLiteral("游泳"), QStringLiteral("swim"));
        addTo(daily, QStringLiteral("睡觉"), QStringLiteral("sleep"));
        addTo(daily, QStringLiteral("伸懒腰"), QStringLiteral("stretch"));
        addTo(daily, QStringLiteral("转圈"), QStringLiteral("spin"));
        addTo(daily, QStringLiteral("打哈欠"), QStringLiteral("yawn"));

        QMenu *mood = funMenu->addMenu(QStringLiteral("情绪"));
        addTo(mood, QStringLiteral("打招呼"), QStringLiteral("greet"));
        addTo(mood, QStringLiteral("开心"), QStringLiteral("happy"));
        addTo(mood, QStringLiteral("害羞"), QStringLiteral("shy"));
        addTo(mood, QStringLiteral("庆祝"), QStringLiteral("celebrate"));
        addTo(mood, QStringLiteral("思考"), QStringLiteral("thinking"));
        addTo(mood, QStringLiteral("不耐烦"), QStringLiteral("impatient"));
        addTo(mood, QStringLiteral("松口气"), QStringLiteral("relieved"));
        addTo(mood, QStringLiteral("失败"), QStringLiteral("failed"));
        addTo(mood, QStringLiteral("跺脚"), QStringLiteral("stomp"));
        addTo(mood, QStringLiteral("加油"), QStringLiteral("cheer"));

        QMenu *work = funMenu->addMenu(QStringLiteral("工作"));
        addTo(work, QStringLiteral("打板/工作"), QStringLiteral("work"));
        addTo(work, QStringLiteral("检查"), QStringLiteral("review"));
        addTo(work, QStringLiteral("等待"), QStringLiteral("waiting"));
        addTo(work, QStringLiteral("搜索"), QStringLiteral("search"));
        addTo(work, QStringLiteral("弹跳"), QStringLiteral("bounce"));
        addTo(work, QStringLiteral("抓取"), QStringLiteral("grab"));
        addTo(work, QStringLiteral("低电量"), QStringLiteral("token_low"));

        QMenu *festival = funMenu->addMenu(QStringLiteral("节日"));
        addTo(festival, QStringLiteral("黑猫"), QStringLiteral("black_cat"));
        addTo(festival, QStringLiteral("幽灵布"), QStringLiteral("ghost_sheet"));
        addTo(festival, QStringLiteral("魔方"), QStringLiteral("rubik"));
        addTo(festival, QStringLiteral("不给糖就捣蛋"), QStringLiteral("trick_or_treat"));
        addTo(festival, QStringLiteral("吸血鬼披风"), QStringLiteral("vampire_cape"));
        addTo(festival, QStringLiteral("女巫咒语"), QStringLiteral("witch_spell"));

        funMenu->addSeparator();
        addTo(funMenu, QStringLiteral("捂眼（密码）"), QStringLiteral("cover"));
        addTo(funMenu, QStringLiteral("识屏（本地）…"), QStringLiteral("vision"));
        QAction *kbReact = funMenu->addAction(QStringLiteral("键盘互动（不读取内容）"));
        kbReact->setCheckable(true);
        kbReact->setChecked(m_keyboardReact);
        connect(kbReact, &QAction::toggled, this, [this](bool on) {
            m_keyboardReact = on;
            QSettings().setValue(QStringLiteral("pet/keyboardReact"), on);
        });

        QAction *followAct = funMenu->addAction(QStringLiteral("跟随鼠标"));
        followAct->setCheckable(true);
        followAct->setChecked(m_followCursor);
        connect(followAct, &QAction::toggled, this, [this](bool on) {
            m_followCursor = on;
            m_followCooldown = 20;
            QSettings().setValue(QStringLiteral("pet/followCursor"), on);
        });

        QAction *sleepAct = funMenu->addAction(QStringLiteral("系统空闲时睡觉"));
        sleepAct->setCheckable(true);
        sleepAct->setChecked(m_autoSleep);
        connect(sleepAct, &QAction::toggled, this, [this](bool on) {
            m_autoSleep = on;
            QSettings().setValue(QStringLiteral("pet/autoSleep"), on);
        });

        menu->addSeparator();
        QAction *settingsAct = menu->addAction(QStringLiteral("设置…"));
        connect(settingsAct, &QAction::triggered, this, [this]() { showSettings(); });
        QAction *quitAct = menu->addAction(QStringLiteral("退出"));
        connect(quitAct, &QAction::triggered, qApp, &QApplication::quit);
    }

    void setupTray()
    {
        QIcon trayIcon = QApplication::windowIcon();
        if (trayIcon.isNull()) {
            QPixmap pm(64, 64);
            pm.fill(Qt::transparent);
            QPainter p(&pm);
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor("#F2C98A"));
            p.drawEllipse(QRectF(10, 10, 44, 44));
            p.setBrush(QColor("#3A2E22"));
            p.drawEllipse(QRectF(22, 28, 6, 8));
            p.drawEllipse(QRectF(36, 28, 6, 8));
            p.setBrush(QColor("#C97B84"));
            p.drawEllipse(QRectF(29, 38, 6, 4));
            trayIcon = QIcon(pm);
        }
        m_tray = new QSystemTrayIcon(trayIcon, this);
        m_tray->setToolTip(QStringLiteral("桌宠：Comi（可米） · DunDun"));

        auto *menu = new QMenu(this);
        populateMenu(menu);
        m_tray->setContextMenu(menu);
        connect(m_tray, &QSystemTrayIcon::activated, this,
                [this](QSystemTrayIcon::ActivationReason reason) {
                    if (reason == QSystemTrayIcon::DoubleClick) {
                        setVisible(!isVisible());
                    }
                });
        m_tray->show();
    }

    void showMenu(const QPoint &globalPos)
    {
        QMenu menu(this);
        populateMenu(&menu);
        menu.adjustSize();
        QPoint pos = globalPos;
        QScreen *screen = QApplication::screenAt(globalPos);
        if (!screen) screen = QGuiApplication::primaryScreen();
        if (screen) {
            const QRect area = screen->availableGeometry();
            const QSize size = menu.sizeHint();
            pos.setX(qBound(area.left() + 4, pos.x(), area.right() - size.width() - 4));
            pos.setY(qBound(area.top() + 4, pos.y(), area.bottom() - size.height() - 4));
        }
        menu.exec(pos);
    }

    enum Mood { Idle, Walk, Run, Dance, Swim, Sleep, Mischief, Look, Typing, CoverEyes, Stretch, Spin, Clip };
    Mood m_mood = Idle;
    QPoint m_target;
    int m_actionTicks = 0;
    int m_nextActionTicks = 60;
    int m_walkSpeed = 4;
    bool m_keyboardReact = true;
    bool m_followCursor = false;
    bool m_autoSleep = true;
    bool m_autoSleeping = false;
    int m_followCooldown = 20;
    QString m_clipName;
    bool m_facingLeft = false;
    qreal m_bob = 0.0;
    qreal m_tilt = 0.0;
    qreal m_scale = 1.0;
    KeyboardWatcher m_keyboard;

    QTimer m_timer;
    QTimer m_dockHideTimer;
    int m_dockSide = 0; // -1 左, +1 右
    int m_dockShownX = 0;
    int m_dockHiddenX = 0;
    int m_dockTargetX = 0;
    int m_dockY = 0;
    bool m_dockAnimating = false;
    bool m_screenSignalConnected = false;
    qint64 m_dockAt = 0;
    bool m_dockHoverLocked = false;
    QPoint m_pressPos;
    bool m_dragMoved = false;
    QSystemTrayIcon *m_tray = nullptr;
    QPointer<QuickSearch> m_quickSearch;
    QPointer<SettingsDialog> m_settingsDlg;
    QPointer<ScreenCaptureOverlay> m_capture;
    bool m_dragging = false;
    bool m_blink = false;
    bool m_showBubble = false;
    QPoint m_dragOffset;
    qreal m_breath = 1.0;
    int m_tick = 0;
    QVector<QPixmap> m_frames;
    QHash<QString, QVector<QPixmap>> m_clips;
    int m_frame = 0;
    int m_animFrame = 0;
};

class GlobalHotkey
{
public:
    ~GlobalHotkey()
    {
        if (m_hook) UnhookWindowsHookEx(m_hook);
        s_instance = nullptr;
    }

    bool start(int preset, std::function<void()> callback)
    {
        m_preset = preset;
        m_callback = std::move(callback);
        s_instance = this;
        m_hook = SetWindowsHookExW(WH_KEYBOARD_LL, &GlobalHotkey::keyboardProc,
                                   GetModuleHandleW(nullptr), 0);
        return m_hook != nullptr;
    }

    void setPreset(int preset)
    {
        m_preset = preset;
        m_spaceDown = false;
    }

private:
    static LRESULT CALLBACK keyboardProc(int code, WPARAM wParam, LPARAM lParam)
    {
        auto *self = s_instance;
        if (code == HC_ACTION && self) {
            auto *kb = reinterpret_cast<KBDLLHOOKSTRUCT *>(lParam);
            const bool down = (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN);
            const bool up = (wParam == WM_KEYUP || wParam == WM_SYSKEYUP);
            if (down) {
                if (kb->vkCode == VK_CONTROL) self->m_ctrl = true;
                else if (kb->vkCode == VK_MENU) self->m_alt = true;
                else if (kb->vkCode == VK_SHIFT) self->m_shift = true;
                else if (kb->vkCode == VK_SPACE && !self->m_spaceDown) {
                    self->m_spaceDown = true;
                    const bool match =
                        (self->m_preset == 0 && self->m_ctrl && self->m_alt)
                        || (self->m_preset == 1 && self->m_ctrl && self->m_shift)
                        || (self->m_preset == 2 && self->m_alt);
                    if (match && self->m_callback) self->m_callback();
                }
            } else if (up) {
                if (kb->vkCode == VK_CONTROL) self->m_ctrl = false;
                else if (kb->vkCode == VK_MENU) self->m_alt = false;
                else if (kb->vkCode == VK_SHIFT) self->m_shift = false;
                else if (kb->vkCode == VK_SPACE) self->m_spaceDown = false;
            }
        }
        return CallNextHookEx(nullptr, code, wParam, lParam);
    }

    static GlobalHotkey *s_instance;
    HHOOK m_hook = nullptr;
    std::function<void()> m_callback;
    int m_preset = 0;
    bool m_ctrl = false;
    bool m_alt = false;
    bool m_shift = false;
    bool m_spaceDown = false;
};

GlobalHotkey *GlobalHotkey::s_instance = nullptr;

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("DunDun"));
    QApplication::setApplicationVersion(QStringLiteral(DUNDUN_VERSION));
    QApplication::setOrganizationName(QStringLiteral("DunDun"));
    QApplication::setQuitOnLastWindowClosed(false);

    const QStringList iconCandidates = {
        QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("app.ico")),
        QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("../../app.ico")),
        QDir(QDir::currentPath()).filePath(QStringLiteral("skeleton-widgets/app.ico"))
    };
    for (const QString &iconPath : iconCandidates) {
        if (!QFileInfo::exists(iconPath)) continue;
        const QIcon icon(iconPath);
        if (!icon.isNull()) {
            QApplication::setWindowIcon(icon);
            break;
        }
    }

    PetWindow pet;
    pet.show();

    const QStringList startupArgs = QCoreApplication::arguments();
    const int activityIndex = startupArgs.indexOf(QStringLiteral("--activity"));
    if (activityIndex >= 0 && activityIndex + 1 < startupArgs.size()) {
        const QString activity = startupArgs.at(activityIndex + 1);
        QTimer::singleShot(800, &pet, [&pet, activity]() { pet.runActivity(activity); });
    }

    GlobalHotkey hotkey;
    const int initialHotkey = QSettings().value(QStringLiteral("hotkey/preset"), 0).toInt();
    if (!hotkey.start(initialHotkey, [&pet]() { pet.toggleQuickSearch(); })) {
        pet.notify(QStringLiteral("全局快捷键键盘钩子创建失败"));
    }
    QObject::connect(&pet, &PetWindow::settingsChanged, &app, [&hotkey]() {
        hotkey.setPreset(QSettings().value(QStringLiteral("hotkey/preset"), 0).toInt());
    });

    bool debugWindow = false;
    for (const QString &arg : startupArgs) {
        if (arg.startsWith(QStringLiteral("--open-"))
            || arg == QStringLiteral("--show-welcome")) {
            debugWindow = true;
        }
    }
    if (!debugWindow
        && !QSettings().value(QStringLiteral("onboarding/done"), false).toBool()) {
        QTimer::singleShot(700, &pet, [&pet]() {
            WelcomeDialog dlg(&pet);
            dlg.exec();
        });
    }

    // 开发/测试入口：DunDun.exe --open-search / --open-space / --open-advanced-search
    if (QCoreApplication::arguments().contains(QStringLiteral("--show-welcome"))) {
        QTimer::singleShot(300, &pet, [&pet]() {
            WelcomeDialog dlg(&pet);
            dlg.exec();
        });
    } else if (QCoreApplication::arguments().contains(QStringLiteral("--open-search"))) {
        QTimer::singleShot(300, &pet, [&pet]() {
            pet.showQuickSearch();
        });
    } else if (QCoreApplication::arguments().contains(QStringLiteral("--open-advanced-search"))) {
        QTimer::singleShot(300, &pet, [&pet]() {
            SearchDialog dlg(&pet);
            dlg.exec();
        });
    } else if (QCoreApplication::arguments().contains(QStringLiteral("--open-space"))) {
        QTimer::singleShot(300, &pet, [&pet]() {
            SpaceDialog dlg(&pet);
            dlg.exec();
        });
    } else if (QCoreApplication::arguments().contains(QStringLiteral("--open-scan"))) {
        QTimer::singleShot(300, &pet, [&pet]() {
            ScanDialog dlg(&pet);
            dlg.exec();
        });
    } else if (QCoreApplication::arguments().contains(QStringLiteral("--open-quarantine"))) {
        QTimer::singleShot(300, &pet, [&pet]() {
            QuarantineDialog dlg(&pet);
            dlg.exec();
        });
    } else if (QCoreApplication::arguments().contains(QStringLiteral("--open-index-status"))) {
        QTimer::singleShot(300, &pet, [&pet]() {
            IndexStatusDialog dlg(&pet);
            dlg.exec();
        });
    } else if (QCoreApplication::arguments().contains(QStringLiteral("--open-settings"))) {
        QTimer::singleShot(300, &pet, [&pet]() { pet.showSettings(); });
    }

    return app.exec();
}

#include "main.moc"
