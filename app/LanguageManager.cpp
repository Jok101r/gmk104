#include "app/LanguageManager.h"

#include <QSettings>

namespace zuoya::app {

namespace {
constexpr const char* kSettingsKey = "language";
}

const std::vector<LanguageManager::LanguageEntry>& LanguageManager::availableLanguages() {
    static const std::vector<LanguageEntry> kLanguages = {
        {QStringLiteral("en"), QStringLiteral("English")},
        {QStringLiteral("ru"), QStringLiteral("Русский")},
        {QStringLiteral("fr"), QStringLiteral("Français")},
        {QStringLiteral("es"), QStringLiteral("Español")},
        {QStringLiteral("pt"), QStringLiteral("Português")},
        {QStringLiteral("de"), QStringLiteral("Deutsch")},
        {QStringLiteral("zh"), QStringLiteral("中文")},
    };
    return kLanguages;
}

QStringList LanguageManager::availableLanguageCodes() const {
    QStringList codes;
    for (const auto& entry : availableLanguages()) codes << entry.code;
    return codes;
}

QStringList LanguageManager::availableLanguageNames() const {
    QStringList names;
    for (const auto& entry : availableLanguages()) names << entry.displayName;
    return names;
}

LanguageManager::LanguageManager(QGuiApplication* app, QQmlApplicationEngine* engine,
                                  QObject* parent)
    : QObject(parent), app_(app), engine_(engine) {
    const QSettings settings;
    const QString saved = settings.value(kSettingsKey, QStringLiteral("en")).toString();
    setLanguage(saved);
}

void LanguageManager::setLanguage(const QString& code) {
    if (translator_) {
        app_->removeTranslator(translator_.get());
        translator_.reset();
    }

    bool known = false;
    for (const auto& entry : availableLanguages()) {
        if (entry.code == code) {
            known = true;
            break;
        }
    }

    if (known && code != QStringLiteral("en")) {
        auto translator = std::make_unique<QTranslator>();
        const QString qmPath = QStringLiteral(":/translations/zuoya_%1.qm").arg(code);
        if (translator->load(qmPath)) {
            app_->installTranslator(translator.get());
            translator_ = std::move(translator);
            currentLanguage_ = code;
        } else {
            // .qm not found/corrupted — stay on English, don't fail.
            currentLanguage_ = QStringLiteral("en");
        }
    } else {
        currentLanguage_ = QStringLiteral("en");
    }

    QSettings settings;
    settings.setValue(kSettingsKey, currentLanguage_);

    engine_->retranslate();
    emit languageChanged();
}

} // namespace zuoya::app
