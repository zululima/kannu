#if os(macOS)
import CoreMedia
import Foundation
import ScreenCaptureKit

/// The Mac's screen: a display, an app or a window, as the person picks in the system's own
/// picker. Kannu never lists other apps' windows itself.
public actor SystemScreenSource: ScreenSource {
    private struct Capture {
        let stream: SCStream
        let output: StreamOutput
        let observer: PickerObserver

        /// Not waited for: a stream that stopped by itself may never answer.
        func end() {
            output.pictures.finish()
            stream.stopCapture(completionHandler: nil)
        }
    }

    private var capture: Capture?

    public init() {}

    public func start() async throws -> AsyncStream<ScreenFrame>? {
        await stop()
        let observer = PickerObserver()
        await Self.present(observer)
        do {
            var picked: Picked?
            for await answer in observer.answers {
                picked = try answer.get()
                break
            }
            guard let filter = picked?.filter else {
                await Self.dismiss(observer)
                return nil
            }
            let (pictures, continuation) = AsyncStream.makeStream(
                of: ScreenFrame.self, bufferingPolicy: .bufferingNewest(1))
            let output = StreamOutput(pictures: continuation)
            let stream = SCStream(filter: filter, configuration: Self.configuration(for: filter), delegate: output)
            try stream.addStreamOutput(output, type: .screen, sampleHandlerQueue: output.queue)
            try await withCheckedThrowingContinuation { (started: CheckedContinuation<Void, Error>) in
                stream.startCapture { error in
                    started.resume(with: error.map { .failure($0) } ?? .success(()))
                }
            }
            capture = Capture(stream: stream, output: output, observer: observer)
            return pictures
        } catch {
            await Self.dismiss(observer)
            if (error as? SCStreamError)?.code == .userDeclined { throw KannuError.screenRecordingDenied }
            throw error
        }
    }

    public func stop() async {
        guard let capture else { return }
        self.capture = nil
        capture.end()
        await Self.dismiss(capture.observer)
    }

    private static func configuration(for filter: SCContentFilter) -> SCStreamConfiguration {
        let size = ScreenCapture.size(of: filter.contentRect.size, scale: CGFloat(filter.pointPixelScale))
        let configuration = SCStreamConfiguration()
        configuration.width = size.width
        configuration.height = size.height
        configuration.minimumFrameInterval = CMTime(value: 1, timescale: 30)
        configuration.pixelFormat = kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange
        configuration.showsCursor = true
        return configuration
    }

    @MainActor
    private static func present(_ observer: PickerObserver) {
        let picker = SCContentSharingPicker.shared
        var configuration = SCContentSharingPickerConfiguration()
        configuration.allowedPickerModes = [.singleDisplay, .singleApplication, .singleWindow]
        // A change made in the menu bar would need the running stream moved to the new
        // content, which this does not do.
        configuration.allowsChangingSelectedContent = false
        picker.defaultConfiguration = configuration
        picker.maximumStreamCount = 1
        picker.add(observer)
        picker.isActive = true
        picker.present()
    }

    @MainActor
    private static func dismiss(_ observer: PickerObserver) {
        let picker = SCContentSharingPicker.shared
        picker.remove(observer)
        picker.isActive = false
    }
}

private struct Picked: @unchecked Sendable {
    let filter: SCContentFilter
}

/// What the person did in the picker: content, nil for nothing, or why it did not open.
private final class PickerObserver: NSObject, SCContentSharingPickerObserver, Sendable {
    let answers: AsyncStream<Result<Picked?, any Error>>
    private let answer: AsyncStream<Result<Picked?, any Error>>.Continuation

    override init() {
        (answers, answer) = AsyncStream.makeStream(of: Result<Picked?, any Error>.self)
    }

    func contentSharingPicker(_ picker: SCContentSharingPicker, didCancelFor stream: SCStream?) {
        answer.yield(.success(nil))
    }

    func contentSharingPicker(
        _ picker: SCContentSharingPicker, didUpdateWith filter: SCContentFilter, for stream: SCStream?
    ) {
        answer.yield(.success(Picked(filter: filter)))
    }

    func contentSharingPickerStartDidFailWithError(_ error: any Error) {
        answer.yield(.failure(error))
    }
}

private final class StreamOutput: NSObject, SCStreamOutput, SCStreamDelegate, Sendable {
    let queue = DispatchQueue(label: "app.kannu.screen")
    let pictures: AsyncStream<ScreenFrame>.Continuation

    init(pictures: AsyncStream<ScreenFrame>.Continuation) {
        self.pictures = pictures
    }

    func stream(_ stream: SCStream, didOutputSampleBuffer sampleBuffer: CMSampleBuffer, of type: SCStreamOutputType) {
        // While nothing on the screen changes the stream sends buffers that hold no picture.
        guard type == .screen, sampleBuffer.isValid,
            let attachments = CMSampleBufferGetSampleAttachmentsArray(sampleBuffer, createIfNecessary: false)
                as? [[SCStreamFrameInfo: Any]],
            let status = (attachments.first?[.status] as? Int).flatMap(SCFrameStatus.init(rawValue:)),
            status == .complete || status == .started, let picture = sampleBuffer.imageBuffer
        else { return }
        pictures.yield(ScreenFrame(picture))
    }

    func stream(_ stream: SCStream, didStopWithError error: any Error) {
        pictures.finish()
    }
}
#endif
