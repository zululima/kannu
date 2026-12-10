#pragma once

#include <atomic>
#include <mutex>
#include <thread>

#include "api/audio/audio_device.h"
#include "modules/audio_device/include/audio_device_default.h"

namespace kannu_webrtc {

// An audio device with no hardware behind it: every 10 ms it hands WebRTC 10 ms of silence as
// if recorded, and takes 10 ms of what WebRTC would play and drops it. So a link carries real
// audio packets in a test that may not open the microphone. WebRTC's own dummy device records
// nothing, and nothing is sent without a recording.
class SilentAudioDevice
    : public webrtc::webrtc_impl::AudioDeviceModuleDefault<webrtc::AudioDeviceModule> {
public:
    ~SilentAudioDevice() override;

    int32_t RegisterAudioCallback(webrtc::AudioTransport* transport) override;
    int32_t Terminate() override;
    int16_t PlayoutDevices() override { return 1; }
    int16_t RecordingDevices() override { return 1; }
    int32_t PlayoutIsAvailable(bool* available) override;
    int32_t RecordingIsAvailable(bool* available) override;
    int32_t StartPlayout() override;
    int32_t StopPlayout() override;
    bool Playing() const override { return playing_; }
    int32_t StartRecording() override;
    int32_t StopRecording() override;
    bool Recording() const override { return recording_; }

private:
    void startTicking();
    void stopTickingIfIdle();
    void tick();

    std::mutex mutex_;
    webrtc::AudioTransport* transport_ = nullptr;
    std::atomic<bool> playing_{false};
    std::atomic<bool> recording_{false};
    std::atomic<bool> ticking_{false};
    std::thread thread_;
};

}  // namespace kannu_webrtc
