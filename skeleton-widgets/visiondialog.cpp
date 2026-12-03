#include "visiondialog.h"

#include <QBuffer>
#include <QCheckBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPushButton>
#include <QSettings>
#include <QUrl>
#include <QVBoxLayout>

VisionPreviewDialog::VisionPreviewDialog(const QImage &image, QWidget *parent)
    : QDialog(parent)
    , m_image(image)
{
    setWindowTitle(QStringLiteral("本地识屏 · 发送前确认"));
    setMinimumSize(620, 560);

    auto *preview = new QLabel(this);
    preview->setAlignment(Qt::AlignCenter);
    preview->setPixmap(QPixmap::fromImage(image).scaled(
        560, 300, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    preview->setStyleSheet(QStringLiteral("background:#15141C; border-radius:10px;"));

    auto *warning = new QLabel(
        QStringLiteral("截图只在内存中；仅发送到你本机的 Ollama。"
                       "不会上传 DeepSeek、不会保存截图。"), this);
    warning->setWordWrap(true);
    warning->setStyleSheet(QStringLiteral("color:#B05A00;"));

    m_prompt = new QLineEdit(
        QStringLiteral("请用中文描述这张截图的内容，并指出重要信息。"), this);

    m_confirm = new QCheckBox(
        QStringLiteral("我确认只把这幅截图发送到本机 Ollama"), this);
    m_sendButton = new QPushButton(QStringLiteral("发送到本地 Ollama"), this);
    m_sendButton->setDefault(true);
    m_sendButton->setEnabled(false);
    connect(m_confirm, &QCheckBox::toggled, this, [this](bool on) {
        m_sendButton->setEnabled(on && m_ready);
    });

    auto *cancel = new QPushButton(QStringLiteral("取消"), this);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);

    m_status = new QLabel(this);
    m_status->setWordWrap(true);
    m_status->setStyleSheet(QStringLiteral("color:#55515F;"));
    m_result = new QLabel(this);
    m_result->setWordWrap(true);
    m_result->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_result->setStyleSheet(QStringLiteral("background:#F4F2FA; color:#252230;"
                                           " border-radius:8px; padding:8px;"));
    m_result->hide();

    const bool enabled = QSettings().value(QStringLiteral("vision/enabled"), false).toBool();
    const QString endpoint = QSettings().value(
        QStringLiteral("vision/endpoint"), QStringLiteral("http://127.0.0.1:11434")).toString();
    const QString model = QSettings().value(
        QStringLiteral("vision/model"), QStringLiteral("qwen2.5vl:3b")).toString();
    const QUrl url(endpoint);
    const bool loopback = url.isValid()
        && (url.host() == QStringLiteral("127.0.0.1")
            || url.host() == QStringLiteral("localhost")
            || url.host() == QStringLiteral("::1"));
    if (!enabled) {
        m_status->setText(QStringLiteral("本地视觉未启用：设置 → 本地视觉。"));
    } else if (!loopback) {
        m_status->setText(QStringLiteral("安全限制：识屏只允许本机 loopback 地址。"));
    } else if (model.trimmed().isEmpty()) {
        m_status->setText(QStringLiteral("未配置 Ollama 视觉模型。"));
    } else {
        m_ready = true;
        m_status->setText(QStringLiteral("模型：%1 · 地址：%2").arg(model, endpoint));
    }

    auto *buttons = new QHBoxLayout;
    buttons->addWidget(m_confirm, 1);
    buttons->addStretch(1);
    buttons->addWidget(cancel);
    buttons->addWidget(m_sendButton);

    auto *form = new QFormLayout;
    form->addRow(QStringLiteral("问题"), m_prompt);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(preview);
    layout->addWidget(warning);
    layout->addLayout(form);
    layout->addWidget(m_result);
    layout->addWidget(m_status);
    layout->addLayout(buttons);

    m_network = new QNetworkAccessManager(this);
    m_network->setProxy(QNetworkProxy::NoProxy);
    connect(m_sendButton, &QPushButton::clicked, this, &VisionPreviewDialog::sendRequest);
}

VisionPreviewDialog::~VisionPreviewDialog()
{
    if (m_pending) {
        m_pending->abort();
        m_pending->deleteLater();
        m_pending = nullptr;
    }
}

void VisionPreviewDialog::sendRequest()
{
    if (!m_confirm->isChecked() || !m_ready) return;

    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    m_image.save(&buffer, "PNG");
    if (png.isEmpty()) {
        m_status->setText(QStringLiteral("截图编码失败。"));
        return;
    }

    QJsonObject payload{
        {QStringLiteral("model"),
         QSettings().value(QStringLiteral("vision/model"), QStringLiteral("qwen2.5vl:3b")).toString()},
        {QStringLiteral("prompt"), m_prompt->text().trimmed()},
        {QStringLiteral("images"), QJsonArray{QString::fromLatin1(png.toBase64())}},
        {QStringLiteral("stream"), false}
    };

    QString endpoint = QSettings().value(
        QStringLiteral("vision/endpoint"), QStringLiteral("http://127.0.0.1:11434")).toString();
    while (endpoint.endsWith(QLatin1Char('/'))) endpoint.chop(1);
    if (!endpoint.endsWith(QStringLiteral("/api/generate"))) {
        endpoint += QStringLiteral("/api/generate");
    }

    QNetworkRequest request{QUrl(endpoint)};
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setTransferTimeout(90000);

    m_sendButton->setEnabled(false);
    m_confirm->setEnabled(false);
    m_status->setText(QStringLiteral("正在请求本地视觉模型…"));
    m_pending = m_network->post(request, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    connect(m_pending, &QNetworkReply::finished, this,
            [this]() { onReplyFinished(m_pending); });
}

void VisionPreviewDialog::onReplyFinished(QNetworkReply *reply)
{
    if (!reply) return;
    const QByteArray body = reply->readAll();
    const QJsonObject obj = QJsonDocument::fromJson(body).object();

    if (reply->error() != QNetworkReply::NoError) {
        m_status->setText(QStringLiteral("本地模型请求失败：%1").arg(reply->errorString()));
    } else {
        const QString text = obj.value(QStringLiteral("response")).toString();
        if (text.isEmpty()) {
            m_status->setText(QStringLiteral("模型没有返回文本。"));
        } else {
            m_result->setText(text);
            m_result->show();
            m_status->setText(QStringLiteral("完成。截图未保存。"));
        }
    }

    m_pending = nullptr;
    reply->deleteLater();
    m_confirm->setEnabled(true);
    m_sendButton->setEnabled(m_confirm->isChecked());
}
