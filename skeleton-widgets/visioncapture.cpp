#include "visioncapture.h"

#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>

ScreenCaptureOverlay::ScreenCaptureOverlay(QWidget *parent)
    : QWidget(parent)
{
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_DeleteOnClose);
    setCursor(Qt::CrossCursor);
    setFocusPolicy(Qt::StrongFocus);

    QRect virtualRect;
    for (QScreen *screen : QGuiApplication::screens()) {
        virtualRect = virtualRect.united(screen->geometry());
    }
    if (virtualRect.isEmpty()) virtualRect = QRect(0, 0, 1280, 720);
    setGeometry(virtualRect);
    show();
    raise();
    activateWindow();
    setFocus();
}

QRect ScreenCaptureOverlay::selectionRect() const
{
    return QRect(m_start, m_current).normalized();
}

void ScreenCaptureOverlay::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), QColor(0, 0, 0, 120));

    const QRect sel = selectionRect();
    if (!sel.isEmpty()) {
        p.setCompositionMode(QPainter::CompositionMode_Clear);
        p.fillRect(sel, Qt::transparent);
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        p.setPen(QPen(QColor(139, 124, 255), 2));
        p.setBrush(Qt::NoBrush);
        p.drawRect(sel.adjusted(1, 1, -1, -1));

        QFont f(QStringLiteral("Microsoft YaHei"));
        f.setPixelSize(12);
        p.setFont(f);
        p.setPen(Qt::white);
        p.drawText(sel.adjusted(6, 6, -6, -6), Qt::AlignLeft | Qt::AlignTop,
                   QStringLiteral("%1 × %2").arg(sel.width()).arg(sel.height()));
    }

    QFont f(QStringLiteral("Microsoft YaHei"));
    f.setPixelSize(14);
    p.setFont(f);
    p.setPen(Qt::white);
    p.drawText(QRect(20, 20, width() - 40, 30), Qt::AlignLeft | Qt::AlignTop,
               QStringLiteral("拖动框选要识别的区域 · Esc 取消"));
}

void ScreenCaptureOverlay::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_selecting = true;
        m_start = event->position().toPoint();
        m_current = m_start;
        update();
    }
}

void ScreenCaptureOverlay::mouseMoveEvent(QMouseEvent *event)
{
    if (m_selecting) {
        m_current = event->position().toPoint();
        update();
    }
}

void ScreenCaptureOverlay::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && m_selecting) {
        m_selecting = false;
        m_current = event->position().toPoint();
        if (selectionRect().width() >= 12 && selectionRect().height() >= 12) {
            captureSelection();
        } else {
            close();
        }
    }
}

void ScreenCaptureOverlay::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        close();
        return;
    }
    QWidget::keyPressEvent(event);
}

void ScreenCaptureOverlay::captureSelection()
{
    const QRect selected = selectionRect().translated(geometry().topLeft())
                               .intersected(geometry());
    QScreen *screen = QGuiApplication::screenAt(selected.center());
    if (!screen) {
        close();
        return;
    }
    const QRect sg = screen->geometry();
    const QRect local = selected.intersected(sg);
    if (local.width() < 2 || local.height() < 2) {
        close();
        return;
    }
    const QImage image = screen->grabWindow(0,
        local.left() - sg.left(), local.top() - sg.top(),
        local.width(), local.height()).toImage();
    close();
    if (!image.isNull()) emit captured(image);
}
