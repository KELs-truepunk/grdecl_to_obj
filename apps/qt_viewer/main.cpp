#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QSurfaceFormat>
#include <QTimer>
#include <QVTKOpenGLNativeWidget.h>

#include "main_window/main_window.hpp"

int main(int argc, char** argv) {
    QSurfaceFormat::setDefaultFormat(QVTKOpenGLNativeWidget::defaultFormat());
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName("GRDECL Viewer");
    QCoreApplication::setApplicationVersion("1.0.0");

    QCommandLineParser parser;
    parser.setApplicationDescription(
        "Просмотр .GRDECL, печатная модель и экспорт STL/OBJ/PLY.");
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption printOption(
        {"p", "print"},
        "Открыть deck на вкладке «Печать» (без запуска сборки).");
    parser.addOption(printOption);
    parser.addPositionalArgument("deck", ".GRDECL для открытия при запуске.",
                                 "[deck]");
    parser.process(app);

    const QStringList positional = parser.positionalArguments();
    const QString startup_deck = positional.isEmpty() ? QString()
                                                      : positional.front();
    const bool print_mode = parser.isSet(printOption);

    //открываем главное окно
    MainWindow window;
    window.show();

    if (!startup_deck.isEmpty()) {
        // Путь из ассоциации файлов обрабатываем после старта event loop,
        // когда VTK-виджет уже получил render window.
        QTimer::singleShot(0, &window,
                           [&window, startup_deck, print_mode]() {
                               window.open_deck_path(startup_deck, print_mode);
                           });
    }

    return app.exec();
}
