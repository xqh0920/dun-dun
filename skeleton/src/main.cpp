#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("DunDun"));
    QGuiApplication::setOrganizationName(QStringLiteral("DunDun"));
    QGuiApplication::setQuitOnLastWindowClosed(false);

    QQmlApplicationEngine engine;
    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() { QCoreApplication::exit(1); },
        Qt::QueuedConnection);

    engine.loadFromModule("DunDun", "Main");
    if (engine.rootObjects().isEmpty()) {
        return 1;
    }

    if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst())) {
        // 无边框、置顶、不占任务栏；逐像素透明在 QML 里设置 color: "transparent"。
        window->setFlags(Qt::FramelessWindowHint
                         | Qt::WindowStaysOnTopHint
                         | Qt::Tool
                         | Qt::NoDropShadowWindowHint);
        window->setColor(Qt::transparent);
    }

    return app.exec();
}
