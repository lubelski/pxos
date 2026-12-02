import Foundation

/// What the Versions window shows: each program's version, the library's, and what the device
/// last said, each with its sync version, and whether they can sync.
public struct VersionsReport: Equatable, Sendable {
    public struct Line: Equatable, Sendable, Identifiable {
        public let name: String
        public let version: String
        /// The sync version this side speaks; nil for a program that does not sync itself.
        public let sync: Int?
        public var id: String { name }
    }

    public let lines: [Line]
    /// Nil when they match, or no device has been heard from. Otherwise a sentence that says
    /// which side is newer and that nothing was synced or changed.
    public let mismatch: String?
    /// Whether any device has said anything to this Mac yet.
    public let hasDevice: Bool

    /// `programs`: each program's name and version (from its bundle). `device`: what the device
    /// last said, if anything.
    public init(programs: [(name: String, version: String)], libraryVersion: String, syncVersion: Int,
                device: DeviceStatus?) {
        var lines = programs.map { Line(name: $0.name, version: $0.version, sync: syncVersion) }
        lines.append(Line(name: "PxOS library", version: libraryVersion, sync: syncVersion))
        if let device {
            lines.append(Line(name: "The device", version: device.firmware.isEmpty ? "Not said" : device.firmware,
                              sync: device.sync))
        }
        self.lines = lines
        hasDevice = device != nil
        mismatch = VersionsReport.mismatch(mac: syncVersion, device: device?.sync)
    }

    public static func mismatch(mac: Int, device: Int?) -> String? {
        guard let device, device != mac else { return nil }
        let older = device < mac ? "the device" : "this Mac"
        let update = device < mac ? "Update the device's firmware" : "Update PxOS Sync and PxOS Desktop"
        return "The device speaks sync version \(device) and this Mac \(mac), so \(older) is older. "
            + "Nothing was synced or changed. \(update) to sync again."
    }

    /// A program's version from its bundle: "0.1 (57)", or "Development" for a binary run
    /// outside a bundle.
    public static func bundleVersion(_ bundle: Bundle = .main) -> String {
        let info = bundle.infoDictionary ?? [:]
        guard let short = info["CFBundleShortVersionString"] as? String else { return "Development" }
        if let build = info["CFBundleVersion"] as? String { return "\(short) (\(build))" }
        return short
    }
}
