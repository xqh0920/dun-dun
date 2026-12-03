#include "quicksearch.h"

#include "aidialog.h"
#include "ocrresultdialog.h"
#include "searchdialog.h"

#include <QApplication>
#include <QCoreApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QCursor>
#include <QGuiApplication>
#include <QMoveEvent>
#include <QDate>
#include <QDateTime>
#include <QRegularExpression>
#include <QDesktopServices>
#include <QDir>
#include <QDrag>
#include <QFile>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QMessageBox>
#include <QFontMetrics>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QImageReader>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QProcess>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QStandardPaths>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#include "sqlite3.h"

namespace {

constexpr int PathRole = Qt::UserRole + 1;
constexpr int SizeRole = Qt::UserRole + 2;
constexpr int ChatRole = Qt::UserRole + 3;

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
            if (!img.isNull()) return QIcon(QPixmap::fromImage(img));
        }
    }
    static QFileIconProvider provider;
    const QIcon shell = provider.icon(QFileInfo(path));
    if (!shell.isNull()) return shell;
    return owner->style()->standardIcon(QStyle::SP_FileIcon);
}

class GlassPanel : public QWidget
{
public:
    GlassPanel(QWidget *parent, Qt::WindowFlags flags)
        : QWidget(parent, flags)
    {
        setAttribute(Qt::WA_TranslucentBackground);
    }

    void setColors(const QColor &background, const QColor &border)
    {
        m_background = background;
        m_border = border;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setBrush(m_background);
        p.setPen(QPen(m_border, 1));
        p.drawRoundedRect(rect().adjusted(0, 0, -1, -1), 16, 16);
    }

private:
    QColor m_background{24, 24, 33, 245};
    QColor m_border{255, 255, 255, 28};
};

class ResultDelegate : public QStyledItemDelegate
{
public:
    explicit ResultDelegate(QObject *parent = nullptr) : QStyledItemDelegate(parent) {}

    void setColors(const QColor &card, const QColor &selected, const QColor &hover,
                   const QColor &text, const QColor &sub, const QColor &right)
    {
        m_card = card;
        m_selected = selected;
        m_hover = hover;
        m_text = text;
        m_sub = sub;
        m_right = right;
    }

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override
    {
        return QSize(520, 48);
    }

    void paint(QPainter *p, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override
    {
        p->save();
        p->setRenderHint(QPainter::Antialiasing, true);

        const QRect r = option.rect.adjusted(8, 1, -8, -1);
        if (option.state & QStyle::State_Selected) {
            p->setPen(Qt::NoPen);
            p->setBrush(m_selected);
            p->drawRoundedRect(r.adjusted(0, 2, 0, -2), 8, 8);
        } else if (option.state & QStyle::State_MouseOver) {
            p->setPen(Qt::NoPen);
            p->setBrush(m_hover);
            p->drawRoundedRect(r.adjusted(0, 2, 0, -2), 8, 8);
        }

        const QIcon icon = qvariant_cast<QIcon>(index.data(Qt::DecorationRole));
        const QRect iconRect(r.left() + 8, r.top() + (r.height() - 32) / 2, 32, 32);
        icon.paint(p, iconRect, Qt::AlignCenter, QIcon::Normal);

        const QString name = index.data(Qt::DisplayRole).toString();
        const QString path = index.data(PathRole).toString();
        const QString chat = index.data(ChatRole).toString();
        const qint64 size = index.data(SizeRole).toLongLong();

        const int textLeft = iconRect.right() + 9;
        const int rightWidth = 92;
        const int textWidth = qMax(20, r.right() - textLeft - rightWidth - 8);

        QFont f = option.font;
        f.setBold(true);
        f.setPixelSize(12);
        p->setFont(f);
        p->setPen(m_text);
        const QString nameText = QFontMetrics(f).elidedText(name, Qt::ElideMiddle, textWidth);
        p->drawText(QRect(textLeft, r.top() + 5, textWidth, 16),
                    Qt::AlignLeft | Qt::AlignVCenter, nameText);

        f.setBold(false);
        f.setPixelSize(9);
        p->setFont(f);
        p->setPen(m_sub);
        const QString sub = QFontMetrics(f).elidedText(path, Qt::ElideMiddle, textWidth);
        p->drawText(QRect(textLeft, r.top() + 23, textWidth, 14),
                    Qt::AlignLeft | Qt::AlignVCenter, sub);

        f.setPixelSize(9);
        p->setFont(f);
        p->setPen(m_right);
        QString right = formatBytes(size);
        if (!chat.isEmpty()) right += QStringLiteral("  ·  ") + chat;
        p->drawText(QRect(r.right() - rightWidth, r.top() + 5, rightWidth - 8, 32),
                    Qt::AlignRight | Qt::AlignVCenter, right);

        p->setPen(QPen(QColor(255, 255, 255, 10), 1));
        p->drawLine(r.left() + 4, r.bottom(), r.right() - 4, r.bottom());
        p->restore();
    }

private:
    QColor m_card{28, 28, 36, 242};
    QColor m_selected{124, 92, 255, 150};
    QColor m_hover{255, 255, 255, 16};
    QColor m_text{"#F3F1FA"};
    QColor m_sub{"#9793A6"};
    QColor m_right{"#BDB8CC"};
};

} // namespace

