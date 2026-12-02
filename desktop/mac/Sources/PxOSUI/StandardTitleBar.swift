import SwiftUI

// A plain title bar with the program's name centered in it, on every window (the owner's
// standing preference), done with SwiftUI's own modifiers and nothing else.
//
// Until 2026-12-01 this was an NSViewRepresentable that reached into its NSWindow from
// SwiftUI's update and layout: it removed the window's toolbar, cleared
// `.fullSizeContentView`, hid the title and added a centered label to the bar. In PxOS
// Desktop, whose NavigationSplitView gives SwiftUI a toolbar to manage (the sidebar's
// button), SwiftUI put its toolbar straight back, inside the same layout pass; in a window on
// screen that re-added toolbar grew the window's frame inside a constraints pass, and AppKit
// raised an exception that ended the program. So nothing here touches the window: SwiftUI
// keeps its toolbar, and the name is one of its items, in the middle.
// WindowLayoutTests checks that a window's toolbar is set once, by SwiftUI, and never
// removed.

extension View {
    /// The program's name, centered in the window's bar, the same on every window: the window
    /// keeps it as its title (Mission Control, the Window menu), the system's own title at the
    /// left is taken out, and the name sits in the toolbar's principal place, which is its
    /// middle. All through SwiftUI's toolbar, which SwiftUI keeps.
    public func standardTitleBar(_ name: String) -> some View {
        navigationTitle(name)
            .toolbar(removing: .title)
            .toolbar {
                // A title, not a control: no glass capsule behind it.
                ToolbarItem(placement: .principal) {
                    Text(name).font(.headline).foregroundStyle(.secondary)
                }
                .sharedBackgroundVisibility(.hidden)
            }
    }
}

extension Scene {
    /// The bar every window of the Mac programs has: one row, the name in its middle
    /// (standardTitleBar), SwiftUI's own items (the sidebar's button) around it.
    public func standardTitleBarStyle() -> some Scene {
        windowToolbarStyle(.unified)
    }
}
