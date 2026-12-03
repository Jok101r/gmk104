import QtQuick

Canvas {
    id: preview

    required property var keyRects
    required property int effect
    required property real time
    required property bool reactive

    onKeyRectsChanged: requestPaint()
    onEffectChanged: requestPaint()
    onTimeChanged: requestPaint()

    function wave(value) {
        return 0.5 + 0.5 * Math.sin(value)
    }

    function lightAt(x, y, index) {
        const elapsed = preview.time
        const hueCycle = (elapsed / 5) % 1
        let hue = 0.56
        let level = 0

        if (preview.reactive) {
            // Periodic sample presses show the effect even with the device disconnected.
            const press = Math.floor(elapsed / 2)
            const age = elapsed % 2
            const target = keyRects[(29 + press * 13) % keyRects.length]
            const dx = x - target.x - target.width / 2
            const dy = y - target.y - target.height / 2
            const distance = Math.sqrt(dx * dx + dy * dy)
            hue = preview.effect === 17 ? (0.28 + press * 0.16) % 1 : 0.54

            switch (preview.effect) {
            case 7:
                level = distance < 0.75 ? 1 - age : 0
                break
            case 8:
            case 11:
            case 18: {
                const radius = age * (preview.effect === 18 ? 12 : 7)
                const petal = preview.effect === 11 ? wave(Math.atan2(dy, dx) * 5) : 1
                level = (1 - Math.abs(distance - radius) / 2) * petal * (1 - age / 2)
                break
            }
            case 9:
                level = Math.abs(dy) < 0.55 ? 1 - Math.abs(dx - age * 10) / 4 : 0
                break
            case 17:
                level = distance < 0.8 ? 1 - age / 2 : 0
                break
            }
        } else {
            switch (preview.effect) {
            case 1:
                level = wave(x * 0.62 - elapsed * 3)
                break
            case 2:
                level = Math.pow(wave(x * 0.67 - elapsed * 4), 3)
                break
            case 3:
                hue = (Math.atan2(y - 3, x - 12) / (Math.PI * 2) + 1 + hueCycle) % 1
                level = 0.8
                break
            case 4:
                hue = hueCycle
                level = 0.85
                break
            case 5:
                level = wave(elapsed * 3) * 0.85
                break
            case 6:
                level = 0.85
                break
            case 10:
                hue = (index * 0.37 + hueCycle * 0.25) % 1
                level = Math.pow(wave(index * 17.7 + elapsed * 2.5), 10)
                break
            case 12:
                hue = (0.65 + x / 26 + y / 30 + hueCycle) % 1
                level = 0.9
                break
            case 13:
                level = 1 - Math.abs(x - (elapsed * 10) % 27) / 4
                break
            case 14:
                level = 1 - Math.abs(x - (elapsed * 11) % 29 + y * 0.6) / 4
                break
            case 15:
                hue = 0.46
                level = Math.pow(wave(y * 1.1 + Math.floor(x) * 7 - elapsed * 6), 7)
                break
            case 16:
                level = 1 - Math.abs(x - 13 * (1 + Math.sin(elapsed * 1.6))) / 3
                break
            }
        }

        level = Math.min(1, Math.max(0, level))
        return Qt.hsla(hue, level > 0 ? 0.85 : 0.12, 0.18 + level * 0.42, 1)
    }

    onPaint: {
        const context = getContext("2d")
        context.clearRect(0, 0, width, height)
        if (!keyRects || keyRects.length === 0)
            return

        const unit = Math.min((width - 16) / 26, (height - 12) / 7)
        if (unit <= 0)
            return

        const left = (width - 26 * unit) / 2
        const top = (height - 7 * unit) / 2
        const gap = unit * 0.16
        for (let index = 0; index < keyRects.length; ++index) {
            const rect = keyRects[index]
            context.fillStyle = lightAt(rect.x + rect.width / 2, rect.y + rect.height / 2, index)
            context.fillRect(left + rect.x * unit, top + rect.y * unit,
                             rect.width * unit - gap, rect.height * unit - gap)
        }
    }
}
