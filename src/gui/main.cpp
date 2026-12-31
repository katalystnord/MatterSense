#include "core/ApplicationInfo.h"
#include "gui/Look.h"
#include "gui/MainWindow.h"

#include <QApplication>
#include <QSurfaceFormat>
#include <QVTKOpenGLNativeWidget.h>

#include <cstdio>
#include <cstring>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

int main(int argc, char *argv[])
{
#ifdef Q_OS_WIN
    // A window's program has no console of its own on Windows: what it
    // prints goes to the one it was started from, unless sent elsewhere.
    if (!GetStdHandle(STD_OUTPUT_HANDLE) && AttachConsole(ATTACH_PARENT_PROCESS))
        std::freopen("CONOUT$", "w", stdout);
#endif
    // Answered before any window system is touched, so a package or a
    // script can ask on a machine with no display.
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--version")) {
            std::printf("%s %s (build %s)\n", qPrintable(ms::core::applicationName()),
                        qPrintable(ms::core::applicationVersion()),
                        qPrintable(ms::core::applicationBuild()));
            return 0;
        }
        if (!std::strcmp(argv[i], "--help") || !std::strcmp(argv[i], "-h")) {
            std::printf("%s - %s\n\nUsage: MatterSense [--version]\n\nThe window guides every step. "
                        "For analysis without a window, use ms-analyze.\n",
                        qPrintable(ms::core::applicationName()),
                        qPrintable(ms::core::applicationSubtitle()));
            return 0;
        }
    }

    // Must precede QApplication: QVTKOpenGLNativeWidget needs its own default
    // surface format to get a usable OpenGL context.
    QSurfaceFormat::setDefaultFormat(QVTKOpenGLNativeWidget::defaultFormat());

    QApplication app(argc, argv);
    QApplication::setApplicationName(ms::core::applicationName());
    QApplication::setOrganizationName(QStringLiteral("Katalyst Nord"));
    QApplication::setApplicationVersion(ms::core::applicationVersion());
    QApplication::setDesktopFileName(QStringLiteral("mattersense"));
    ms::gui::applyLook(app);

    ms::gui::MainWindow window;
    window.show();
    return app.exec();
}
