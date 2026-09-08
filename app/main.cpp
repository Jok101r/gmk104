#include <QQuickStyle>

#include "app/Application.h"

int main(int argc, char* argv[]) {
    // The default style on macOS ("macOS"/native) always follows the
    // system OS dark/light theme and ignores the QML `palette` — because
    // of this, the in-app theme switcher had no effect on Button/ComboBox/
    // TextField/ItemDelegate (user complaint: "in light theme the
    // dropdown list is dark, buttons aren't visible"). "Basic" is the only
    // built-in QtQuick Controls style that actually respects the palette
    // set on ApplicationWindow (see Main.qml) — it must be set
    // before QGuiApplication is created / QML is loaded.
    QQuickStyle::setStyle("Basic");

    zuoya::app::Application app(argc, argv);
    return app.run();
}