QuickSearch::QuickSearch(QWidget *parent)
    : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint)
{
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(QStringLiteral("DunDun 搜索"));
    setFixedSize(560, 78);

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(12, 10, 12, 14);

    m_barFrame = new QFrame(this);
    m_barFrame->setObjectName(QStringLiteral("quickBar"));
    m_barFrame->setFixedHeight(54);
    m_barFrame->setStyleSheet(QStringLiteral(
        "QFrame#quickBar { background: rgba(30,30,38,245);"
        " border: 1px solid rgba(255,255,255,28); border-radius: 27px; }"
        "QLabel { color: #B9A7FF; font-size: 20px; }"
        "QLineEdit { background: transparent; border: none; color: #F4F2FA;"
        " font-size: 16px; selection-background-color: #7C5CFF; }"
        "QToolButton { border: none; color: #8F8B9C; font-size: 15px; }"
        "QToolButton:hover { color: #FFFFFF; }"));
    auto *shadow = new QGraphicsDropShadowEffect(m_barFrame);
    shadow->setBlurRadius(36);
    shadow->setOffset(0, 10);
    shadow->setColor(QColor(0, 0, 0, 180));
    m_barFrame->setGraphicsEffect(shadow);

    auto *barLayout = new QHBoxLayout(m_barFrame);
    barLayout->setContentsMargins(16, 0, 16, 0);
    barLayout->setSpacing(8);

    m_dragGrip = new QLabel(QStringLiteral("⠿"), m_barFrame);
    m_dragGrip->setFixedWidth(14);
    m_dragGrip->setToolTip(QStringLiteral("拖动搜索框"));
    m_dragGrip->setCursor(Qt::SizeAllCursor);

    auto *icon = new QLabel(QStringLiteral("⌕"), m_barFrame);
    icon->setFixedWidth(22);
    m_contextLabel = new QLabel(m_barFrame);
    m_contextLabel->setObjectName(QStringLiteral("contextBadge"));
    m_contextLabel->setCursor(Qt::PointingHandCursor);
    m_contextLabel->setToolTip(QStringLiteral("当前拖入的聊天窗口"));
    m_contextLabel->hide();
    m_edit = new QLineEdit(m_barFrame);
    m_edit->setPlaceholderText(QStringLiteral("搜索文件 / 图片 / 文件夹…"));
    m_edit->setClearButtonEnabled(true);
    m_count = new QLabel(QStringLiteral("0"), m_barFrame);
    m_count->setStyleSheet(QStringLiteral("color:#777385; font-size:11px;"));

    m_historyButton = new QToolButton(m_barFrame);
    m_historyButton->setObjectName(QStringLiteral("historyButton"));
    m_historyButton->setText(QStringLiteral("◷"));
    m_historyButton->setCursor(Qt::PointingHandCursor);
    m_historyButton->setToolTip(QStringLiteral("最近搜索"));
    m_historyMenu = new QMenu(m_historyButton);
    m_historyButton->setMenu(m_historyMenu);
    m_historyButton->setPopupMode(QToolButton::InstantPopup);

    m_filterButton = new QToolButton(m_barFrame);
    m_filterButton->setObjectName(QStringLiteral("filterButton"));
    m_filterButton->setCursor(Qt::PointingHandCursor);
    m_filterButton->setToolTip(QStringLiteral("按文件类型筛选"));
    m_filterMenu = new QMenu(m_filterButton);
    const QStringList filterNames = {
        QStringLiteral("全部"), QStringLiteral("图片"), QStringLiteral("文档"),
        QStringLiteral("视频"), QStringLiteral("音频"), QStringLiteral("压缩包")
    };
    for (int i = 0; i < filterNames.size(); ++i) {
        QAction *a = m_filterMenu->addAction(filterNames.at(i));
        a->setCheckable(true);
        a->setData(i);
        connect(a, &QAction::triggered, this, [this, i]() { setFilter(i); });
    }
    m_filterButton->setMenu(m_filterMenu);
    m_filterButton->setPopupMode(QToolButton::InstantPopup);

    auto *themeBtn = new QToolButton(m_barFrame);
    themeBtn->setText(QStringLiteral("◐"));
    themeBtn->setCursor(Qt::PointingHandCursor);
    themeBtn->setToolTip(QStringLiteral("搜索框主题"));
    auto *themeMenu = new QMenu(themeBtn);
    QAction *darkAct = themeMenu->addAction(QStringLiteral("深色玻璃"));
    QAction *lightAct = themeMenu->addAction(QStringLiteral("浅色玻璃"));
    QAction *midnightAct = themeMenu->addAction(QStringLiteral("午夜紫"));
    QAction *warmAct = themeMenu->addAction(QStringLiteral("暖棕"));
    connect(darkAct, &QAction::triggered, this, [this]() { setTheme(QStringLiteral("dark")); });
    connect(lightAct, &QAction::triggered, this, [this]() { setTheme(QStringLiteral("light")); });
    connect(midnightAct, &QAction::triggered, this, [this]() { setTheme(QStringLiteral("midnight")); });
    connect(warmAct, &QAction::triggered, this, [this]() { setTheme(QStringLiteral("warm")); });
    themeBtn->setMenu(themeMenu);
    themeBtn->setPopupMode(QToolButton::InstantPopup);

    auto *close = new QToolButton(m_barFrame);
    close->setText(QStringLiteral("✕"));
    close->setCursor(Qt::PointingHandCursor);
    close->setToolTip(QStringLiteral("关闭 (Esc)"));
    connect(close, &QToolButton::clicked, this, &QWidget::close);

    barLayout->addWidget(m_dragGrip);
    barLayout->addWidget(icon);
    barLayout->addWidget(m_contextLabel);
    barLayout->addWidget(m_edit, 1);
    barLayout->addWidget(m_historyButton);
    barLayout->addWidget(m_filterButton);
    barLayout->addWidget(m_count);
    barLayout->addWidget(themeBtn);
    barLayout->addWidget(close);
    outer->addWidget(m_barFrame);

    m_panel = new GlassPanel(this, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    m_panel->setObjectName(QStringLiteral("quickPanel"));
    m_panel->setAttribute(Qt::WA_ShowWithoutActivating);

    auto *panelLayout = new QVBoxLayout(m_panel);
    panelLayout->setContentsMargins(8, 8, 8, 8);

    m_list = new QListWidget(m_panel);
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setMouseTracking(true);
    m_list->setIconSize(QSize(32, 32));
    m_delegate = new ResultDelegate(m_list);
    m_list->setItemDelegate(m_delegate);
    m_list->setStyleSheet(QStringLiteral(
        "QListWidget { background: transparent; border: none; outline: none; }"
        "QScrollBar:vertical { background: transparent; width: 8px; margin: 4px; }"
        "QScrollBar::handle:vertical { background: rgba(255,255,255,45);"
        " border-radius: 4px; min-height: 24px; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"));
    panelLayout->addWidget(m_list);

    m_emptyAction = new QPushButton(QStringLiteral("去索引目录…"), m_panel);
    m_emptyAction->setObjectName(QStringLiteral("emptyAction"));
    m_emptyAction->setFixedHeight(34);
    m_emptyAction->setCursor(Qt::PointingHandCursor);
    m_emptyAction->hide();
    connect(m_emptyAction, &QPushButton::clicked, this, &QuickSearch::openIndexDialog);
    panelLayout->addWidget(m_emptyAction, 0, Qt::AlignHCenter);

    m_debounce = new QTimer(this);
    m_debounce->setSingleShot(true);
    m_debounce->setInterval(160);
    connect(m_debounce, &QTimer::timeout, this, &QuickSearch::refresh);
    connect(m_edit, &QLineEdit::textChanged, this, [this]() { m_debounce->start(); });
    connect(m_edit, &QLineEdit::returnPressed, this, &QuickSearch::openCurrent);
    connect(m_list, &QListWidget::itemDoubleClicked, this, &QuickSearch::onItemActivated);
    connect(m_list, &QListWidget::itemActivated, this, &QuickSearch::onItemActivated);
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_list, &QListWidget::customContextMenuRequested, this, &QuickSearch::showContextMenu);

    m_edit->installEventFilter(this);
    m_list->installEventFilter(this);
    m_list->viewport()->installEventFilter(this);
    m_barFrame->installEventFilter(this);
    m_dragGrip->installEventFilter(this);
    qApp->installEventFilter(this);

    m_theme = QSettings().value(QStringLiteral("quicksearch/theme"), QStringLiteral("dark")).toString();
    m_filter = QSettings().value(QStringLiteral("quicksearch/filter"), 0).toInt();
    m_filter = qBound(0, m_filter, 5);
    m_history = QSettings().value(QStringLiteral("quicksearch/history")).toStringList();
    updateFilterButton();
    rebuildHistoryMenu();
    applyTheme();
    openDatabase();
    refresh();
    positionWindows();
}

