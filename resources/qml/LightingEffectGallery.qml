import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: gallery
    objectName: "lightingEffectGallery"

    required property var theme
    required property var keyRects
    required property var effectNames
    required property int currentEffect
    required property bool available

    signal effectApplied(int effect)

    property int category: 0
    property int selectedEffect: currentEffect >= 0 && currentEffect < effectNames.length ? currentEffect : -1
    property int frame: 0
    readonly property var effects: effectNames.map((name, effect) => ({
        name: name,
        effect: effect,
        reactive: [7, 8, 9, 11, 17, 18].includes(effect)
    })).filter(entry => category === 0 ||
               (category === 2 ? entry.reactive : entry.effect !== 0 && !entry.reactive))

    spacing: theme.spacingMedium
    onCurrentEffectChanged: selectedEffect = currentEffect >= 0 && currentEffect < effectNames.length
                                           ? currentEffect : -1

    Timer {
        interval: 100
        running: gallery.visible && animatePreviews.checked
        repeat: true
        onTriggered: gallery.frame += 1
    }

    Label {
        text: qsTr("Lighting effects")
        color: gallery.theme.textPrimary
        font.bold: true
    }

    Flow {
        Layout.fillWidth: true
        spacing: gallery.theme.spacingSmall

        ButtonGroup { id: filters }

        Repeater {
            model: [qsTr("All effects"), qsTr("Automatic"), qsTr("On key press")]

            delegate: ConfiguratorButton {
                required property int index
                required property string modelData
                text: modelData
                checkable: true
                checked: gallery.category === index
                ButtonGroup.group: filters
                onClicked: {
                    gallery.category = index
                    const selected = gallery.effects.findIndex(entry => entry.effect === gallery.selectedEffect)
                    grid.currentIndex = Math.max(0, selected)
                    grid.positionViewAtIndex(grid.currentIndex, GridView.Contain)
                }
            }
        }

        CheckBox {
            id: animatePreviews
            text: qsTr("Animate previews")
            checked: true
        }
    }

    Label {
        text: gallery.available ? qsTr("Previews are illustrative. Select an effect to apply it.")
                                : qsTr("Previews are illustrative. Connect the keyboard to apply an effect.")
        color: gallery.theme.textSecondary
        wrapMode: Text.WordWrap
        Layout.fillWidth: true
    }

    GridView {
        id: grid
        objectName: "lightingEffectGrid"
        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(3, Math.ceil(count / columns)) * cellHeight
        clip: true
        readonly property int columns: Math.max(1, Math.floor(width / 185))
        cellWidth: width / columns
        cellHeight: 132
        model: gallery.effects
        keyNavigationEnabled: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        Keys.onReturnPressed: {
            const entry = gallery.effects[currentIndex]
            if (entry)
                gallery.selectedEffect = entry.effect
        }
        Keys.onSpacePressed: {
            const entry = gallery.effects[currentIndex]
            if (entry)
                gallery.selectedEffect = entry.effect
        }

        delegate: ItemDelegate {
            id: card

            required property int index
            required property var modelData
            readonly property bool chosen: gallery.selectedEffect === modelData.effect

            width: grid.cellWidth - gallery.theme.spacingMedium
            height: grid.cellHeight - gallery.theme.spacingMedium
            padding: gallery.theme.spacingMedium
            highlighted: chosen
            Accessible.name: modelData.name
            Accessible.description: modelData.effect === 0 ? ""
                                    : (modelData.reactive ? qsTr("On key press") : qsTr("Automatic"))

            background: Rectangle {
                radius: gallery.theme.radiusMedium
                color: card.chosen ? gallery.theme.accentMuted : gallery.theme.surface
                border.color: card.chosen || card.activeFocus || (card.GridView.isCurrentItem && grid.activeFocus)
                              ? gallery.theme.accent : gallery.theme.controlBorder
                border.width: card.activeFocus || (card.GridView.isCurrentItem && grid.activeFocus) ? 2 : 1
            }

            contentItem: ColumnLayout {
                spacing: gallery.theme.spacingSmall

                Label {
                    text: card.modelData.name
                    Layout.fillWidth: true
                    font.bold: card.chosen
                    elide: Text.ElideRight
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: 53
                    color: "#161b23"
                    radius: gallery.theme.radiusSmall

                    LightingEffectPreview {
                        anchors.fill: parent
                        keyRects: gallery.keyRects
                        effect: card.modelData.effect
                        reactive: card.modelData.reactive
                        time: animatePreviews.checked ? gallery.frame / 10 + card.index * 0.11 : 0.25
                    }
                }

                Label {
                    Layout.minimumHeight: 15
                    text: card.Accessible.description
                    color: gallery.theme.textSecondary
                    font.pixelSize: gallery.theme.fontSizeSmall
                }
            }

            onClicked: {
                grid.currentIndex = index
                gallery.selectedEffect = modelData.effect
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        Item { Layout.fillWidth: true }
        ConfiguratorButton {
            objectName: "applyLightingEffect"
            text: qsTr("Apply effect")
            highlighted: true
            enabled: gallery.available && gallery.selectedEffect >= 0
                     && gallery.selectedEffect !== gallery.currentEffect
            onClicked: gallery.effectApplied(gallery.selectedEffect)
        }
    }
}
