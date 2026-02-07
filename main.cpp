#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QSurfaceFormat>
#include <QDebug>
#include "cpp/MujocoDirectRender.h"

int main(int argc, char *argv[])
{
    // 1. 强制使用桌面原生 OpenGL，禁用 ANGLE 转换层
    qputenv("QT_OPENGL", "desktop");
    QCoreApplication::setAttribute(Qt::AA_UseDesktopOpenGL);
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);

    // 2. 配置兼容性最好的 OpenGL 格式
    QSurfaceFormat format;
    format.setVersion(4, 6); // MuJoCo 3.x 在 3.0+ 兼容模式下运行最稳
    format.setProfile(QSurfaceFormat::CompatibilityProfile);
    format.setDepthBufferSize(24);
    format.setStencilBufferSize(8);
    format.setSamples(4);
    QSurfaceFormat::setDefaultFormat(format);

    QCoreApplication::setOrganizationName("Some organization");

    QGuiApplication app(argc, argv);

    qmlRegisterType<MujocoDirectRender>("MujocoApp", 1, 0, "MujocoViewport");

    QQmlApplicationEngine engine;
    const QUrl url(QStringLiteral("qrc:/main.qml"));

    QObject::connect(&engine, &QQmlApplicationEngine::objectCreated,
        &app, [url](QObject *obj, const QUrl &objUrl) {
            if (!obj && url == objUrl)
                QCoreApplication::exit(-1);
        }, Qt::QueuedConnection);

    engine.load(url);

    return app.exec();
}
