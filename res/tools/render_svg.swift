// render.swift SVG SIZE OUT.png - draws an SVG at SIZE x SIZE with AppKit.
import AppKit
let args = CommandLine.arguments
guard args.count == 4, let size = Int(args[2]), let image = NSImage(contentsOfFile: args[1]) else {
    FileHandle.standardError.write("usage: render SVG SIZE OUT\n".data(using: .utf8)!); exit(2)
}
let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: size, pixelsHigh: size, bitsPerSample: 8,
                           samplesPerPixel: 4, hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB,
                           bytesPerRow: 0, bitsPerPixel: 0)!
NSGraphicsContext.saveGraphicsState()
NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: rep)
NSGraphicsContext.current?.imageInterpolation = .high
image.draw(in: NSRect(x: 0, y: 0, width: size, height: size), from: .zero, operation: .copy, fraction: 1)
NSGraphicsContext.restoreGraphicsState()
try! rep.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: args[3]))
