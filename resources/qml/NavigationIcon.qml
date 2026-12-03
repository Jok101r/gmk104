import QtQuick

Canvas {
    id: icon

    required property string kind
    required property color ink
    implicitWidth: 20
    implicitHeight: 20
    onKindChanged: requestPaint()
    onInkChanged: requestPaint()

    onPaint: {
        const ctx = getContext("2d")
        ctx.reset()
        ctx.scale(width / 24, height / 24)
        ctx.strokeStyle = ink
        ctx.lineWidth = 1.65
        ctx.lineCap = "round"
        ctx.lineJoin = "round"

        function line(points) {
            ctx.beginPath()
            ctx.moveTo(points[0], points[1])
            for (let i = 2; i < points.length; i += 2)
                ctx.lineTo(points[i], points[i + 1])
            ctx.stroke()
        }
        function box(x, y, w, h) {
            ctx.strokeRect(x, y, w, h)
        }
        function circle(x, y, radius) {
            ctx.beginPath()
            ctx.arc(x, y, radius, 0, Math.PI * 2)
            ctx.stroke()
        }

        switch (kind) {
        case "dashboard":
            box(4, 4, 7, 7); box(14, 4, 6, 4)
            box(4, 14, 7, 6); box(14, 11, 6, 9)
            break
        case "keyboard":
            circle(12, 12, 4)
            line([12, 2, 12, 5]); line([12, 19, 12, 22])
            line([2, 12, 5, 12]); line([19, 12, 22, 12])
            line([5, 5, 7, 7]); line([17, 17, 19, 19])
            line([5, 19, 7, 17]); line([17, 7, 19, 5])
            break
        case "keymapping":
        case "device":
            box(3, 6, 18, 12)
            line([6, 10, 7, 10]); line([10, 10, 11, 10]); line([14, 10, 15, 10])
            line([18, 10, 18.5, 10]); line([6, 14, 7, 14]); line([10, 14, 18, 14])
            break
        case "rgbHotkeys":
            line([13, 3, 5, 13, 11, 13, 10, 21, 19, 10, 13, 10, 13, 3])
            break
        case "macros":
            line([4, 6, 7, 9, 4, 12]); line([10, 9, 20, 9])
            line([4, 14, 7, 17, 4, 20]); line([10, 17, 20, 17])
            break
        case "screen":
            box(4, 4, 16, 12)
            line([9, 20, 15, 20]); line([12, 16, 12, 20])
            break
        case "profiles":
            line([7, 4, 21, 4, 21, 17]); line([5, 7, 18, 7, 18, 20, 5, 20, 5, 7])
            line([8, 12, 15, 12]); line([8, 16, 13, 16])
            break
        case "settings":
            line([3, 6, 7, 6]); line([11, 6, 21, 6]); circle(9, 6, 2)
            line([3, 12, 13, 12]); line([17, 12, 21, 12]); circle(15, 12, 2)
            line([3, 18, 9, 18]); line([13, 18, 21, 18]); circle(11, 18, 2)
            break
        }
    }
}
