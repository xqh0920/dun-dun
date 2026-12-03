#pragma once

#include <QStringList>
#include <QWidget>

struct sqlite3;

class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QLabel;
class QTimer;
class QFrame;
class QToolButton;
class QMenu;
class QPushButton;
class QStyledItemDelegate;

class QuickSearch : public QWidget
{
    Q_OBJECT

public:
    explicit QuickSearch(QWidget *parent = nullptr);
    ~QuickSearch() override;
    void setContext(const QString &context);
    void focusInput();
    void reloadTheme();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void moveEvent(QMoveEvent *event) override;

private slots:
    void refresh();
    void setFilter(int filter);
    void openCurrent();
    void onItemActivated(QListWidgetItem *item);
    void showContextMenu(const QPoint &pos);
    void openIndexDialog();

private:
    QString databasePath() const;
    bool openDatabase();
    QString itemPath(const QListWidgetItem *item) const;
    QString pathAt(const QPoint &pos) const;
    void startFileDrag(const QString &path);
    void positionWindows();
    void positionPanel();
    void updatePanelSize();
    void applyTheme();
    void setTheme(const QString &theme);
    QStringList filterExtensions() const;
    void updateFilterButton();
    void recordHistory(const QString &text);
    void rebuildHistoryMenu();

    sqlite3 *m_db = nullptr;
    QFrame *m_barFrame = nullptr;
    QLabel *m_contextLabel = nullptr;
    QLineEdit *m_edit = nullptr;
    QLabel *m_count = nullptr;
    QToolButton *m_historyButton = nullptr;
    QMenu *m_historyMenu = nullptr;
    QStringList m_history;
    QToolButton *m_filterButton = nullptr;
    QMenu *m_filterMenu = nullptr;
    int m_filter = 0;
    QWidget *m_panel = nullptr;
    QListWidget *m_list = nullptr;
    QPushButton *m_emptyAction = nullptr;
    QStyledItemDelegate *m_delegate = nullptr;
    QTimer *m_debounce = nullptr;
    QString m_theme;
    QString m_context;
    QPoint m_dragStart;
    QString m_dragPath;
    QLabel *m_dragGrip = nullptr;
    bool m_positioned = false;
    bool m_hasBeenActive = false;
    qint64 m_shownAt = 0;
    bool m_draggingWindow = false;
    QPoint m_windowDragOffset;
};
