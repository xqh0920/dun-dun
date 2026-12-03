#include "ocrresultdialog.h"

#include <QApplication>
#include <QClipboard>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

OcrResultDialog::OcrResultDialog(const QString &filePath, const QString &text,
                                 QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("本地 OCR · %1").arg(QFileInfo(filePath).fileName()));
    setMinimumSize(640, 520);

    auto *hint = new QLabel(
        QStringLiteral("Windows 本地 OCR，未上传网络。识别结果可能不准确，请自行核对。"), this);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color:#777385;"));

    m_text = new QPlainTextEdit(this);
    m_text->setPlainText(text);
    m_text->setReadOnly(true);
    m_text->setLineWrapMode(QPlainTextEdit::WidgetWidth);

    auto *copy = new QPushButton(QStringLiteral("复制文字"), this);
    connect(copy, &QPushButton::clicked, this, [this]() {
        QApplication::clipboard()->setText(m_text->toPlainText());
    });
    auto *close = new QPushButton(QStringLiteral("关闭"), this);
    connect(close, &QPushButton::clicked, this, &QDialog::accept);

    auto *buttons = new QHBoxLayout;
    buttons->addStretch(1);
    buttons->addWidget(copy);
    buttons->addWidget(close);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(hint);
    layout->addWidget(m_text, 1);
    layout->addLayout(buttons);
}
