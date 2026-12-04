//QT
#include <QApplication>
#include <QFile>
#include <QTextStream>
#include <QSettings>
#include <QString>

#include "qt_window.hpp"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QLocale::setDefault(QLocale::English);
    std::setlocale(LC_ALL, "en_US.UTF-8");

    QFile file("Ubuntu.qss");
    file.open(QFile::ReadOnly);
    QString styleSheet = QLatin1String(file.readAll());

    app.setStyleSheet(styleSheet);
    QSettings settings("RPTU", "KeplerPlusPlus");
    const auto systemLanguage = QLocale::system().language() == QLocale::German ? "de" : "en";
    QTWindow window;
    window.setGerman(settings.value("language", systemLanguage).toString() == "de");
    QObject::connect(&window, &QTWindow::languageChanged, &app, [&settings](bool german) {
        settings.setValue("language", german ? "de" : "en");
    });

    window.show();
    return app.exec();
}
