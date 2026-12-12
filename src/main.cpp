#include "ui/MainWindow.h"

#include <QApplication>
#include <QSurfaceFormat>

int main(int argc, char* argv[])
{
    // OpenGL 3.3 Core для 3D-вида, сглаживание 4x
    QSurfaceFormat fmt;
    fmt.setVersion(3, 3);
    fmt.setProfile(QSurfaceFormat::CoreProfile);
    fmt.setDepthBufferSize(24);
    fmt.setSamples(4);
    QSurfaceFormat::setDefaultFormat(fmt);

    QApplication app(argc, argv);
    QApplication::setOrganizationName("FurniCAD");
    QApplication::setApplicationName("FurniCAD");
    QApplication::setApplicationVersion("0.1.0");

    MainWindow w;
    if (app.arguments().contains("--example")) w.loadExample();
    w.show();
    return app.exec();
}
