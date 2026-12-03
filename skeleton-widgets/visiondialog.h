#pragma once

#include <QDialog>
#include <QImage>

class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QNetworkAccessManager;
class QNetworkReply;

class VisionPreviewDialog : public QDialog
{
    Q_OBJECT

public:
    explicit VisionPreviewDialog(const QImage &image, QWidget *parent = nullptr);
    ~VisionPreviewDialog() override;

private slots:
    void sendRequest();
    void onReplyFinished(QNetworkReply *reply);

private:
    QImage m_image;
    QLineEdit *m_prompt = nullptr;
    QCheckBox *m_confirm = nullptr;
    QPushButton *m_sendButton = nullptr;
    QLabel *m_status = nullptr;
    QLabel *m_result = nullptr;
    QNetworkAccessManager *m_network = nullptr;
    QNetworkReply *m_pending = nullptr;
    bool m_ready = false;
};
