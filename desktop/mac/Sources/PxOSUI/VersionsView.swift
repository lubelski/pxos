import PxOSCore
import SwiftUI

/// The Versions window, which both programs open: each program's version, the library's, and
/// what the device last said, each with the sync version it speaks. When the device's differs,
/// a sentence says which side is older and that nothing was synced or changed.
public struct VersionsView: View {
    let report: VersionsReport

    public init(report: VersionsReport) {
        self.report = report
    }

    public var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            Grid(alignment: .leadingFirstTextBaseline, horizontalSpacing: 18, verticalSpacing: 8) {
                GridRow {
                    Text("").gridColumnAlignment(.leading)
                    Text("Version").foregroundStyle(.secondary)
                    Text("Sync version").foregroundStyle(.secondary)
                }
                Divider().gridCellUnsizedAxes(.horizontal)
                ForEach(report.lines) { line in
                    GridRow {
                        Text(line.name)
                        Text(line.version).monospacedDigit().textSelection(.enabled)
                        Text(line.sync.map(String.init) ?? "–").monospacedDigit()
                    }
                }
            }
            if let mismatch = report.mismatch {
                Label(mismatch, systemImage: "exclamationmark.triangle")
                    .fixedSize(horizontal: false, vertical: true)
            } else if !report.hasDevice {
                Text("No device has synced with this Mac yet.")
                    .foregroundStyle(.secondary)
            }
        }
        .padding(20)
        .frame(width: 420, alignment: .leading)
    }
}
