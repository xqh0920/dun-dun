#pragma once

#include <QDialog>
#include <QProcess>

class QLineEdit;
class QSpinBox;
class QPushButton;
class QProgressBar;
class QLabel;
class QTableWidget;
class QTextEdit;

class SpaceDialog : public QDialog
{
    Q_OBJECT

public:
    explicit SpaceDialog(QWidget *parent = nullptr);

private slots:
    void browse();
    void startScan();
    void cancelScan();
    void onReadyRead();
    void onFinished(int exitCode, QProcess::ExitStatus status);
    void openCsv();

private:
    QString findDunscan() const;
    void setBusy(bool busy);
    void appendLog(const QString &text);
    void loadCsv(const QString &path);

    QLineEdit *m_path = nullptr;
    QSpinBox *m_top = nullptr;
    QPushButton *m_browse = nullptr;
    QPushButton *m_start = nullptr;
    QPushButton *m_cancel = nullptr;
    QPushButton *m_openCsv = nullptr;
    QProgressBar *m_progress = nullptr;
    QLabel *m_summary = nullptr;
    QTableWidget *m_table = nullptr;
    QTextEdit *m_log = nullptr;
    QProcess *m_process = nullptr;
    QString m_csvPath;
};
