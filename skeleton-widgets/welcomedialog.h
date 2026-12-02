#pragma once

#include <QDialog>
#include <QProcess>

class QLabel;
class QProgressBar;
class QPushButton;

class WelcomeDialog : public QDialog
{
    Q_OBJECT

public:
    explicit WelcomeDialog(QWidget *parent = nullptr);
    ~WelcomeDialog() override;

private slots:
    void startIndex();
    void cancelIndex();
    void onIndexOutput();
    void onIndexFinished(int exitCode, QProcess::ExitStatus status);
    void finishNow();

private:
    QString findDunscan() const;
    QString cacheDir() const;
    void setBusy(bool busy);
    void appendStatus(const QString &text);
    void markDone();

    QLabel *m_status = nullptr;
    QProgressBar *m_progress = nullptr;
    QPushButton *m_index = nullptr;
    QPushButton *m_cancel = nullptr;
    QPushButton *m_finish = nullptr;
    QPushButton *m_skip = nullptr;
    QProcess *m_process = nullptr;
    bool m_indexOk = false;
};
