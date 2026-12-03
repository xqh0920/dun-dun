#pragma once

#include <QImage>
#include <QRect>
#include <QWidget>

class ScreenCaptureOverlay : public QWidget
{
    Q_OBJECT

public:
    explicit ScreenCaptureOverlay(QWidget *parent = nullptr);

signals:
    void captured(const QImage &image);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    QRect selectionRect() const;
    void captureSelection();

    QPoint m_start;
    QPoint m_current;
    bool m_selecting = false;
};
