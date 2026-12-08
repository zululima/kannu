import CoreGraphics
import CoreVideo

/// One picture of a screen, as captured or as decoded.
public struct ScreenFrame: @unchecked Sendable {
    public let pixelBuffer: CVPixelBuffer

    public init(_ pixelBuffer: CVPixelBuffer) {
        self.pixelBuffer = pixelBuffer
    }

    public var width: Int { CVPixelBufferGetWidth(pixelBuffer) }
    public var height: Int { CVPixelBufferGetHeight(pixelBuffer) }
}

/// Where the pictures of a share come from. The Mac's is `SystemScreenSource`; tests generate
/// theirs.
public protocol ScreenSource: Sendable {
    /// Lets the person pick what to share and starts capturing it. Nil when they picked
    /// nothing. The stream ends when the capture does, by `stop` or by itself.
    func start() async throws -> AsyncStream<ScreenFrame>?
    func stop() async
}

enum ScreenCapture {
    /// The size in pixels at which to capture content of a size in points: its own, or smaller
    /// in proportion so that the longer side is `longestSide` at most. Both sides are even, as
    /// a picture with half as many colour samples needs.
    static func size(of points: CGSize, scale: CGFloat, longestSide: Int = 1920) -> (width: Int, height: Int) {
        let width = max(points.width * scale, 2)
        let height = max(points.height * scale, 2)
        let shrink = min(1, CGFloat(longestSide) / max(width, height))
        func even(_ side: CGFloat) -> Int { max(2, Int((side * shrink).rounded(.down)) / 2 * 2) }
        return (even(width), even(height))
    }
}
