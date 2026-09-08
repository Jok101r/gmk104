#pragma once

#include <QObject>

namespace zuoya::app {

// ---------------------------------------------------------------------------
// ThemeManager — switches between the light/dark theme (spec, section 13; at
// the user's request). Theme.qml already supported both palettes from the
// start via the `dark` property (a placeholder since Phase 5), but nothing
// ever changed it — this class simply exposes the choice in Settings and
// persists it via QSettings, following the pattern of LanguageManager (see
// its comment).
//
// Unlike language, switching the theme doesn't need anything like engine_::
// retranslate() — Theme.qml itself reactively recomputes all colors via
// `dark ? X : Y`, and `dark` here simply reflects (READ/WRITE) the current choice.
// ---------------------------------------------------------------------------
class ThemeManager final : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool dark READ dark WRITE setDark NOTIFY darkChanged)

public:
    explicit ThemeManager(QObject* parent = nullptr);

    [[nodiscard]] bool dark() const { return dark_; }

public slots:
    void setDark(bool dark);

signals:
    void darkChanged();

private:
    bool dark_ = true;
};

} // namespace zuoya::app
