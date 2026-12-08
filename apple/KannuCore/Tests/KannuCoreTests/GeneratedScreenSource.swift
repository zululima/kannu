import CoreVideo
import Foundation
@testable import KannuCore

/// A screen source that draws its own pictures, so no test captures the screen or brings up
/// the system's picker.
actor GeneratedScreenSource: ScreenSource {
    enum Script: Sendable {
        /// A new picture every 50 milliseconds until stopped.
        case moving
        /// One picture, then nothing: a screen that stands still.
        case still
        /// So many pictures, then the stream ends by itself.
        case ending(after: Int)
        /// The person closes the picker.
        case nothingPicked
    }

    static let width = 640
    static let height = 360

    let width: Int
    let height: Int
    private let script: Script
    private(set) var startCount = 0
    private(set) var stopCount = 0
    private var drawing: Task<Void, Never>?
    private var pictures: AsyncStream<ScreenFrame>.Continuation?

    init(_ script: Script, width: Int = GeneratedScreenSource.width, height: Int = GeneratedScreenSource.height) {
        self.script = script
        self.width = width
        self.height = height
    }

    func start() async throws -> AsyncStream<ScreenFrame>? {
        startCount += 1
        let (script, width, height) = (self.script, self.width, self.height)
        if case .nothingPicked = script { return nil }
        let (stream, continuation) = AsyncStream.makeStream(of: ScreenFrame.self, bufferingPolicy: .bufferingNewest(1))
        pictures = continuation
        drawing = Task {
            var count = 0
            while !Task.isCancelled {
                continuation.yield(.generated(step: count, width: width, height: height))
                count += 1
                if case .still = script { return }
                if case .ending(let last) = script, count == last { return continuation.finish() }
                try? await Task.sleep(for: .milliseconds(50))
            }
        }
        return stream
    }

    func stop() async {
        stopCount += 1
        drawing?.cancel()
        pictures?.finish()
    }
}

extension ScreenFrame {
    /// Bands of small dark and light blocks, about as hard to encode as text, and a dark
    /// square that moves with every step. In the format the Mac's capture delivers.
    static func generated(step: Int, width: Int, height: Int) -> ScreenFrame {
        var made: CVPixelBuffer?
        let attributes = [kCVPixelBufferIOSurfacePropertiesKey: [:] as CFDictionary] as CFDictionary
        CVPixelBufferCreate(
            nil, width, height, kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, attributes, &made)
        let buffer = made!
        CVPixelBufferLockBaseAddress(buffer, [])
        defer { CVPixelBufferUnlockBaseAddress(buffer, []) }
        let luma = CVPixelBufferGetBaseAddressOfPlane(buffer, 0)!.assumingMemoryBound(to: UInt8.self)
        let lumaStride = CVPixelBufferGetBytesPerRowOfPlane(buffer, 0)
        var random: UInt32 = 12345
        for row in 0..<height {
            for column in 0..<width {
                var value: UInt8 = 235
                if row / 20 % 2 == 0 {
                    if row % 3 == 0, column % 3 == 0 { random = random &* 1_664_525 &+ 1_013_904_223 }
                    if random >> 24 & 1 == 1 { value = 30 }
                }
                luma[row * lumaStride + column] = value
            }
        }
        let left = step * 8 % (width - 16)
        for row in 0..<16 {
            for column in left..<(left + 16) { luma[row * lumaStride + column] = 16 }
        }
        let chroma = CVPixelBufferGetBaseAddressOfPlane(buffer, 1)!
        memset(chroma, 128, CVPixelBufferGetBytesPerRowOfPlane(buffer, 1) * CVPixelBufferGetHeightOfPlane(buffer, 1))
        return ScreenFrame(buffer)
    }
}
