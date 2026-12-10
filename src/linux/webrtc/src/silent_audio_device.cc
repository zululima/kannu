#include "silent_audio_device.h"

#include <chrono>
#include <cstdint>

namespace kannu_webrtc {

namespace {

constexpr uint32_t sampleRate = 48000;
constexpr size_t samplesPerTick = sampleRate / 100;

}  // namespace

SilentAudioDevice::~SilentAudioDevice() {
    playing_ = false;
    recording_ = false;
    stopTickingIfIdle();
}

int32_t SilentAudioDevice::RegisterAudioCallback(webrtc::AudioTransport* transport) {
    std::lock_guard lock(mutex_);
    transport_ = transport;
    return 0;
}

int32_t SilentAudioDevice::Terminate() {
    playing_ = false;
    recording_ = false;
    stopTickingIfIdle();
    return 0;
}

int32_t SilentAudioDevice::PlayoutIsAvailable(bool* available) {
    *available = true;
    return 0;
}

int32_t SilentAudioDevice::RecordingIsAvailable(bool* available) {
    *available = true;
    return 0;
}

int32_t SilentAudioDevice::StartPlayout() {
    playing_ = true;
    startTicking();
    return 0;
}

int32_t SilentAudioDevice::StopPlayout() {
    playing_ = false;
    stopTickingIfIdle();
    return 0;
}

int32_t SilentAudioDevice::StartRecording() {
    recording_ = true;
    startTicking();
    return 0;
}

int32_t SilentAudioDevice::StopRecording() {
    recording_ = false;
    stopTickingIfIdle();
    return 0;
}

void SilentAudioDevice::startTicking() {
    if (ticking_.exchange(true)) return;
    if (thread_.joinable()) thread_.join();
    thread_ = std::thread([this] { tick(); });
}

void SilentAudioDevice::stopTickingIfIdle() {
    if (playing_ || recording_) return;
    ticking_ = false;
    if (thread_.joinable() && thread_.get_id() != std::this_thread::get_id()) thread_.join();
}

void SilentAudioDevice::tick() {
    int16_t silence[samplesPerTick] = {};
    int16_t played[samplesPerTick];
    auto next = std::chrono::steady_clock::now();
    while (ticking_) {
        {
            std::lock_guard lock(mutex_);
            if (transport_ && recording_) {
                uint32_t level = 0;
                transport_->RecordedDataIsAvailable(silence, samplesPerTick, sizeof(int16_t), 1,
                                                    sampleRate, 0, 0, 0, false, level);
            }
            if (transport_ && playing_) {
                size_t out = 0;
                int64_t elapsed = 0;
                int64_t ntp = 0;
                transport_->NeedMorePlayData(samplesPerTick, sizeof(int16_t), 1, sampleRate,
                                             played, out, &elapsed, &ntp);
            }
        }
        next += std::chrono::milliseconds(10);
        std::this_thread::sleep_until(next);
    }
}

}  // namespace kannu_webrtc
