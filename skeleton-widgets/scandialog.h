#pragma once

#include <QDialog>
#include <QProcess>
#include <QStringList>
#include <QVector>

class QLineEdit;
class QSpinBox;
class QPushButton;
class QProgressBar;
class QLabel;
class QTableWidget;
class QTextEdit;

class ScanDialog : public QDialog
{
    Q_OBJECT

public:
    explicit ScanDialog(QWidget *parent = nullptr);

private slots:
    void browse();
    void startScan();
    void cancelScan();
    void onReadyRead();
    void onFinished(int exitCode, QProcess::ExitStatus status);
    void openCsv();
    void quarantineDuplicates();

private:
    QString findDunscan() const;
    void appendLog(const QString &text);
    void loadCsv(const QString &path);
    void setBusy(bool busy);

    QLineEdit *m_path = nullptr;
    QSpinBox *m_minSize = nullptr;
    QPushButton *m_browse = nullptr;
    QPushButton *m_start = nullptr;
    QPushButton *m_cancel = nullptr;
    QPushButton *m_openCsv = nullptr;
    QPushButton *m_quarantine = nullptr;
    QProgressBar *m_progress = nullptr;
    QLabel *m_summary = nullptr;
    QTableWidget *m_table = nullptr;
    QTextEdit *m_log = nullptr;
    QProcess *m_process = nullptr;
    QString m_csvPath;
    QVector<QStringList> m_groupPaths;
    QVector<qint64> m_groupSizes;
};
