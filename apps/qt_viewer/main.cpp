#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QFile>
#include <QFont>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QScreen>
#include <QStyle>
#include <QStyleFactory>
#include <QSurfaceFormat>
#include <QTimer>
#include <QVTKOpenGLNativeWidget.h>

#include "main_window/main_window.hpp"

int main(int argc, char** argv) {
    QSurfaceFormat::setDefaultFormat(QVTKOpenGLNativeWidget::defaultFormat());
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName("GRDECL Viewer");
    QCoreApplication::setApplicationVersion("1.0.0");

    // Нейтральная база: QSS одинаково выглядит на Windows и Linux.
    if (QStyle* fusion = QStyleFactory::create("Fusion")) {
        app.setStyle(fusion);
    }

    // Nunito Sans вшит в ресурсы: приложение не зависит от шрифтов системы.
    // Четыре статических начертания нужны, чтобы QSS выбирал вес без
    // синтезирования и без вариативных осей.
    for (const char* path : {":/fonts/NunitoSans-Regular.ttf",
                             ":/fonts/NunitoSans-SemiBold.ttf",
                             ":/fonts/NunitoSans-Bold.ttf",
                             ":/fonts/NunitoSans-ExtraBold.ttf"}) {
        QFontDatabase::addApplicationFont(path);
    }
    QFont app_font("Nunito Sans");
    app_font.setPointSize(10);
    app.setFont(app_font);

    QFile style(":/style.qss");
    if (style.open(QIODevice::ReadOnly)) {
        app.setStyleSheet(QString::fromUtf8(style.readAll()));
    }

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
    // Макет 1600x900 сохраняем, если экран позволяет учесть рамку окна и
    // панель задач; на экране поменьше или при масштабировании — на весь экран.
    const QRect available = QGuiApplication::primaryScreen() != nullptr
        ? QGuiApplication::primaryScreen()->availableGeometry()
        : QRect();
    if (available.width() >= 1616 && available.height() >= 948) {
        window.resize(1600, 900);
        window.move(available.center() - window.rect().center());
        window.show();
    } else {
        window.showMaximized();
    }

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
