import AppKit
import PxOSCore
import SwiftUI

/// Backups' list, in the window's middle column: every backup of the whole device this Mac
/// keeps, newest first, the paired device's first and any earlier store's after.
struct BackupListPane: View {
    @Bindable var model: BackupsModel

    var body: some View {
        if model.backups.isEmpty {
            ContentUnavailableView {
                Label("No Backups Yet", systemImage: "externaldrive.badge.timemachine")
            } description: {
                Text("Each sync brings a backup of the whole device when something on it has changed.")
            }
        } else {
            List(selection: $model.selection) {
                ForEach(model.groups) { group in
                    Section(group.current || model.groups.count == 1 ? "This Device" : "Store \(group.store)") {
                        ForEach(group.backups) { b in
                            BackupRow(backup: b).tag(b.id)
                        }
                    }
                }
            }
            .listStyle(.inset)
        }
    }
}

struct BackupRow: View {
    let backup: Backup

    var body: some View {
        VStack(alignment: .leading, spacing: 2) {
            Text(backup.receivedDate, format: .dateTime.weekday(.abbreviated).day().month(.abbreviated).year().hour().minute())
                .lineLimit(1)
            Text("\(BackupsModel.counts(backup)) · \(BackupSize.text(backup.bytes))")
                .font(.callout)
                .foregroundStyle(.secondary)
                .lineLimit(1)
        }
        .padding(.vertical, 3)
    }
}

enum BackupSize {
    static func text(_ bytes: Int) -> String {
        ByteCountFormatter.string(fromByteCount: Int64(bytes), countStyle: .file)
    }
}

/// One backup, on the right: when it came, what it holds, and where it is on this Mac.
struct BackupDetailPane: View {
    @Bindable var model: BackupsModel

    var body: some View {
        if let b = model.selected {
            ScrollView {
                VStack(alignment: .leading, spacing: 16) {
                    Text(b.receivedDate, format: .dateTime.weekday(.wide).day().month(.wide).year().hour().minute())
                        .font(.title2)
                    Grid(alignment: .leadingFirstTextBaseline, horizontalSpacing: 18, verticalSpacing: 8) {
                        ForEach(b.apps, id: \.name) { app in
                            GridRow {
                                Text(BackupsModel.appName(app.name)).foregroundStyle(.secondary)
                                Text("\(app.records)").monospacedDigit()
                            }
                        }
                        GridRow {
                            Text("Preferences").foregroundStyle(.secondary)
                            Text(b.settings ? "Included" : "Not included")
                        }
                        GridRow {
                            Text("Categories").foregroundStyle(.secondary)
                            Text(b.categories ? "Included" : "Not included")
                        }
                        Divider().gridCellUnsizedAxes(.horizontal)
                        GridRow {
                            Text("Made on the device").foregroundStyle(.secondary)
                            Text(b.taken.isEmpty ? "Its clock was not set" : DeviceTime.text(b.taken))
                        }
                        GridRow {
                            Text("Size").foregroundStyle(.secondary)
                            Text(BackupSize.text(b.bytes))
                        }
                        GridRow {
                            Text("Store").foregroundStyle(.secondary)
                            Text(b.store).monospaced().textSelection(.enabled)
                        }
                    }
                    Text("Plain text files, readable in any editor.")
                        .foregroundStyle(.secondary)
                    Button("Show in Finder") {
                        NSWorkspace.shared.activateFileViewerSelecting([URL(fileURLWithPath: b.path)])
                    }
                }
                .padding(20)
                .frame(maxWidth: .infinity, alignment: .leading)
            }
        } else {
            Text(model.backups.isEmpty ? "" : "No Backup Selected")
                .font(.title3)
                .foregroundStyle(.secondary)
                .frame(maxWidth: .infinity, maxHeight: .infinity)
        }
    }
}

/// The device's clock as it writes it ("2026-12-05T10:30:00", its own local time), shown as a
/// date and time. No time zone is applied: the device's clock has none.
enum DeviceTime {
    static func text(_ s: String) -> String {
        let f = DateFormatter()
        f.locale = Locale(identifier: "en_US_POSIX")
        f.timeZone = TimeZone(secondsFromGMT: 0)
        f.dateFormat = "yyyy-MM-dd'T'HH:mm:ss"
        guard let d = f.date(from: s) else { return s }
        var style = Date.FormatStyle.dateTime.day().month(.abbreviated).year().hour().minute()
        style.timeZone = TimeZone(secondsFromGMT: 0)!
        return d.formatted(style)
    }
}
