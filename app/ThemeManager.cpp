#include "app/ThemeManager.h"

#include <QSettings>

namespace zuoya::app {

namespace {
constexpr const char* kSettingsKey = "darkTheme";
}

ThemeManager::ThemeManager(QObject* parent) : QObject(parent) {
    const QSettings settings;
    dark_ = settings.value(kSettingsKey, true).toBool();
}

void ThemeManager::setDark(bool dark) {
    if (dark_ == dark) return;
    dark_ = dark;

    QSettings settings;
    settings.setValue(kSettingsKey, dark_);

    emit darkChanged();
}

} // namespace zuoya::app
