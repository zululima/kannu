// Draws Kannu's app icon, a jug, and writes every size of the AppIcon set.
// Run from the repository root: swift src/apple/scripts/draw-icon.swift
import CoreGraphics
import Foundation
import ImageIO
import UniformTypeIdentifiers

let iconSet = URL(fileURLWithPath: #filePath).deletingLastPathComponent()
    .appendingPathComponent("../Kannu/Assets.xcassets/AppIcon.appiconset").standardizedFileURL

let space = CGColorSpace(name: CGColorSpace.sRGB)!
func color(_ red: CGFloat, _ green: CGFloat, _ blue: CGFloat) -> CGColor {
    CGColor(colorSpace: space, components: [red / 255, green / 255, blue / 255, 1])!
}
let skyTop = color(46, 132, 196)
let skyBottom = color(22, 66, 128)
let clay = color(250, 243, 228)
let band = color(232, 148, 74)

/// Everything is drawn on a 1024 point canvas with the origin at the bottom left.
func drawJug(in context: CGContext) {
    context.saveGState()
    context.translateBy(x: -38, y: -14)

    let handle = CGMutablePath()
    handle.move(to: CGPoint(x: 622, y: 716))
    handle.addCurve(
        to: CGPoint(x: 706, y: 404), control1: CGPoint(x: 880, y: 760), control2: CGPoint(x: 900, y: 420))
    context.addPath(handle)
    context.setStrokeColor(clay)
    context.setLineWidth(58)
    context.setLineCap(.round)
    context.strokePath()

    let body = CGMutablePath()
    body.move(to: CGPoint(x: 292, y: 858))
    body.addLine(to: CGPoint(x: 616, y: 812))
    body.addCurve(
        to: CGPoint(x: 734, y: 336), control1: CGPoint(x: 624, y: 640), control2: CGPoint(x: 756, y: 524))
    body.addCurve(
        to: CGPoint(x: 620, y: 208), control1: CGPoint(x: 730, y: 262), control2: CGPoint(x: 684, y: 208))
    body.addLine(to: CGPoint(x: 364, y: 208))
    body.addCurve(
        to: CGPoint(x: 250, y: 336), control1: CGPoint(x: 300, y: 208), control2: CGPoint(x: 254, y: 262))
    body.addCurve(
        to: CGPoint(x: 368, y: 770), control1: CGPoint(x: 228, y: 524), control2: CGPoint(x: 360, y: 640))
    body.closeSubpath()
    context.addPath(body)
    context.setFillColor(clay)
    context.fillPath()

    // The painted band stays inside the jug.
    context.addPath(body)
    context.clip()
    let wave = CGMutablePath()
    wave.move(to: CGPoint(x: 200, y: 452))
    wave.addCurve(
        to: CGPoint(x: 492, y: 452), control1: CGPoint(x: 300, y: 520), control2: CGPoint(x: 392, y: 384))
    wave.addCurve(
        to: CGPoint(x: 800, y: 452), control1: CGPoint(x: 592, y: 520), control2: CGPoint(x: 700, y: 384))
    context.addPath(wave)
    context.setStrokeColor(band)
    context.setLineWidth(46)
    context.strokePath()
    context.restoreGState()
}

func drawBackground(in context: CGContext, rect: CGRect) {
    let gradient = CGGradient(colorsSpace: space, colors: [skyBottom, skyTop] as CFArray, locations: [0, 1])!
    context.drawLinearGradient(
        gradient, start: CGPoint(x: rect.midX, y: rect.minY), end: CGPoint(x: rect.midX, y: rect.maxY), options: [])
}

/// iOS masks the square itself. A Mac icon carries its own rounded shape inside a margin.
func render(pixels: Int, roundedForMac: Bool) -> CGImage {
    let context = CGContext(
        data: nil, width: pixels, height: pixels, bitsPerComponent: 8, bytesPerRow: 0, space: space,
        bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
    context.scaleBy(x: CGFloat(pixels) / 1024, y: CGFloat(pixels) / 1024)
    if roundedForMac {
        let shape = CGRect(x: 100, y: 100, width: 824, height: 824)
        context.addPath(CGPath(roundedRect: shape, cornerWidth: 185, cornerHeight: 185, transform: nil))
        context.clip()
        drawBackground(in: context, rect: shape)
        context.translateBy(x: 100, y: 100)
        context.scaleBy(x: 824.0 / 1024, y: 824.0 / 1024)
    } else {
        drawBackground(in: context, rect: CGRect(x: 0, y: 0, width: 1024, height: 1024))
    }
    drawJug(in: context)
    return context.makeImage()!
}

func write(_ image: CGImage, named name: String) throws {
    let url = iconSet.appendingPathComponent(name)
    guard let destination = CGImageDestinationCreateWithURL(url as CFURL, UTType.png.identifier as CFString, 1, nil)
    else { throw CocoaError(.fileWriteUnknown) }
    CGImageDestinationAddImage(destination, image, nil)
    guard CGImageDestinationFinalize(destination) else { throw CocoaError(.fileWriteUnknown) }
}

var images: [[String: String]] = [
    ["filename": "icon-ios-1024.png", "idiom": "universal", "platform": "ios", "size": "1024x1024"]
]
try FileManager.default.createDirectory(at: iconSet, withIntermediateDirectories: true)
try write(render(pixels: 1024, roundedForMac: false), named: "icon-ios-1024.png")
for points in [16, 32, 128, 256, 512] {
    for scale in [1, 2] {
        let name = "icon-mac-\(points)@\(scale)x.png"
        try write(render(pixels: points * scale, roundedForMac: true), named: name)
        images.append(["filename": name, "idiom": "mac", "scale": "\(scale)x", "size": "\(points)x\(points)"])
    }
}
let contents: [String: Any] = ["images": images, "info": ["author": "xcode", "version": 1]]
let json = try JSONSerialization.data(withJSONObject: contents, options: [.prettyPrinted, .sortedKeys])
try json.write(to: iconSet.appendingPathComponent("Contents.json"))
print("Wrote \(images.count) icons to \(iconSet.path)")