QuickSearch::~QuickSearch()
{
    if (m_db) {
        sqlite3_close(m_db);
        m_db = nullptr;
    }
    if (m_panel) {
        delete m_panel;
        m_panel = nullptr;
    }
}

void QuickSearch::reloadTheme()
{
    m_theme = QSettings().value(QStringLiteral("quicksearch/theme"), QStringLiteral("dark")).toString();
    applyTheme();
}

void QuickSearch::setContext(const QString &context)
{
    m_context = context.trimmed();
    if (m_context.isEmpty()) {
        m_contextLabel->hide();
        m_edit->setPlaceholderText(QStringLiteral("搜索文件 / 图片 / 文件夹…"));
    } else {
        m_contextLabel->setText(m_context);
        m_contextLabel->show();
        m_edit->setPlaceholderText(QStringLiteral("在当前聊天中搜索文件…"));
    }
}

QStringList QuickSearch::filterExtensions() const
{
    switch (m_filter) {
    case 1: return {QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("png"),
                    QStringLiteral("gif"), QStringLiteral("bmp"), QStringLiteral("webp"),
                    QStringLiteral("heic"), QStringLiteral("tif"), QStringLiteral("tiff")};
    case 2: return {QStringLiteral("pdf"), QStringLiteral("doc"), QStringLiteral("docx"),
                    QStringLiteral("xls"), QStringLiteral("xlsx"), QStringLiteral("ppt"),
                    QStringLiteral("pptx"), QStringLiteral("txt"), QStringLiteral("md"),
                    QStringLiteral("csv"), QStringLiteral("rtf")};
    case 3: return {QStringLiteral("mp4"), QStringLiteral("mov"), QStringLiteral("mkv"),
                    QStringLiteral("avi"), QStringLiteral("wmv"), QStringLiteral("flv"),
                    QStringLiteral("webm"), QStringLiteral("m4v")};
    case 4: return {QStringLiteral("mp3"), QStringLiteral("wav"), QStringLiteral("flac"),
                    QStringLiteral("m4a"), QStringLiteral("ogg"), QStringLiteral("aac")};
    case 5: return {QStringLiteral("zip"), QStringLiteral("rar"), QStringLiteral("7z"),
                    QStringLiteral("tar"), QStringLiteral("gz"), QStringLiteral("bz2"),
                    QStringLiteral("xz")};
    default: return {};
    }
}

void QuickSearch::setFilter(int filter)
{
    m_filter = qBound(0, filter, 5);
    QSettings().setValue(QStringLiteral("quicksearch/filter"), m_filter);
    updateFilterButton();
    refresh();
}

void QuickSearch::updateFilterButton()
{
    static const QStringList names = {
        QStringLiteral("全部"), QStringLiteral("图片"), QStringLiteral("文档"),
        QStringLiteral("视频"), QStringLiteral("音频"), QStringLiteral("压缩包")
    };
    if (m_filterButton) {
        m_filterButton->setText(names.value(m_filter, names.first()));
    }
    if (m_filterMenu) {
        for (QAction *action : m_filterMenu->actions()) {
            action->setChecked(action->data().toInt() == m_filter);
        }
    }
}

void QuickSearch::recordHistory(const QString &text)
{
    const QString t = text.trimmed();
    if (t.isEmpty()) return;
    m_history.removeAll(t);
    m_history.prepend(t);
    while (m_history.size() > 8) m_history.removeLast();
    QSettings().setValue(QStringLiteral("quicksearch/history"), m_history);
    rebuildHistoryMenu();
}

void QuickSearch::rebuildHistoryMenu()
{
    if (!m_historyMenu) return;
    m_historyMenu->clear();
    if (m_history.isEmpty()) {
        QAction *empty = m_historyMenu->addAction(QStringLiteral("暂无搜索历史"));
        empty->setEnabled(false);
        return;
    }
    for (const QString &term : m_history) {
        QAction *a = m_historyMenu->addAction(term);
        connect(a, &QAction::triggered, this, [this, term]() {
            m_edit->setText(term);
            m_edit->setFocus();
            m_edit->selectAll();
            m_debounce->start();
        });
    }
    m_historyMenu->addSeparator();
    QAction *clear = m_historyMenu->addAction(QStringLiteral("清空历史"));
    connect(clear, &QAction::triggered, this, [this]() {
        m_history.clear();
        QSettings().remove(QStringLiteral("quicksearch/history"));
        rebuildHistoryMenu();
    });
}

void QuickSearch::focusInput()
{
    m_shownAt = QDateTime::currentMSecsSinceEpoch();
    show();
    raise();
    activateWindow();
    m_edit->setFocus(Qt::ShortcutFocusReason);
    m_edit->selectAll();
    if (m_panel) {
        if (!m_edit->text().trimmed().isEmpty() || m_filter != 0) {
            m_panel->show();
            m_panel->raise();
        } else {
            m_panel->hide();
        }
    }
}

QString QuickSearch::databasePath() const
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (dir.isEmpty()) dir = QDir::tempPath();
    QDir().mkpath(dir);
    return QDir(dir).filePath(QStringLiteral("dunscan-cache.db"));
}

