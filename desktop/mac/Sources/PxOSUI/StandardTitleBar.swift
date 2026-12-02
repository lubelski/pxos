import AppKit
import SwiftUI

/// Gives the window it sits in a plain title bar with the program's name centered in it, so
/// every window says which program it belongs to (the owner's standing preference). The
/// content starts below the bar, and there is no toolbar, which is what lets the title sit in
/// the middle. AppKit, because SwiftUI has no way to center a window's title.
private struct StandardTitleBar: NSViewRepresentable {
    let name: String

    func makeNSView(context: Context) -> NSView { TitleBarView(name: name) }

    func updateNSView(_ view: NSView, context: Context) {
        (view as? TitleBarView)?.apply()
    }

    final class TitleBarView: NSView {
        let name: String
        init(name: String) {
            self.name = name
            super.init(frame: .zero)
        }
        required init?(coder: NSCoder) { fatalError("not used") }

        override func viewDidMoveToWindow() {
            super.viewDidMoveToWindow()
            apply()
        }

        /// Marks the label this view adds to the title bar, so it is added once per window.
        private static let labelID = NSUserInterfaceItemIdentifier("StandardTitleBarLabel")

        func apply() {
            guard let window else { return }
            if window.toolbar != nil { window.toolbar = nil }
            if window.styleMask.contains(.fullSizeContentView) { window.styleMask.remove(.fullSizeContentView) }
            window.titlebarAppearsTransparent = false
            window.titlebarSeparatorStyle = .line
            // The window keeps its title for Mission Control and the Window menu; the label
            // below draws it in the middle of the bar instead of beside the buttons.
            if window.title != name { window.title = name }
            window.titleVisibility = .hidden
            guard let bar = window.standardWindowButton(.closeButton)?.superview,
                  !bar.subviews.contains(where: { $0.identifier == Self.labelID })
            else { return }
            let label = NSTextField(labelWithString: name)
            label.identifier = Self.labelID
            label.font = .titleBarFont(ofSize: NSFont.systemFontSize)
            label.textColor = .secondaryLabelColor
            label.alignment = .center
            label.translatesAutoresizingMaskIntoConstraints = false
            bar.addSubview(label)
            NSLayoutConstraint.activate([
                label.centerXAnchor.constraint(equalTo: bar.centerXAnchor),
                label.centerYAnchor.constraint(equalTo: bar.centerYAnchor),
            ])
        }
    }
}

extension View {
    /// A plain title bar that says the program's name, the same on every window.
    public func standardTitleBar(_ name: String) -> some View {
        navigationTitle(name).background(StandardTitleBar(name: name))
    }
}
