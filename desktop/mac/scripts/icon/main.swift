// Writes an Icon Composer file for each program from AppIconDrawing: icon.json and its one
// layer. Run through scripts/render-icon.sh, which compiles this with that drawing.
//
//   render-icon <Resources folder>
import CoreGraphics
import Foundation
import ImageIO
import UniformTypeIdentifiers

func fail(_ message: String) -> Never {
    FileHandle.standardError.write("error: \(message)\n".data(using: .utf8)!)
    exit(2)
}

guard CommandLine.arguments.count == 2 else { fail("usage: render-icon <Resources folder>") }
let resources = URL(fileURLWithPath: CommandLine.arguments[1], isDirectory: true)

for program in AppIconDrawing.Program.allCases {
    let icon = resources.appendingPathComponent("\(program.rawValue).icon", isDirectory: true)
    let assets = icon.appendingPathComponent("Assets", isDirectory: true)
    try? FileManager.default.removeItem(at: icon)
    try! FileManager.default.createDirectory(at: assets, withIntermediateDirectories: true)
    guard let context = CGContext(
        data: nil, width: 1024, height: 1024, bitsPerComponent: 8, bytesPerRow: 0,
        space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)
    else { fail("couldn't make the canvas") }
    AppIconDrawing.draw(program, in: context)
    guard let image = context.makeImage(),
          let out = CGImageDestinationCreateWithURL(
            assets.appendingPathComponent("glyph.png") as CFURL, UTType.png.identifier as CFString, 1, nil)
    else { fail("couldn't draw \(program.rawValue)") }
    CGImageDestinationAddImage(out, image, nil)
    guard CGImageDestinationFinalize(out) else { fail("couldn't write \(program.rawValue)") }
    let stops = program.gradient.map { String(format: "\"srgb:%.5f,%.5f,%.5f,1.00000\"", $0.0, $0.1, $0.2) }
    let json = """
    {
      "fill" : {
        "linear-gradient" : [
          \(stops.joined(separator: ",\n      "))
        ]
      },
      "groups" : [
        {
          "layers" : [
            {
              "image-name" : "glyph.png",
              "name" : "glyph"
            }
          ],
          "shadow" : {
            "kind" : "neutral",
            "opacity" : 0.5
          },
          "translucency" : {
            "enabled" : false,
            "value" : 0.5
          }
        }
      ],
      "supported-platforms" : {
        "squares" : [
          "macOS"
        ]
      }
    }

    """
    try! json.write(to: icon.appendingPathComponent("icon.json"), atomically: true, encoding: .utf8)
    print("Drew \(icon.path)")
}
