import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// ---------------------------------------------------------------------------
// KeyMappingPage (Phase 6, spec section 15/16).
//
// Select a key in the diagram -> a list of confirmed codes, grouped by
// category -> clicking a code applies it immediately (like usevia.app).
// The write goes to the device's volatile memory (see KeymapViewModel) —
// saving to non-volatile memory is deliberately out of scope here, until
// the id_custom_save protocol is confirmed separately.
//
// Layout — per user request: keyboard full-width at the top (like on
// Dashboard), code assignment palette below it rather than to the side.
// ---------------------------------------------------------------------------
Item {
    id: root

    required property var theme
    required property var deviceViewModel
    required property var layoutModel
    required property var keymapViewModel

    onVisibleChanged: {
        if (visible && deviceViewModel.isReady && !keymapViewModel.loading) {
            keymapViewModel.reload()
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: theme.spacingLarge
        spacing: theme.spacingLarge

        RowLayout {
            spacing: theme.spacingSmall

            Text {
                text: qsTr("Key Mapping")
                color: theme.textPrimary
                font.pixelSize: theme.fontSizeLarge
                font.bold: true
            }
            Item { Layout.fillWidth: true }
            Text {
                visible: root.keymapViewModel.loading
                text: qsTr("Working…")
                color: theme.textSecondary
                font.pixelSize: theme.fontSizeSmall
            }
        }

        RowLayout {
            spacing: theme.spacingSmall
            Text {
                text: qsTr("Layer:")
                color: theme.textSecondary
                font.pixelSize: theme.fontSizeBase
            }
            Repeater {
                model: root.keymapViewModel.layerCount
                delegate: ConfiguratorButton {
                    required property int index
                    text: qsTr("Layer %1").arg(index)
                    highlighted: root.keymapViewModel.currentLayer === index
                    enabled: root.deviceViewModel.isReady && !root.keymapViewModel.loading
                    onClicked: root.keymapViewModel.setCurrentLayer(index)
                }
            }
        }

        Text {
            text: root.keymapViewModel.statusMessage
            color: theme.textSecondary
            font.pixelSize: theme.fontSizeSmall
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        // --- Keyboard — full width, like on Dashboard ------------------------
        Rectangle {
            id: keyboardCard
            Layout.fillWidth: true
            Layout.preferredHeight: keyboardView.implicitHeight + theme.spacingLarge * 2
            radius: theme.radiusMedium
            color: theme.surface
            border.color: theme.border
            clip: true

            Flickable {
                id: keyboardFlick
                anchors.fill: parent
                anchors.margins: theme.spacingLarge
                contentWidth: Math.max(width, keyboardView.implicitWidth)
                contentHeight: keyboardView.implicitHeight
                clip: true
                interactive: keyboardView.implicitWidth > width

                // The card's height now fits the keyboard exactly (like on
                // Dashboard) — scrolling is only needed horizontally, for
                // a very narrow window.
                ScrollBar.horizontal: ScrollBar { policy: ScrollBar.AsNeeded }

                VirtualKeyboard {
                    id: keyboardView
                    // Center horizontally when the keyboard ALREADY fits
                    // the width (x=0 otherwise — in that case the
                    // scrollbar should reveal it from the start, not from
                    // an arbitrarily shifted position).
                    x: Math.max(0, (keyboardFlick.width - implicitWidth) / 2)
                    theme: root.theme
                    layoutModel: root.layoutModel
                    showBindings: true
                    unitSize: Math.max(20, Math.min(48,
                        (keyboardFlick.width - (totalUnitsX - 1) * keyGap) / totalUnitsX))
                }
            }
        }

        // --- Assignment — at the bottom, full width -----------------------------
        // Left — what's currently selected/pressed, right — the list of
        // codes that can be assigned (per user request, see the annotated
        // screenshot).
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: theme.spacingMedium

            // --- Left column: selected key -------------------------
            // Already reduced from 300 to 220 — at 300 the code list on
            // the right had almost no room left (user complaint: "nothing
            // fits, I can't press the button").
            ColumnLayout {
                Layout.preferredWidth: 220
                Layout.maximumWidth: 220
                Layout.fillHeight: true
                spacing: theme.spacingMedium

                Rectangle {
                    Layout.fillWidth: true
                    // Height fits the content, rather than a fixed 90 —
                    // otherwise the unconfirmed-offset warning gets clipped
                    // on longer translations (see the user complaint).
                    Layout.preferredHeight: selectedKeyColumn.implicitHeight + theme.spacingMedium * 2
                    radius: theme.radiusMedium
                    color: theme.surface
                    border.color: theme.border

                    ColumnLayout {
                        id: selectedKeyColumn
                        anchors.fill: parent
                        anchors.margins: theme.spacingMedium
                        spacing: 2

                        Text {
                            text: root.keymapViewModel.selectedKeyCount > 0
                                ? root.keymapViewModel.selectedKeyLabel
                                : qsTr("No key selected")
                            color: theme.textPrimary
                            font.pixelSize: theme.fontSizeMedium
                            font.bold: true
                        }
                        Text {
                            visible: root.keymapViewModel.selectedKeyCount === 1
                            text: qsTr("Current: %1").arg(root.keymapViewModel.selectedKeyBinding)
                            color: theme.textSecondary
                            font.pixelSize: theme.fontSizeSmall
                        }
                        Text {
                            visible: root.keymapViewModel.selectedKeyCount > 0 &&
                                     !root.keymapViewModel.selectedKeyAssignable
                            text: qsTr("This key's protocol offset is not confirmed yet — cannot reassign")
                            color: theme.warning
                            font.pixelSize: theme.fontSizeSmall
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }
                }

                Text {
                    text: qsTr("Click a code to assign it")
                    color: theme.textSecondary
                    font.pixelSize: theme.fontSizeSmall
                    visible: root.keymapViewModel.selectedKeyAssignable
                }

                // Live filter over the code catalog — per user request
                // ("search... so it works like autocomplete"), narrows the
                // list on the right with every keystroke.
                TextField {
                    id: codeSearchField
                    Layout.fillWidth: true
                    visible: root.keymapViewModel.selectedKeyAssignable
                    placeholderText: qsTr("Search codes…")
                }

                Item { Layout.fillHeight: true }
            }

            // --- Right column: code list for assignment ---------------
            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumWidth: 260
                visible: root.keymapViewModel.selectedKeyAssignable
                enabled: root.deviceViewModel.isReady && root.keymapViewModel.layerLoaded
                         && !root.keymapViewModel.loading
                clip: true
                spacing: theme.spacingSmall
                model: {
                    const query = codeSearchField.text.trim().toLowerCase()
                    const catalog = root.keymapViewModel.keycodeCatalog()
                    if (query.length === 0) return catalog
                    return catalog.filter((item) =>
                        item.label.toLowerCase().includes(query) ||
                        item.name.toLowerCase().includes(query))
                }

                section.property: "categoryName"
                section.criteria: ViewSection.FullString
                section.delegate: Text {
                    required property string section
                    text: section
                    color: theme.textSecondary
                    font.pixelSize: theme.fontSizeSmall
                    font.bold: true
                    topPadding: theme.spacingMedium
                    bottomPadding: 2
                }

                delegate: ItemDelegate {
                    id: codeDelegate
                    required property var modelData
                    width: ListView.view.width
                    height: 32

                    background: Rectangle {
                        radius: theme.radiusSmall
                        color: codeDelegate.hovered ? theme.surfaceAlt : "transparent"
                    }
                    contentItem: RowLayout {
                        Text {
                            text: codeDelegate.modelData.label
                            color: theme.textPrimary
                            font.pixelSize: theme.fontSizeBase
                            Layout.preferredWidth: 160
                        }
                        Text {
                            text: codeDelegate.modelData.name
                            color: theme.textDisabled
                            font.pixelSize: theme.fontSizeSmall - 1
                            Layout.fillWidth: true
                        }
                    }
                    onClicked: root.keymapViewModel.assignKeycodeToSelection(codeDelegate.modelData.code)
                }
            }
        }
    }
}