bool QuickSearch::openDatabase()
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
    const char *schema =
        "CREATE TABLE IF NOT EXISTS search_files("
        " path TEXT PRIMARY KEY, name TEXT NOT NULL, ext TEXT, size INTEGER NOT NULL,"
        " mtime INTEGER NOT NULL, file_id TEXT, root TEXT, last_seen INTEGER NOT NULL);"
        "CREATE TABLE IF NOT EXISTS chat_tags("
        " path TEXT PRIMARY KEY, chat TEXT NOT NULL, updated_at INTEGER NOT NULL);";
    sqlite3_exec(m_db, schema, nullptr, nullptr, nullptr);
    return true;
}

void QuickSearch::setTheme(const QString &theme)
{
    m_theme = theme;
    QSettings().setValue(QStringLiteral("quicksearch/theme"), theme);
    applyTheme();
}

void QuickSearch::applyTheme()
{
    QString barBg, border, text, sub, accent, count, close;
    QString card, selected, hover, right, scroll;
    QColor cardC, selectedC, hoverC, textC, subC, rightC;

    if (m_theme == QStringLiteral("light")) {
        barBg = QStringLiteral("rgba(250,250,252,255)");
        border = QStringLiteral("rgba(0,0,0,24)");
        text = QStringLiteral("#1E1B26");
        sub = QStringLiteral("#6E6A7A");
        accent = QStringLiteral("#6C4CF0");
        count = QStringLiteral("#8A8596");
        close = QStringLiteral("#7A7585");
        card = QStringLiteral("rgba(255,255,255,255)");
        selected = QStringLiteral("rgba(124,92,255,120)");
        hover = QStringLiteral("rgba(0,0,0,14)");
        right = QStringLiteral("#5E596A");
        scroll = QStringLiteral("rgba(0,0,0,50)");
        cardC = QColor(255, 255, 255, 255);
        selectedC = QColor(124, 92, 255, 120);
        hoverC = QColor(0, 0, 0, 14);
        textC = QColor(text);
        subC = QColor(sub);
        rightC = QColor(right);
    } else if (m_theme == QStringLiteral("midnight")) {
        barBg = QStringLiteral("rgba(16,16,27,250)");
        border = QStringLiteral("rgba(150,130,255,50)");
        text = QStringLiteral("#ECE9FF");
        sub = QStringLiteral("#8F88B8");
        accent = QStringLiteral("#A996FF");
        count = QStringLiteral("#7770A0");
        close = QStringLiteral("#8F88B8");
        card = QStringLiteral("rgba(24,24,39,245)");
        selected = QStringLiteral("rgba(109,78,255,170)");
        hover = QStringLiteral("rgba(255,255,255,18)");
        right = QStringLiteral("#C7C0E8");
        scroll = QStringLiteral("rgba(255,255,255,50)");
        cardC = QColor(24, 24, 39, 245);
        selectedC = QColor(109, 78, 255, 170);
        hoverC = QColor(255, 255, 255, 18);
        textC = QColor(text);
        subC = QColor(sub);
        rightC = QColor(right);
    } else if (m_theme == QStringLiteral("warm")) {
        barBg = QStringLiteral("rgba(44,35,31,248)");
        border = QStringLiteral("rgba(240,183,122,50)");
        text = QStringLiteral("#F7EDE4");
        sub = QStringLiteral("#B9A294");
        accent = QStringLiteral("#F0B77A");
        count = QStringLiteral("#9B8274");
        close = QStringLiteral("#B9A294");
        card = QStringLiteral("rgba(53,42,36,245)");
        selected = QStringLiteral("rgba(201,139,84,160)");
        hover = QStringLiteral("rgba(255,255,255,16)");
        right = QStringLiteral("#E3C7B4");
        scroll = QStringLiteral("rgba(255,255,255,45)");
        cardC = QColor(53, 42, 36, 245);
        selectedC = QColor(201, 139, 84, 160);
        hoverC = QColor(255, 255, 255, 16);
        textC = QColor(text);
        subC = QColor(sub);
        rightC = QColor(right);
    } else {
        m_theme = QStringLiteral("dark");
        barBg = QStringLiteral("rgba(30,30,38,250)");
        border = QStringLiteral("rgba(255,255,255,28)");
        text = QStringLiteral("#F4F2FA");
        sub = QStringLiteral("#9793A6");
        accent = QStringLiteral("#B9A7FF");
        count = QStringLiteral("#777385");
        close = QStringLiteral("#8F8B9C");
        card = QStringLiteral("rgba(28,28,36,242)");
        selected = QStringLiteral("rgba(124,92,255,150)");
        hover = QStringLiteral("rgba(255,255,255,16)");
        right = QStringLiteral("#BDB8CC");
        scroll = QStringLiteral("rgba(255,255,255,45)");
        cardC = QColor(28, 28, 36, 242);
        selectedC = QColor(124, 92, 255, 150);
        hoverC = QColor(255, 255, 255, 16);
        textC = QColor(text);
        subC = QColor(sub);
        rightC = QColor(right);
    }

    m_barFrame->setStyleSheet(QStringLiteral(
        "QFrame#quickBar { background: %1; border: 1px solid %2; border-radius: 27px; }"
        "QFrame#quickBar[focused=\"true\"] { border: 1px solid %3; }"
        "QLabel { color: %3; font-size: 20px; }"
        "QLineEdit { background: transparent; border: none; color: %4;"
        " font-size: 16px; selection-background-color: %3; }"
        "QToolButton { border: none; color: %5; font-size: 15px; }"
        "QToolButton:hover { color: %4; }"
        "QToolButton#filterButton { color: %6; font-size: 11px; padding: 0 4px; }"
        "QToolButton#historyButton { color: %6; font-size: 13px; }"
        "QLabel#contextBadge { color: %3; font-size: 11px; background: %2;"
        " border-radius: 8px; padding: 2px 7px; }")
        .arg(barBg, border, accent, text, close, sub));

    m_dragGrip->setStyleSheet(
        QStringLiteral("color:%1; font-size:16px; font-weight:600;").arg(sub));

    QPalette pal = m_edit->palette();
    pal.setColor(QPalette::PlaceholderText, QColor(sub));
    m_edit->setPalette(pal);
    m_count->setStyleSheet(QStringLiteral("color:%1; font-size:11px;").arg(count));

    QColor panelBorder = QColor(border);
    if (!panelBorder.isValid()) panelBorder = QColor(255, 255, 255, 28);
    if (auto *glass = static_cast<GlassPanel *>(m_panel)) {
        glass->setColors(cardC, panelBorder);
    }

    m_list->setStyleSheet(QStringLiteral(
        "QListWidget { background: transparent; border: none; outline: none; }"
        "QScrollBar:vertical { background: transparent; width: 8px; margin: 4px; }"
        "QScrollBar::handle:vertical { background: %1; border-radius: 4px; min-height: 24px; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }")
        .arg(scroll));
    m_emptyAction->setStyleSheet(QStringLiteral(
        "QPushButton#emptyAction { background: %1; color: %2;"
        " border: 1px solid %3; border-radius: 14px; padding: 0 18px; }"
        "QPushButton#emptyAction:hover { background: %4; }")
        .arg(card, accent, border, hover));

    if (auto *delegate = static_cast<ResultDelegate *>(m_delegate)) {
        delegate->setColors(cardC, selectedC, hoverC, textC, subC, rightC);
    }
    m_list->viewport()->update();
}

