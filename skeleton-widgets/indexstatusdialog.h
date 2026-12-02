#pragma once

#include <QDialog>
#include <QProcess>

struct sqlite3;

class QLabel;
class QTableWidget;
class QProgressBar;
class QTextEdit;
class QPushButton;
class QCloseEvent;

class IndexStatusDialog : public QDialog
{
    Q_OBJECT

public:
    explicit IndexStatusDialog(QWidget *parent = nullptr);
    ~IndexStatusDialog() override;

private slots:
    void refresh();
    void openFolder();
    void removeSelectedRoot();
    void cleanupMissingRoots();
    void rebuildSelectedRoots();
    void onRebuildFinished(int exitCode, QProcess::ExitStatus status);
    void onRebuildOutput();

private:
    QString databasePath() const;
    QString formatBytes(qint64 bytes) const;
    bool removeRoots(const QStringList &roots);
    QString findDunscan() const;
    void appendLog(const QString &text);
    void setBusy(bool busy);
    void closeEvent(QCloseEvent *event) override;

    sqlite3 *m_db = nullptr;
    QLabel *m_path = nullptr;
    QLabel *m_fileInfo = nullptr;
    QLabel *m_summary = nullptr;
    QLabel *m_last = nullptr;
    QTableWidget *m_roots = nullptr;
    QPushButton *m_removeButton = nullptr;
    QPushButton *m_cleanButton = nullptr;
    QPushButton *m_rebuildButton = nullptr;
    QProgressBar *m_progress = nullptr;
    QTextEdit *m_log = nullptr;
    QProcess *m_process = nullptr;
};
