// Draws the README banner (1280x400, written at twice that) and the repository's social preview
// card (1280x640) in the app icon's colours, with the Mac icon from the AppIcon set.
// Run from the repository root, after draw-icon.swift: swift src/assets/make-images.swift
import CoreGraphics
import CoreText
import Foundation
import ImageIO
import UniformTypeIdentifiers

let assets = URL(fileURLWithPath: #filePath).deletingLastPathComponent()
let iconURL = assets.appendingPathComponent(
    "../apple/Kannu/Assets.xcassets/AppIcon.appiconset/icon-mac-512@2x.png"
).standardizedFileURL

let name = "kannu"
let tagline = "One private space for a small group"
let chips = ["Encrypted chat", "Voice room", "Screen sharing", "Live map"]

let space = CGColorSpace(name: CGColorSpace.sRGB)!
func color(_ red: CGFloat, _ green: CGFloat, _ blue: CGFloat, _ alpha: CGFloat = 1) -> CGColor {
    CGColor(colorSpace: space, components: [red / 255, green / 255, blue / 255, alpha])!
}
// The icon's sky, clay and band, as draw-icon.swift has them. The night is darker than the sky,
// so the icon stands out on it.
let night = color(10, 30, 62)
let skyBottom = color(22, 66, 128)
let clay = color(250, 243, 228)
let band = color(232, 148, 74)

struct Layout {
    var width: CGFloat, height: CGFloat, scale: Int
    var left: CGFloat, titleSize: CGFloat, titleBaseline: CGFloat
    var taglineSize: CGFloat, chipSize: CGFloat, textLimit: CGFloat
    var iconSize: CGFloat, iconCenter: CGPoint
}

/// Coordinates below run from the top left, as in the layouts; drawing flips them.
final class Card {
    let layout: Layout
    let context: CGContext

    init(_ layout: Layout) {
        self.layout = layout
        context = CGContext(
            data: nil, width: Int(layout.width) * layout.scale, height: Int(layout.height) * layout.scale,
            bitsPerComponent: 8, bytesPerRow: 0, space: space,
            bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue)!
        context.scaleBy(x: CGFloat(layout.scale), y: CGFloat(layout.scale))
        context.textMatrix = .identity
    }

    func y(_ top: CGFloat) -> CGFloat { layout.height - top }

    func line(_ text: String, size: CGFloat, bold: Bool, color: CGColor) -> CTLine {
        let font = CTFontCreateUIFontForLanguage(bold ? .emphasizedSystem : .system, size, nil)!
        let attributes: [NSAttributedString.Key: Any] = [
            NSAttributedString.Key(kCTFontAttributeName as String): font,
            NSAttributedString.Key(kCTForegroundColorAttributeName as String): color,
        ]
        return CTLineCreateWithAttributedString(NSAttributedString(string: text, attributes: attributes))
    }

    func width(of line: CTLine) -> CGFloat { CGFloat(CTLineGetTypographicBounds(line, nil, nil, nil)) }

    func draw(_ line: CTLine, x: CGFloat, baseline: CGFloat) {
        context.textPosition = CGPoint(x: x, y: y(baseline))
        CTLineDraw(line, context)
    }

    /// A wave with the curve of the jug's painted band, from `x` to `x + length`.
    func wave(x: CGFloat, middle: CGFloat, length: CGFloat, rise: CGFloat) -> CGPath {
        let path = CGMutablePath()
        path.move(to: CGPoint(x: x, y: y(middle)))
        let half = length / 2
        for start in [x, x + half] {
            path.addCurve(
                to: CGPoint(x: start + half, y: y(middle)),
                control1: CGPoint(x: start + half * 0.33, y: y(middle - rise)),
                control2: CGPoint(x: start + half * 0.66, y: y(middle + rise)))
        }
        return path
    }

    func background() {
        // One colour per column of pixels: Core Graphics dithers its gradients, which makes the PNG
        // several times larger.
        let columns = Int(layout.width) * layout.scale
        let from = night.components!, to = skyBottom.components!
        for column in 0..<columns {
            let f = CGFloat(column) / CGFloat(columns - 1)
            context.setFillColor(color(
                255 * (from[0] + (to[0] - from[0]) * f), 255 * (from[1] + (to[1] - from[1]) * f),
                255 * (from[2] + (to[2] - from[2]) * f)))
            let x = CGFloat(column) / CGFloat(layout.scale)
            context.fill(CGRect(x: x, y: 0, width: 1 / CGFloat(layout.scale), height: layout.height))
        }
        for index in 0..<6 {
            let i = CGFloat(index)
            let middle = layout.height * (0.48 + 0.075 * i)
            context.addPath(wave(x: -40, middle: middle, length: layout.width + 80, rise: layout.height * 0.09))
            context.setStrokeColor(clay.copy(alpha: 0.035 + 0.012 * (5 - i))!)
            context.setLineWidth(1.5 + 0.4 * i)
            context.strokePath()
        }
    }

    func icon() {
        guard let source = CGImageSourceCreateWithURL(iconURL as CFURL, nil),
            let image = CGImageSourceCreateImageAtIndex(source, 0, nil)
        else { fatalError("No icon at \(iconURL.path): run draw-icon.swift first") }
        let size = layout.iconSize
        let rect = CGRect(
            x: layout.iconCenter.x - size / 2, y: y(layout.iconCenter.y) - size / 2, width: size, height: size)
        context.saveGState()
        context.setShadow(
            offset: CGSize(width: 0, height: -size * 0.02), blur: size * 0.06, color: color(0, 0, 0, 0.45))
        context.draw(image, in: rect)
        context.restoreGState()
    }

    func text() {
        let l = layout
        let title = line(name, size: l.titleSize, bold: true, color: clay)
        draw(title, x: l.left - l.titleSize * 0.04, baseline: l.titleBaseline)

        let bandMiddle = l.titleBaseline + l.titleSize * 0.3
        context.addPath(wave(x: l.left, middle: bandMiddle, length: width(of: title), rise: l.titleSize * 0.2))
        context.setStrokeColor(band)
        context.setLineWidth(l.titleSize * 0.085)
        context.setLineCap(.round)
        context.strokePath()

        let taglineBaseline = bandMiddle + l.taglineSize * 1.75
        draw(line(tagline, size: l.taglineSize, bold: false, color: clay.copy(alpha: 0.88)!),
             x: l.left, baseline: taglineBaseline)

        var x = l.left
        var top = taglineBaseline + l.chipSize * 1.1
        let height = l.chipSize * 1.9
        for chip in chips {
            let label = line(chip, size: l.chipSize, bold: false, color: clay)
            let chipWidth = width(of: label) + l.chipSize * 1.6
            if x + chipWidth > l.textLimit {
                x = l.left
                top += height + l.chipSize * 0.6
            }
            let rect = CGRect(x: x, y: y(top) - height, width: chipWidth, height: height)
            let shape = CGPath(roundedRect: rect, cornerWidth: height / 2, cornerHeight: height / 2, transform: nil)
            context.addPath(shape)
            context.setFillColor(clay.copy(alpha: 0.07)!)
            context.fillPath()
            context.addPath(shape)
            context.setStrokeColor(clay.copy(alpha: 0.35)!)
            context.setLineWidth(1.2)
            context.strokePath()
            draw(label, x: x + l.chipSize * 0.8, baseline: top + height / 2 + l.chipSize * 0.35)
            x += chipWidth + l.chipSize * 0.7
        }
    }

    func write(to file: String) throws {
        background()
        icon()
        text()
        let url = assets.appendingPathComponent(file)
        guard let destination = CGImageDestinationCreateWithURL(url as CFURL, UTType.png.identifier as CFString, 1, nil)
        else { throw CocoaError(.fileWriteUnknown) }
        CGImageDestinationAddImage(destination, context.makeImage()!, nil)
        guard CGImageDestinationFinalize(destination) else { throw CocoaError(.fileWriteUnknown) }
        print("Wrote \(url.path)")
    }
}

try Card(Layout(
    width: 1280, height: 400, scale: 2, left: 80, titleSize: 96, titleBaseline: 150,
    taglineSize: 30, chipSize: 21, textLimit: 900, iconSize: 340, iconCenter: CGPoint(x: 1060, y: 200)
)).write(to: "readme-banner.png")
try Card(Layout(
    width: 1280, height: 640, scale: 1, left: 90, titleSize: 132, titleBaseline: 250,
    taglineSize: 38, chipSize: 24, textLimit: 850, iconSize: 430, iconCenter: CGPoint(x: 1040, y: 320)
)).write(to: "social-preview.png")