void QuickSearch::positionWindows()
{
    if (m_positioned) return;
    QScreen *s = screen();
    if (!s) s = QGuiApplication::primaryScreen();
    if (!s) return;
    const QRect g = s->availableGeometry();
    const QPoint saved = QSettings().value(QStringLiteral("quicksearch/pos")).toPoint();
    QScreen *savedScreen = QGuiApplication::screenAt(saved);
    if (!saved.isNull() && savedScreen) {
        const QRect a = savedScreen->availableGeometry();
        move(qBound(a.left(), saved.x(), a.right() - width()),
             qBound(a.top(), saved.y(), a.bottom() - height()));
    } else {
        move(g.center().x() - width() / 2, g.top() + qMax(60, int(g.height() * 0.16)));
    }
    m_positioned = true;
    positionPanel();
}

void QuickSearch::positionPanel()
{
    if (!m_panel) return;
    m_panel->move(x() + (width() - m_panel->width()) / 2, y() + height() + 8);
}

void QuickSearch::moveEvent(QMoveEvent *event)
{
    QWidget::moveEvent(event);
    positionPanel();
}

void QuickSearch::updatePanelSize()
{
    if (!m_positioned) positionWindows();
    if (m_emptyAction && m_emptyAction->isVisible()) {
        m_panel->setFixedSize(536, 64);
        positionPanel();
        m_panel->show();
        m_panel->raise();
        return;
    }
    int rows = m_list->count();
    if (rows == 0) rows = 1;
    rows = qMin(rows, 3);
    const int h = rows * 48 + 12;
    m_panel->setFixedSize(536, h);
    positionPanel();
    m_panel->show();
    m_panel->raise();
}

