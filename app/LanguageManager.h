#pragma once

#include <memory>
#include <vector>

#include <QGuiApplication>
#include <QObject>
#include <QQmlApplicationEngine>
#include <QString>
#include <QStringList>
#include <QTranslator>

namespace zuoya::app {

// ---------------------------------------------------------------------------
// LanguageManager (Phase 13 — UI language switching, spec section 13,
// requested by the user; initially EN/RU, later expanded to
// EN/RU/FR/ES/PT/DE/ZH).
//
// English is the source language (all qsTr() in QML/C++ are already in
// English, working out of the box without QTranslator). Other languages go
// through .qm files compiled from resources/translations/zuoya_<code>.ts
// (see the comment there about regenerating via lupdate/lrelease when new
// strings are added).
//
// Switching is "live" — without restarting the app: QQmlApplicationEngine
// ::retranslate() re-evaluates all qsTr() bindings in the already-loaded
// QML tree. The language choice is persisted via QSettings and restored
// on the next launch.
// ---------------------------------------------------------------------------
class LanguageManager final : public QObject {
    Q_OBJECT

    Q_PROPERTY(QString currentLanguage READ currentLanguage NOTIFY languageChanged)

public:
    struct LanguageEntry {
        QString code;        // "en", "ru", "fr", "es", "pt", "de", "zh"
        QString displayName; // "English", "Русский", ...
    };

    LanguageManager(QGuiApplication* app, QQmlApplicationEngine* engine, QObject* parent = nullptr);

    [[nodiscard]] QString currentLanguage() const { return currentLanguage_; }

    // List of supported languages — for display in QML (the dropdown
    // list on SettingsPage).
    [[nodiscard]] static const std::vector<LanguageEntry>& availableLanguages();
    Q_INVOKABLE QStringList availableLanguageCodes() const;
    Q_INVOKABLE QStringList availableLanguageNames() const;

public slots:
    // code: one of availableLanguageCodes() — "en" doesn't require a .qm
    // (the source language), the others are loaded from resources.
    void setLanguage(const QString& code);

signals:
    void languageChanged();

private:
    QGuiApplication* app_;
    QQmlApplicationEngine* engine_;
    QString currentLanguage_ = QStringLiteral("en");
    std::unique_ptr<QTranslator> translator_;
};

} // namespace zuoya::app
