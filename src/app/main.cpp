#include "BigIndicatorStyle.h"
#include "MainWindow.h"

#include <QApplication>
#include <QDialog>
#include <QSlider>
#include <QToolButton>
#include <QTabWidget>
#include <QTimer>

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Button Designer"));
    QApplication::setOrganizationName(QStringLiteral("ButtonDesigner"));
    // Screenshot runs keep their own settings so they never change the user's.
    if (qEnvironmentVariableIsSet("BD_SCREENSHOT"))
        QApplication::setOrganizationName(QStringLiteral("ButtonDesignerScreenshots"));
    // Larger check boxes and radio buttons, easier to click (native look kept).
    QApplication::setStyle(new BigIndicatorStyle);

    MainWindow w;
    const QStringList args = QApplication::arguments();
    if (args.size() > 1)
        w.openPreset(args.at(1));
    w.show();

    // Developer aid: BD_SCREENSHOT=/path/shot.png saves the window and quits.
    const QString shot = qEnvironmentVariable("BD_SCREENSHOT");
    if (!shot.isEmpty())
        QTimer::singleShot(500, &w, [&w, shot] {
            if (auto* tabs = w.findChild<QTabWidget*>(); tabs && qEnvironmentVariableIsSet("BD_TAB"))
                tabs->setCurrentIndex(qEnvironmentVariableIntValue("BD_TAB"));
            // BD_ONLY_ACTIVE=1 presses "Show Only Active" on every panel.
            if (qEnvironmentVariableIsSet("BD_ONLY_ACTIVE"))
                for (auto* b : w.findChildren<QToolButton*>())
                    if (b->text() == QObject::tr("Show Only Active"))
                        b->click();
            // BD_SCRUB=n moves the preview to frame n.
            if (qEnvironmentVariableIsSet("BD_SCRUB"))
                if (auto* s = w.findChild<QSlider*>(); s)
                    for (auto* sl : w.findChildren<QSlider*>())
                        if (sl->minimum() == 0 && sl->maximum() > 1 && sl->orientation() == Qt::Horizontal)
                            sl->setValue(qEnvironmentVariableIntValue("BD_SCRUB"));
            QTimer::singleShot(400, &w, [&w, shot] {
                QApplication::processEvents();
                const QString dlgName = qEnvironmentVariable("BD_DIALOG");
                if (QDialog* d = dlgName.isEmpty() ? nullptr : w.devDialog(dlgName, qEnvironmentVariable("BD_ARG"))) {
                    d->show();
                    QTimer::singleShot(600, d, [d, shot] {
                        QApplication::processEvents();
                        d->grab().save(shot);
                        QApplication::quit();
                    });
                    return;
                }
                w.grab().save(shot);
                QApplication::quit();
            });
        });
    return QApplication::exec();
}
