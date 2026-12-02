import Foundation

/// Where both programs keep their data: one folder, named here and nowhere else.
/// `~/Library/Application Support/pxos/`, or the folder a `--data-folder <path>` launch
/// argument gives, for checks. Tests and renders always pass their own.
public enum DataFolder {
    public static let name = "pxos"

    /// The folder for this launch.
    public static func resolve(arguments: [String] = CommandLine.arguments) -> URL {
        if let i = arguments.firstIndex(of: "--data-folder"), i + 1 < arguments.count {
            return URL(fileURLWithPath: arguments[i + 1], isDirectory: true)
        }
        return standard
    }

    public static var standard: URL {
        FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0]
            .appendingPathComponent(name, isDirectory: true)
    }
}
