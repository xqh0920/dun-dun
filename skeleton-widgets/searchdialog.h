#pragma once

#include <QDialog>
#include <QPoint>
#include <QProcess>

struct sqlite3;

class QLineEdit;
class QComboBox;
class QCheckBox;
class QPushButton;
class QTableWidget;
class QListWidget;
class QStackedWidget;
class QTreeWidget;
class QTreeWidgetItem;
class QLabel;
class QTimer;

class SearchDialog : public QDialog
{
    Q_OBJECT

public:
    explicit SearchDialog(QWidget *parent = nullptr, const QString &context = QString());
    ~SearchDialog() override;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void indexDirectory();
    void indexHome();
    void cancelIndex();
    void markChat();
    void copyPaths();
    void doSearch();
    void onTreeSelectionChanged();
    void populateTreeItem(QTreeWidgetItem *item);
    void openSelected();
    void revealSelected();
    void onIndexFinished(int exitCode, QProcess::ExitStatus status);

private:
    QString findDunscan() const;
    QString databasePath() const;
    void startIndex(const QStringList &paths);
    bool openDatabase();
    void refresh(const QString &query);
    void reloadRoots();
    void reloadChatTags();
    void updateSelectionButtons();
    QString selectedPath() const;
    QStringList selectedPaths() const;
    QString pathAtTable(const QPoint &pos) const;
    QString pathAtGrid(const QPoint &pos) const;
    void startFileDrag(const QStringList &paths);
    void showItemMenu(QWidget *view, const QPoint &pos);
    static QString formatBytes(qint64 bytes);

    sqlite3 *m_db = nullptr;
    QLineEdit *m_query = nullptr;
    QComboBox *m_type = nullptr;
    QCheckBox *m_onlyReal = nullptr;
    QPushButton *m_search = nullptr;
    QPushButton *m_index = nullptr;
    QPushButton *m_indexHome = nullptr;
    QPushButton *m_cancelIndex = nullptr;
    QPushButton *m_open = nullptr;
    QPushButton *m_reveal = nullptr;
    QPushButton *m_tagChat = nullptr;
    QPushButton *m_copyPaths = nullptr;
    QComboBox *m_chatFilter = nullptr;
    QTableWidget *m_table = nullptr;
    QListWidget *m_grid = nullptr;
    QStackedWidget *m_stack = nullptr;
    QTreeWidget *m_tree = nullptr;
    QComboBox *m_viewMode = nullptr;
    QComboBox *m_recent = nullptr;
    QString m_scopePath;
    QLabel *m_summary = nullptr;
    QTimer *m_debounce = nullptr;
    QProcess *m_indexProc = nullptr;
    QStringList m_paths;
    QString m_context;
    QPoint m_dragStart;
    QStringList m_dragPaths;
};
