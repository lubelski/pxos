import CoreGraphics

/// The programs' icons, drawn in code: white artwork on a clear 1024 px canvas, one layer,
/// which Icon Composer's format puts on the gradient in icon.json; the system adds the shape
/// and the glass. CoreGraphics only, so scripts/render-icon.sh compiles it on its own.
public enum AppIconDrawing {
    public enum Program: String, CaseIterable, Sendable {
        case desktop = "pxos-desktop"
        case sync = "pxos-sync"

        /// The background gradient, top then bottom, as sRGB components.
        public var gradient: [(CGFloat, CGFloat, CGFloat)] {
            switch self {
            case .desktop: [(0.36, 0.62, 0.56), (0.16, 0.38, 0.36)]
            case .sync: [(0.30, 0.48, 0.72), (0.14, 0.26, 0.46)]
            }
        }
    }

    /// Draws `program`'s artwork in white on `context`, a 1024 by 1024 canvas, y up. Every
    /// mark keeps 160 px from each edge.
    public static func draw(_ program: Program, in context: CGContext) {
        context.setFillColor(CGColor(red: 1, green: 1, blue: 1, alpha: 1))
        context.setStrokeColor(CGColor(red: 1, green: 1, blue: 1, alpha: 1))
        switch program {
        case .desktop: drawMemo(context)
        case .sync: drawSync(context)
        }
    }

    /// A memo page: a sheet with its first line heavy, as the device's lists title a memo by it.
    private static func drawMemo(_ c: CGContext) {
        let page = CGRect(x: 262, y: 200, width: 500, height: 624)
        c.setLineWidth(40)
        c.addPath(CGPath(roundedRect: page, cornerWidth: 64, cornerHeight: 64, transform: nil))
        c.strokePath()
        let lines: [(CGFloat, CGFloat, CGFloat)] = [(330, 690, 36), (330, 590, 22), (330, 500, 22), (330, 410, 22)]
        let widths: [CGFloat] = [300, 364, 320, 220]
        for (i, (x, y, h)) in lines.enumerated() {
            c.addPath(CGPath(roundedRect: CGRect(x: x, y: y, width: widths[i], height: h), cornerWidth: h / 2,
                             cornerHeight: h / 2, transform: nil))
            c.fillPath()
        }
    }

    /// Two arrows chasing each other round: the device and this Mac, each bringing the other up
    /// to date.
    private static func drawSync(_ c: CGContext) {
        let center = CGPoint(x: 512, y: 512)
        let radius: CGFloat = 250
        c.setLineWidth(64)
        c.setLineCap(.round)
        for start in [CGFloat.pi * 0.15, CGFloat.pi * 1.15] {
            let end = start + .pi * 0.7
            c.addArc(center: center, radius: radius, startAngle: start, endAngle: end, clockwise: false)
            c.strokePath()
            // The head, at the arc's end, pointing along it.
            let tip = CGPoint(x: center.x + radius * cos(end + 0.18), y: center.y + radius * sin(end + 0.18))
            let back = CGPoint(x: center.x + radius * cos(end - 0.12), y: center.y + radius * sin(end - 0.12))
            let dx = tip.x - back.x, dy = tip.y - back.y
            let length = (dx * dx + dy * dy).squareRoot()
            let nx = -dy / length * 80, ny = dx / length * 80
            c.move(to: tip)
            c.addLine(to: CGPoint(x: back.x + nx, y: back.y + ny))
            c.addLine(to: CGPoint(x: back.x - nx, y: back.y - ny))
            c.closePath()
            c.fillPath()
        }
    }
}
