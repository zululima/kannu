import AVFoundation
import KannuCore
import SwiftUI

/// The screen a device in the room shares, above the chat's messages. On the iPhone a tap
/// fills the display with it and a tap there closes it.
struct SharedScreen: View {
    let voice: VoiceRoomModel
    let peer: CallPeer
    #if os(iOS)
    @State private var fillsDisplay = false
    #endif

    var body: some View {
        #if os(iOS)
        Button {
            fillsDisplay = true
        } label: {
            inline
        }
        .buttonStyle(.plain)
        .accessibilityLabel(FullScreenText.open)
        .fullScreenCover(isPresented: $fillsDisplay) {
            Button {
                fillsDisplay = false
            } label: {
                ScreenView(voice: voice, peer: peer)
                    .frame(maxWidth: .infinity, maxHeight: .infinity)
                    .background(.black)
                    .ignoresSafeArea()
                    .contentShape(.rect)
            }
            .buttonStyle(.plain)
            .accessibilityLabel(FullScreenText.close)
            .statusBarHidden()
            .persistentSystemOverlays(.hidden)
        }
        .onAppear { UIApplication.shared.isIdleTimerDisabled = true }
        .onDisappear { UIApplication.shared.isIdleTimerDisabled = false }
        #else
        inline
        #endif
    }

    private var inline: some View {
        ScreenView(voice: voice, peer: peer)
            .aspectRatio(16 / 9, contentMode: .fit)
            .frame(maxWidth: .infinity, maxHeight: 360)
            .background(.black)
            .contentShape(.rect)
    }
}

// Outside the iPhone's code so that the Mac build, which the string catalog is brought up
// to date from, has them too.
private enum FullScreenText {
    static var open: LocalizedStringKey { "Show full screen" }
    static var close: LocalizedStringKey { "Close full screen" }
}

/// A device's screen as its pictures arrive, fitted into the space it gets, black around it.
struct ScreenView: View {
    let voice: VoiceRoomModel
    let peer: CallPeer
    @State private var display = ScreenDisplay()

    var body: some View {
        ScreenLayerView(display: display)
            .allowsHitTesting(false)
            .task(id: peer) {
                for await frame in await voice.screenFrames(of: peer) { display.show(frame) }
            }
    }
}

@MainActor
private final class ScreenDisplay {
    let layer = AVSampleBufferDisplayLayer()

    init() {
        layer.videoGravity = .resizeAspect
        layer.backgroundColor = CGColor(gray: 0, alpha: 1)
    }

    func show(_ frame: ScreenFrame) {
        guard let format = try? CMVideoFormatDescription(imageBuffer: frame.pixelBuffer),
            let sample = try? CMSampleBuffer(
                imageBuffer: frame.pixelBuffer, formatDescription: format,
                sampleTiming: CMSampleTimingInfo(
                    duration: .invalid, presentationTimeStamp: .invalid, decodeTimeStamp: .invalid))
        else { return }
        // The pictures carry no times: each is drawn when it comes.
        if !sample.sampleAttachments.isEmpty { sample.sampleAttachments[0][.displayImmediately] = true }
        let renderer = layer.sampleBufferRenderer
        if renderer.status == .failed || renderer.requiresFlushToResumeDecoding { renderer.flush() }
        renderer.enqueue(sample)
    }
}

#if os(macOS)
private struct ScreenLayerView: NSViewRepresentable {
    let display: ScreenDisplay

    func makeNSView(context: Context) -> NSView {
        let view = NSView()
        view.layer = display.layer
        view.wantsLayer = true
        return view
    }

    func updateNSView(_ view: NSView, context: Context) {}
}
#else
private struct ScreenLayerView: UIViewRepresentable {
    let display: ScreenDisplay

    func makeUIView(context: Context) -> LayerView {
        LayerView(hosting: display.layer)
    }

    func updateUIView(_ view: LayerView, context: Context) {}

    final class LayerView: UIView {
        private let hosted: CALayer

        init(hosting layer: CALayer) {
            hosted = layer
            super.init(frame: .zero)
            self.layer.addSublayer(layer)
        }

        @available(*, unavailable)
        required init?(coder: NSCoder) {
            fatalError("not built from a nib")
        }

        override func layoutSubviews() {
            super.layoutSubviews()
            CATransaction.begin()
            CATransaction.setDisableActions(true)
            hosted.frame = bounds
            CATransaction.commit()
        }
    }
}
#endif
