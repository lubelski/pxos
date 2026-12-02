import AppKit
import Observation

/// PxOS Sync's menu bar icon: the app icon's two arrows, as a template image 18 pt tall, so
/// the menu bar tints it. Shape and opacity show the state, never color: faded to 40% when
/// not listening; turning while a session runs, when the animation is on.
public enum MenuBarIcon {
    public static func image(angle: CGFloat = 0, dimmed: Bool = false) -> NSImage {
        let image = NSImage(size: NSSize(width: 18, height: 18), flipped: false) { _ in
            guard let c = NSGraphicsContext.current?.cgContext else { return false }
            c.setAlpha(dimmed ? 0.4 : 1)
            c.translateBy(x: 9, y: 9)
            c.rotate(by: -angle)
            let scale: CGFloat = 17 / 640
            c.scaleBy(x: scale, y: scale)
            c.translateBy(x: -512, y: -512)
            AppIconDrawing.draw(.sync, in: c)
            return true
        }
        image.isTemplate = true
        image.accessibilityDescription = "PxOS Sync"
        return image
    }
}

/// Turns the icon while a session runs: a timer on the main run loop in its common mode, so
/// it keeps turning while the panel is open; stopped when settled, and never started with
/// Reduce Motion on.
@MainActor
@Observable
public final class IconAnimator {
    public private(set) var angle: CGFloat = 0
    @ObservationIgnored private var timer: Timer?

    public init() {}

    public func run(_ on: Bool) {
        let on = on && !NSWorkspace.shared.accessibilityDisplayShouldReduceMotion
        if on, timer == nil {
            let t = Timer(timeInterval: 1.0 / 20, repeats: true) { [weak self] _ in
                MainActor.assumeIsolated { self?.angle += .pi / 20 }
            }
            RunLoop.main.add(t, forMode: .common)
            timer = t
        } else if !on, let t = timer {
            t.invalidate()
            timer = nil
            angle = 0
        }
    }
}