void QuickSearch::refresh()
{
    if (!m_db) return;

    m_list->clear();
    const QString raw = m_edit->text().trimmed();
    if (raw.isEmpty() && m_filter == 0) {
        m_count->setText(QStringLiteral("0"));
        if (m_panel) m_panel->hide();
        return;
    }
    QString textQuery;
    QStringList exts = filterExtensions();
    qint64 minSize = 0;
    qint64 maxSize = 0;
    qint64 fromMtime = 0;
    qint64 toMtime = 0;
    QString pathLike;

    const QDateTime now = QDateTime::currentDateTime();
    const QDate today = now.date();
    const QRegularExpression sizeRe(
        QStringLiteral("^(>=|>|<=|<|大于|小于|超过|至少|最多|不到)\\s*(\\d+(?:\\.\\d+)?)\\s*(KB|MB|GB|B|K|M|G)?$"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpression aboveRe(
        QStringLiteral("^(\\d+(?:\\.\\d+)?)\\s*(KB|MB|GB|B|K|M|G)?\\s*(以上|以下)$"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpression monthRe(QStringLiteral("^(\\d{4})-(\\d{2})$"));

    const QStringList tokens = raw.split(QRegularExpression(QStringLiteral("\\s+")),
                                        Qt::SkipEmptyParts);
    for (const QString &token : tokens) {
        const QString t = token.trimmed();
        if (t.isEmpty()) continue;
        bool recognized = false;

        const QString lower = t.toLower();
        if (lower == QStringLiteral("图片") || lower == QStringLiteral("照片")
            || lower == QStringLiteral("image") || lower == QStringLiteral("photo")) {
            if (m_filter == 0) exts = {QStringLiteral("jpg"), QStringLiteral("jpeg"),
                                      QStringLiteral("png"), QStringLiteral("gif"),
                                      QStringLiteral("bmp"), QStringLiteral("webp"),
                                      QStringLiteral("heic"), QStringLiteral("tif"),
                                      QStringLiteral("tiff")};
            recognized = true;
        } else if (lower == QStringLiteral("文档") || lower == QStringLiteral("document")) {
            if (m_filter == 0) exts = {QStringLiteral("pdf"), QStringLiteral("doc"),
                                      QStringLiteral("docx"), QStringLiteral("xls"),
                                      QStringLiteral("xlsx"), QStringLiteral("ppt"),
                                      QStringLiteral("pptx"), QStringLiteral("txt"),
                                      QStringLiteral("md"), QStringLiteral("csv"),
                                      QStringLiteral("rtf")};
            recognized = true;
        } else if (lower == QStringLiteral("视频") || lower == QStringLiteral("video")) {
            if (m_filter == 0) exts = {QStringLiteral("mp4"), QStringLiteral("mov"),
                                      QStringLiteral("mkv"), QStringLiteral("avi"),
                                      QStringLiteral("wmv"), QStringLiteral("flv"),
                                      QStringLiteral("webm"), QStringLiteral("m4v")};
            recognized = true;
        } else if (lower == QStringLiteral("音频") || lower == QStringLiteral("音乐")
                   || lower == QStringLiteral("audio")) {
            if (m_filter == 0) exts = {QStringLiteral("mp3"), QStringLiteral("wav"),
                                      QStringLiteral("flac"), QStringLiteral("m4a"),
                                      QStringLiteral("ogg"), QStringLiteral("aac")};
            recognized = true;
        } else if (lower == QStringLiteral("压缩包") || lower == QStringLiteral("archive")) {
            if (m_filter == 0) exts = {QStringLiteral("zip"), QStringLiteral("rar"),
                                      QStringLiteral("7z"), QStringLiteral("tar"),
                                      QStringLiteral("gz"), QStringLiteral("bz2"),
                                      QStringLiteral("xz")};
            recognized = true;
        } else if (lower == QStringLiteral("微信") || lower == QStringLiteral("wechat")) {
            pathLike = QStringLiteral("%xwechat_files%");
            recognized = true;
        } else if (lower == QStringLiteral("qq")) {
            pathLike = QStringLiteral("%Tencent Files%");
            recognized = true;
        }

        if (!recognized) {
            QRegularExpressionMatch m = sizeRe.match(t);
            QString op;
            QString unit;
            double value = 0;
            if (m.hasMatch()) {
                op = m.captured(1);
                value = m.captured(2).toDouble();
                unit = m.captured(3);
            } else {
                m = aboveRe.match(t);
                if (m.hasMatch()) {
                    value = m.captured(1).toDouble();
                    unit = m.captured(2);
                    op = m.captured(3);
                }
            }
            if (!op.isEmpty()) {
                unit = unit.toUpper();
                qint64 multiplier = 1;
                if (unit.startsWith(QLatin1Char('K'))) multiplier = 1024LL;
                else if (unit.startsWith(QLatin1Char('M'))) multiplier = 1024LL * 1024;
                else if (unit.startsWith(QLatin1Char('G'))) multiplier = 1024LL * 1024 * 1024;
                const qint64 bytes = static_cast<qint64>(value * multiplier);
                if (op == QStringLiteral(">") || op == QStringLiteral(">=")
                    || op == QStringLiteral("大于") || op == QStringLiteral("超过")
                    || op == QStringLiteral("至少") || op == QStringLiteral("以上")) {
                    minSize = bytes;
                } else {
                    maxSize = bytes;
                }
                recognized = true;
            }
        }

        if (!recognized) {
            if (lower == QStringLiteral("今天")) {
                fromMtime = today.startOfDay().toSecsSinceEpoch();
                toMtime = now.toSecsSinceEpoch();
                recognized = true;
            } else if (lower == QStringLiteral("昨天")) {
                const QDate yesterday = today.addDays(-1);
                fromMtime = yesterday.startOfDay().toSecsSinceEpoch();
                toMtime = today.startOfDay().toSecsSinceEpoch();
                recognized = true;
            } else if (lower == QStringLiteral("最近7天")
                       || lower == QStringLiteral("最近一周")) {
                fromMtime = now.addDays(-7).toSecsSinceEpoch();
                toMtime = now.toSecsSinceEpoch();
                recognized = true;
            } else if (lower == QStringLiteral("最近30天")
                       || lower == QStringLiteral("最近一个月")) {
                fromMtime = now.addDays(-30).toSecsSinceEpoch();
                toMtime = now.toSecsSinceEpoch();
                recognized = true;
            } else if (lower == QStringLiteral("本月")) {
                fromMtime = QDate(today.year(), today.month(), 1).startOfDay().toSecsSinceEpoch();
                toMtime = now.toSecsSinceEpoch();
                recognized = true;
            } else if (lower == QStringLiteral("上个月")) {
                const QDate thisMonth(today.year(), today.month(), 1);
                const QDate lastMonth = thisMonth.addMonths(-1);
                fromMtime = lastMonth.startOfDay().toSecsSinceEpoch();
                toMtime = thisMonth.startOfDay().toSecsSinceEpoch();
                recognized = true;
            } else if (lower == QStringLiteral("今年")) {
                fromMtime = QDate(today.year(), 1, 1).startOfDay().toSecsSinceEpoch();
                toMtime = now.toSecsSinceEpoch();
                recognized = true;
            } else {
                const QRegularExpressionMatch month = monthRe.match(t);
                if (month.hasMatch()) {
                    const QDate start(month.captured(1).toInt(), month.captured(2).toInt(), 1);
                    fromMtime = start.startOfDay().toSecsSinceEpoch();
                    toMtime = start.addMonths(1).startOfDay().toSecsSinceEpoch();
                    recognized = true;
                }
            }
        }

        if (!recognized) {
            if (!textQuery.isEmpty()) textQuery += QLatin1Char(' ');
            textQuery += t;
        }
    }

    QString sql = QStringLiteral(
        "SELECT sf.name,sf.size,sf.path,COALESCE(ct.chat,'') "
        "FROM search_files sf LEFT JOIN chat_tags ct ON ct.path=sf.path ");

    QStringList clauses;
    if (!textQuery.isEmpty()) clauses << QStringLiteral("(sf.name LIKE ? OR sf.path LIKE ?)");
    if (!exts.isEmpty()) {
        QStringList marks;
        for (int i = 0; i < exts.size(); ++i) marks << QStringLiteral("?");
        clauses << QStringLiteral("sf.ext IN (%1)").arg(marks.join(QLatin1Char(',')));
    }
    if (minSize > 0) clauses << QStringLiteral("sf.size >= ?");
    if (maxSize > 0) clauses << QStringLiteral("sf.size <= ?");
    if (fromMtime > 0) clauses << QStringLiteral("sf.mtime >= ?");
    if (toMtime > 0) clauses << QStringLiteral("sf.mtime <= ?");
    if (!pathLike.isEmpty()) clauses << QStringLiteral("sf.path LIKE ?");
    if (!clauses.isEmpty()) {
        sql += QStringLiteral("WHERE ") + clauses.join(QStringLiteral(" AND ")) + QLatin1Char(' ');
    }
    sql += QStringLiteral("ORDER BY sf.mtime DESC LIMIT 40");

    sqlite3_stmt *stmt = nullptr;
    if (sqlite3_prepare_v2(m_db, sql.toUtf8().constData(), -1, &stmt, nullptr) != SQLITE_OK) {
        m_count->setText(QStringLiteral("0"));
        updatePanelSize();
        return;
    }
    int bindIndex = 1;
    if (!textQuery.isEmpty()) {
        const QByteArray pat = QStringLiteral("%%1%").arg(textQuery).toUtf8();
        sqlite3_bind_text(stmt, bindIndex++, pat.constData(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, bindIndex++, pat.constData(), -1, SQLITE_TRANSIENT);
    }
    for (const QString &ext : exts) {
        sqlite3_bind_text(stmt, bindIndex++, ext.toUtf8().constData(), -1, SQLITE_TRANSIENT);
    }
    if (minSize > 0) sqlite3_bind_int64(stmt, bindIndex++, minSize);
    if (maxSize > 0) sqlite3_bind_int64(stmt, bindIndex++, maxSize);
    if (fromMtime > 0) sqlite3_bind_int64(stmt, bindIndex++, fromMtime);
    if (toMtime > 0) sqlite3_bind_int64(stmt, bindIndex++, toMtime);
    if (!pathLike.isEmpty()) {
        const QByteArray path = pathLike.toUtf8();
        sqlite3_bind_text(stmt, bindIndex++, path.constData(), -1, SQLITE_TRANSIENT);
    }

    int count = 0;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        const QString name = QString::fromUtf8((const char *)sqlite3_column_text(stmt, 0));
        const qint64 size = sqlite3_column_int64(stmt, 1);
        const QString path = QString::fromUtf8((const char *)sqlite3_column_text(stmt, 2));
        const QString chat = QString::fromUtf8((const char *)sqlite3_column_text(stmt, 3));

        auto *item = new QListWidgetItem(name, m_list);
        item->setData(PathRole, path);
        item->setData(SizeRole, size);
        item->setData(ChatRole, chat);
        item->setIcon(fileIcon(path, QSize(44, 44), this));
        item->setToolTip(path);
        ++count;
    }
    sqlite3_finalize(stmt);

    if (count == 0) {
        if (raw.isEmpty() && m_filter == 0) {
            m_list->hide();
            m_emptyAction->setText(QStringLiteral("还没有索引 · 去索引目录…"));
            m_emptyAction->show();
        } else {
            m_list->show();
            m_emptyAction->hide();
            auto *empty = new QListWidgetItem(
                textQuery.isEmpty() ? QStringLiteral("当前筛选没有文件")
                                    : QStringLiteral("没有匹配的文件"), m_list);
            empty->setFlags(Qt::NoItemFlags);
        }
    } else {
        m_list->show();
        m_emptyAction->hide();
    }

    m_count->setText(QString::number(count));
    updatePanelSize();
    if (m_list->count() > 0 && m_list->currentRow() < 0) {
        m_list->setCurrentRow(0);
    }
}

void QuickSearch::openIndexDialog()
{
    SearchDialog dlg(this);
    dlg.exec();
    refresh();
}

QString QuickSearch::itemPath(const QListWidgetItem *item) const
{
    return item ? item->data(PathRole).toString() : QString();
}

QString QuickSearch::pathAt(const QPoint &pos) const
{
    return itemPath(m_list->itemAt(pos));
}

void QuickSearch::openCurrent()
{
    const QListWidgetItem *item = m_list->currentItem();
    if (item && !itemPath(item).isEmpty()) {
        recordHistory(m_edit->text());
        QDesktopServices::openUrl(QUrl::fromLocalFile(itemPath(item)));
    }
}

void QuickSearch::onItemActivated(QListWidgetItem *item)
{
    if (item && !itemPath(item).isEmpty()) {
        recordHistory(m_edit->text());
        QDesktopServices::openUrl(QUrl::fromLocalFile(itemPath(item)));
    }
}

void QuickSearch::showContextMenu(const QPoint &pos)
{
    QListWidgetItem *item = m_list->itemAt(pos);
    if (!item) return;
    const QString path = itemPath(item);
    if (path.isEmpty()) return;

    QMenu menu(this);
    QAction *openAct = menu.addAction(QStringLiteral("打开"));
    QAction *revealAct = menu.addAction(QStringLiteral("打开所在文件夹"));
    QAction *copyAct = menu.addAction(QStringLiteral("复制路径"));

    static const QStringList textExts = {
        QStringLiteral("txt"), QStringLiteral("md"), QStringLiteral("csv"),
        QStringLiteral("json"), QStringLiteral("log"), QStringLiteral("ini"),
        QStringLiteral("xml"), QStringLiteral("yml"), QStringLiteral("yaml")
    };
    static const QStringList docExts = {
        QStringLiteral("docx"), QStringLiteral("xlsx"), QStringLiteral("pptx")
    };
    const QString suffix = QFileInfo(path).suffix().toLower();
    const bool directText = textExts.contains(suffix);
    const bool officeDoc = docExts.contains(suffix);
    QAction *aiAct = nullptr;
    if (directText || officeDoc) {
        menu.addSeparator();
        aiAct = menu.addAction(officeDoc
            ? QStringLiteral("AI 概括（先本地提取文本）…")
            : QStringLiteral("AI 概括（仅发送选中文本）…"));
    }

    static const QStringList imageExts = {
        QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"),
        QStringLiteral("bmp"), QStringLiteral("webp"), QStringLiteral("gif"),
        QStringLiteral("tif"), QStringLiteral("tiff")
    };
    QAction *ocrAct = nullptr;
    if (imageExts.contains(QFileInfo(path).suffix().toLower())) {
        menu.addSeparator();
        ocrAct = menu.addAction(QStringLiteral("本地 OCR（不上传）…"));
    }

    QAction *chosen = menu.exec(m_list->viewport()->mapToGlobal(pos));
    if (chosen == openAct) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    } else if (chosen == revealAct) {
        QProcess::startDetached(QStringLiteral("explorer.exe"),
                                QStringList() << (QStringLiteral("/select,") + QDir::toNativeSeparators(path)));
    } else if (chosen == copyAct) {
        QApplication::clipboard()->setText(path);
    } else if (ocrAct && chosen == ocrAct) {
        QString script = QDir(QCoreApplication::applicationDirPath())
                             .filePath(QStringLiteral("tools/Ocr-Image.ps1"));
        if (!QFileInfo::exists(script)) {
            script = QDir(QDir::currentPath()).filePath(QStringLiteral("tools/Ocr-Image.ps1"));
        }
        if (!QFileInfo::exists(script)) {
            QMessageBox::warning(this, QStringLiteral("本地 OCR"),
                                 QStringLiteral("找不到 tools/Ocr-Image.ps1。"));
            return;
        }
        const QString powershell = QDir::toNativeSeparators(
            qEnvironmentVariable("SystemRoot")
            + QStringLiteral("/System32/WindowsPowerShell/v1.0/powershell.exe"));
        QApplication::setOverrideCursor(Qt::WaitCursor);
        QProcess process;
        process.setProcessChannelMode(QProcess::SeparateChannels);
        process.start(powershell, {QStringLiteral("-NoProfile"),
                                   QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
                                   QStringLiteral("-File"), script,
                                   QStringLiteral("-Path"), path});
        process.waitForFinished(30000);
        const QString out = QString::fromUtf8(process.readAllStandardOutput());
        const QString err = QString::fromUtf8(process.readAllStandardError());
        QApplication::restoreOverrideCursor();
        if (process.exitCode() != 0) {
            QMessageBox::warning(this, QStringLiteral("本地 OCR"),
                                 err.trimmed().isEmpty()
                                     ? QStringLiteral("OCR 失败。")
                                     : err.trimmed());
            return;
        }
        OcrResultDialog dlg(path, out.trimmed(), this);
        dlg.exec();
    } else if (aiAct && chosen == aiAct) {
        QString text;
        if (directText) {
            QFile file(path);
            if (!file.open(QIODevice::ReadOnly)) {
                QMessageBox::warning(this, QStringLiteral("AI 概括"),
                                     QStringLiteral("无法读取该文件。"));
                return;
            }
            text = QString::fromUtf8(file.read(24000));
        } else {
            QString script = QDir(QCoreApplication::applicationDirPath())
                                 .filePath(QStringLiteral("tools/Extract-Text.ps1"));
            if (!QFileInfo::exists(script)) {
                script = QDir(QDir::currentPath()).filePath(QStringLiteral("tools/Extract-Text.ps1"));
            }
            if (!QFileInfo::exists(script)) {
                QMessageBox::warning(this, QStringLiteral("AI 概括"),
                                     QStringLiteral("找不到 tools/Extract-Text.ps1。"));
                return;
            }
            const QString powershell = QDir::toNativeSeparators(
                qEnvironmentVariable("SystemRoot")
                + QStringLiteral("/System32/WindowsPowerShell/v1.0/powershell.exe"));
            QApplication::setOverrideCursor(Qt::WaitCursor);
            QProcess process;
            process.start(powershell, {QStringLiteral("-NoProfile"),
                                       QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
                                       QStringLiteral("-File"), script,
                                       QStringLiteral("-Path"), path});
            process.waitForFinished(30000);
            text = QString::fromUtf8(process.readAllStandardOutput()).trimmed();
            const QString err = QString::fromUtf8(process.readAllStandardError()).trimmed();
            QApplication::restoreOverrideCursor();
            if (process.exitCode() != 0) {
                QMessageBox::warning(this, QStringLiteral("AI 概括"),
                                     err.isEmpty() ? QStringLiteral("文档文本提取失败。") : err);
                return;
            }
        }
        if (text.trimmed().isEmpty()) {
            QMessageBox::information(this, QStringLiteral("AI 概括"),
                                     QStringLiteral("文件为空或没有可提取的文字。"));
            return;
        }
        AiPreviewDialog dlg(path, text, this);
        dlg.exec();
    }
}

bool QuickSearch::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == this && event->type() == QEvent::WindowActivate) {
        m_hasBeenActive = true;
        return false;
    }

    if ((watched == m_dragGrip || watched == m_barFrame)
        && event->type() == QEvent::MouseButtonPress) {
        auto *me = static_cast<QMouseEvent *>(event);
        if (me->button() == Qt::LeftButton) {
            m_draggingWindow = true;
            m_windowDragOffset = me->globalPosition().toPoint() - frameGeometry().topLeft();
            return true;
        }
    } else if (m_draggingWindow && event->type() == QEvent::MouseMove) {
        auto *me = static_cast<QMouseEvent *>(event);
        move(me->globalPosition().toPoint() - m_windowDragOffset);
        return true;
    } else if (m_draggingWindow && event->type() == QEvent::MouseButtonRelease) {
        m_draggingWindow = false;
        return true;
    }

    if (event->type() == QEvent::MouseButtonPress && m_positioned) {
        auto *widget = qobject_cast<QWidget *>(watched);
        if (widget && widget != this && !isAncestorOf(widget)
            && (!m_panel || !m_panel->isAncestorOf(widget))) {
            const bool inPopup = qobject_cast<QMenu *>(widget)
                || (widget->window() && qobject_cast<QMenu *>(widget->window()));
            if (!inPopup) close();
        }
    }

    if (watched == m_edit) {
        if (event->type() == QEvent::FocusIn || event->type() == QEvent::FocusOut) {
            m_barFrame->setProperty("focused", event->type() == QEvent::FocusIn);
            m_barFrame->style()->unpolish(m_barFrame);
            m_barFrame->style()->polish(m_barFrame);
            return false;
        }
        if (event->type() == QEvent::KeyPress) {
            auto *ke = static_cast<QKeyEvent *>(event);
            if (ke->key() == Qt::Key_Escape) {
                close();
                return true;
            }
            if (ke->key() == Qt::Key_Down && m_list->count() > 0) {
                m_list->setFocus();
                if (m_list->currentRow() < 0) m_list->setCurrentRow(0);
                return true;
            }
        }
    } else if (watched == m_list || watched == m_list->viewport()) {
        if (event->type() == QEvent::KeyPress) {
            auto *ke = static_cast<QKeyEvent *>(event);
            if (ke->key() == Qt::Key_Escape) {
                close();
                return true;
            }
            if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) {
                openCurrent();
                return true;
            }
        } else if (watched == m_list->viewport()) {
            if (event->type() == QEvent::MouseButtonPress) {
                auto *me = static_cast<QMouseEvent *>(event);
                if (me->button() == Qt::LeftButton) {
                    m_dragStart = me->pos();
                    m_dragPath = pathAt(me->pos());
                }
            } else if (event->type() == QEvent::MouseMove) {
                auto *me = static_cast<QMouseEvent *>(event);
                if ((me->buttons() & Qt::LeftButton) && !m_dragPath.isEmpty()
                    && (me->pos() - m_dragStart).manhattanLength() >= QApplication::startDragDistance()) {
                    const QString path = m_dragPath;
                    m_dragPath.clear();
                    startFileDrag(path);
                    return true;
                }
            } else if (event->type() == QEvent::MouseButtonRelease) {
                m_dragPath.clear();
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void QuickSearch::startFileDrag(const QString &path)
{
    if (path.isEmpty() || !QFileInfo::exists(path)) return;
    auto *mime = new QMimeData;
    mime->setUrls({QUrl::fromLocalFile(path)});
    auto *drag = new QDrag(this);
    drag->setMimeData(mime);
    const QPixmap pix = fileIcon(path, QSize(56, 56), this).pixmap(56, 56);
    if (!pix.isNull()) {
        drag->setPixmap(pix);
        drag->setHotSpot(QPoint(28, 28));
    }
    drag->exec(Qt::CopyAction, Qt::CopyAction);
    delete drag;
}

void QuickSearch::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        close();
        return;
    }
    QWidget::keyPressEvent(event);
}

void QuickSearch::closeEvent(QCloseEvent *event)
{
    QSettings().setValue(QStringLiteral("quicksearch/pos"), pos());
    if (m_panel) m_panel->hide();
    QWidget::closeEvent(event);
}
