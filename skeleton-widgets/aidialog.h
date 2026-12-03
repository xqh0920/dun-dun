#pragma once

#include <QDialog>
#include <QString>

class QCheckBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QNetworkAccessManager;
class QNetworkReply;

class AiPreviewDialog : public QDialog
{
    Q_OBJECT

public:
    explicit AiPreviewDialog(const QString &filePath, const QString &text,
                             QWidget *parent = nullptr);
    ~AiPreviewDialog() override;

private slots:
    void sendRequest();
    void onReplyFinished(QNetworkReply *reply);

private:
    QString m_filePath;
    QString m_original;
    QPlainTextEdit *m_textEdit = nullptr;
    QPlainTextEdit *m_resultEdit = nullptr;
    QCheckBox *m_confirm = nullptr;
    QPushButton *m_sendButton = nullptr;
    QLabel *m_status = nullptr;
    QNetworkAccessManager *m_network = nullptr;
    QNetworkReply *m_pending = nullptr;
    bool m_ready = false;
};
