#pragma once

#include <QDialog>
#include <QString>

class QPlainTextEdit;

class OcrResultDialog : public QDialog
{
    Q_OBJECT

public:
    explicit OcrResultDialog(const QString &filePath, const QString &text,
                             QWidget *parent = nullptr);

private:
    QPlainTextEdit *m_text = nullptr;
};
