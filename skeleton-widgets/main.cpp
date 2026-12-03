#define NOMINMAX
#include <windows.h>

#include <QApplication>
#include <QDate>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QPointer>
#include <QPixmap>
#include <QRandomGenerator>
#include <QSettings>
#include <QStandardPaths>
#include <QVector>
#include <QWidget>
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

class PetWindow : public QWidget
{
    Q_OBJECT

public:
    explicit PetWindow(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setWindowTitle(QStringLiteral("DunDun"));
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

        setupTray();
        loadFrames();
        QTimer::singleShot(1500, this, &PetWindow::checkQuarantineReminder);
        QTimer::singleShot(2400, this, &PetWindow::checkIndexReminder);
    }

    void showQuickSearch()
    {
        if (!m_quickSearch) {
            m_quickSearch = new QuickSearch(this);
        }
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
            m_tray->showMessage(QStringLiteral("DunDun"), text,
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
        // 呼吸 + 走路上下浮动
        p.translate(width() / 2.0, height() / 2.0);
        p.scale(m_breath, m_breath);
        p.translate(-width() / 2.0, -height() / 2.0 + m_bob);
        if (m_facingLeft) {
            p.translate(width(), 0);
            p.scale(-1, 1);
        }

        if (!m_frames.isEmpty()) {
            p.setRenderHint(QPainter::SmoothPixmapTransform, true);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0, 0, 0, 45));
            p.drawEllipse(QRectF(62, 210, 116, 16));

            const QPixmap &pix = m_frames.at(m_frame % m_frames.size());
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

        if (m_mood == Nap) {
            QFont zfont(QStringLiteral("Microsoft YaHei"));
            zfont.setPixelSize(15);
            zfont.setBold(true);
            p.setFont(zfont);
            p.setPen(QColor("#8B7CFF"));
            p.drawText(QRect(174, 26, 52, 28), Qt::AlignLeft | Qt::AlignVCenter,
                       QStringLiteral("Z z z"));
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
            m_mood = Idle;
            m_bob = 0;
            m_actionTicks = 0;
            m_nextActionTicks = 80;
            m_showBubble = true;
            m_dragOffset = event->globalPosition().toPoint() - frameGeometry().topLeft();
            update();
            event->accept();
        } else if (event->button() == Qt::RightButton) {
            m_mood = Idle;
            m_bob = 0;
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
            m_actionTicks = 0;
            m_nextActionTicks = 80;

            // 桌宠在自己的窗口上；先隐藏，才能用 WindowFromPoint 找到下面的聊天窗口
            hide();
            QApplication::processEvents();
            const QString chat = chatWindowAtCursor();
            show();
            raise();

            if (!chat.isEmpty()) {
                SearchDialog dlg(this, chat);
                dlg.exec();
            } else {
                update();
            }
            event->accept();
        } else {
            QWidget::mouseReleaseEvent(event);
        }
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
        if (!m_frames.isEmpty()) {
            m_frame = (m_frame + 1) % m_frames.size();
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

    void goIdle()
    {
        m_mood = Idle;
        m_bob = 0;
        m_actionTicks = 0;
        m_nextActionTicks = 60 + QRandomGenerator::global()->bounded(120);
    }

    void chooseActivity()
    {
        const QRect area = availableArea();
        const int r = QRandomGenerator::global()->bounded(100);
        if (r < 55) {
            const int minX = area.left() + 10;
            const int maxX = qMax(minX, area.right() - width() - 10);
            const int minY = qMax(area.top() + 40, area.bottom() - height() - 220);
            const int maxY = qMax(minY, area.bottom() - height() - 16);
            m_target = QPoint(
                minX + QRandomGenerator::global()->bounded(maxX - minX + 1),
                minY + QRandomGenerator::global()->bounded(maxY - minY + 1));
            m_facingLeft = m_target.x() < x();
            m_mood = Walk;
            m_actionTicks = 260;
        } else if (r < 70) {
            m_mood = Nap;
            m_bob = 0;
            m_actionTicks = 90 + QRandomGenerator::global()->bounded(110);
            m_showBubble = false;
        } else if (r < 85) {
            m_mood = Play;
            m_actionTicks = 30;
            m_showBubble = false;
        } else {
            m_mood = Look;
            m_facingLeft = !m_facingLeft;
            m_actionTicks = 18;
            m_bob = 0;
        }
    }

    void updateBehavior()
    {
        if (m_mood == Idle) {
            if (--m_nextActionTicks <= 0) chooseActivity();
            return;
        }

        if (m_mood == Walk) {
            const int dx = m_target.x() - x();
            const int dy = m_target.y() - y();
            if ((qAbs(dx) <= 4 && qAbs(dy) <= 3) || --m_actionTicks <= 0) {
                goIdle();
                return;
            }
            m_facingLeft = dx < 0;
            move(x() + qBound(-4, dx, 4), y() + qBound(-2, dy, 2));
            m_bob = 2.0 * qSin(m_tick / 2.0);
            return;
        }

        if (m_mood == Nap) {
            m_bob = 0;
            if (--m_actionTicks <= 0) goIdle();
            return;
        }

        if (m_mood == Play) {
            m_bob = -qAbs(qSin(m_tick / 2.5)) * 10.0;
            if (--m_actionTicks <= 0) goIdle();
            return;
        }

        if (m_mood == Look) {
            m_bob = 0;
            if (--m_actionTicks <= 0) goIdle();
        }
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
            if (!frames.isEmpty()) {
                m_frames = frames;
                m_frame = 0;
                return;
            }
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

        menu->addSeparator();
        QAction *settingsAct = menu->addAction(QStringLiteral("设置…"));
        connect(settingsAct, &QAction::triggered, this, [this]() {
            SettingsDialog dlg(this);
            if (dlg.exec() == QDialog::Accepted) {
                if (m_quickSearch) m_quickSearch->reloadTheme();
                emit settingsChanged();
            }
        });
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
        m_tray->setToolTip(QStringLiteral("囤囤鼠 · DunDun"));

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

    enum Mood { Idle, Walk, Nap, Play, Look };
    Mood m_mood = Idle;
    QPoint m_target;
    int m_actionTicks = 0;
    int m_nextActionTicks = 60;
    bool m_facingLeft = false;
    qreal m_bob = 0.0;

    QTimer m_timer;
    QSystemTrayIcon *m_tray = nullptr;
    QPointer<QuickSearch> m_quickSearch;
    bool m_dragging = false;
    bool m_blink = false;
    bool m_showBubble = false;
    QPoint m_dragOffset;
    qreal m_breath = 1.0;
    int m_tick = 0;
    QVector<QPixmap> m_frames;
    int m_frame = 0;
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

    GlobalHotkey hotkey;
    const int initialHotkey = QSettings().value(QStringLiteral("hotkey/preset"), 0).toInt();
    if (!hotkey.start(initialHotkey, [&pet]() { pet.toggleQuickSearch(); })) {
        pet.notify(QStringLiteral("全局快捷键键盘钩子创建失败"));
    }
    QObject::connect(&pet, &PetWindow::settingsChanged, &app, [&hotkey]() {
        hotkey.setPreset(QSettings().value(QStringLiteral("hotkey/preset"), 0).toInt());
    });

    const QStringList startupArgs = QCoreApplication::arguments();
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
        QTimer::singleShot(300, &pet, [&pet]() {
            SettingsDialog dlg(&pet);
            dlg.exec();
        });
    }

    return app.exec();
}

#include "main.moc"
