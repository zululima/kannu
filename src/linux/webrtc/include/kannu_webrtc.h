/* The call engine on WebRTC, as C functions only. libkannu_webrtc.so is built with clang against
 * the libc++ that LiveKit's build of WebRTC carries, and hides every symbol of it, so the rest of
 * the app keeps the system's C++ library. src/docs/design.md, under The Linux build, says why. */

#ifndef KANNU_WEBRTC_H
#define KANNU_WEBRTC_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct KannuCallEngine KannuCallEngine;

typedef enum {
    KANNU_CALL_OK = 0,
    KANNU_CALL_FAILED = 1,
    KANNU_CALL_NOT_STARTED = 2,
    KANNU_CALL_NO_SUCH_LINK = 3,
    /* The audio device module found no device to record from. */
    KANNU_CALL_NO_MICROPHONE = 4,
} KannuCallStatus;

typedef enum {
    /* The system's microphone and speakers, through PulseAudio or ALSA. */
    KANNU_CALL_AUDIO_DEVICES = 0,
    /* No audio device at all: the engine sends silence and plays nothing. For tests. */
    KANNU_CALL_AUDIO_SILENT = 1,
} KannuCallAudio;

typedef enum {
    KANNU_CALL_LINK_CONNECTING = 0,
    KANNU_CALL_LINK_CONNECTED = 1,
    KANNU_CALL_LINK_FAILED = 2,
} KannuCallLinkState;

typedef struct {
    KannuCallAudio audio;
    /* Nonzero: offers only this machine's loopback addresses, so a test stays off the network. */
    int loopback_only;
    const char* const* stun_servers;
    size_t stun_server_count;
    /* How long an offer or an answer waits for the device's candidates. */
    uint32_t gathering_timeout_ms;
} KannuCallOptions;

/* Runs on a thread of WebRTC's own, never after kannu_call_engine_free has returned. It must not
 * call the engine. */
typedef void (*KannuCallLinkCallback)(void* context, const char* link, KannuCallLinkState state);

/* Strings the engine hands out are freed with kannu_call_string_free, never with free(). */
void kannu_call_string_free(char* text);

/* Null when WebRTC's threads could not start. */
KannuCallEngine* kannu_call_engine_new(const KannuCallOptions* options,
                                       KannuCallLinkCallback on_link, void* context);
/* Closes every link and stops WebRTC's threads. */
void kannu_call_engine_free(KannuCallEngine* engine);

/* Makes the peer connection factory and the audio track. With KANNU_CALL_AUDIO_DEVICES the
 * microphone opens once a link begins sending, not here. */
KannuCallStatus kannu_call_engine_start(KannuCallEngine* engine, char** error);
/* Closes every link and releases the audio device. The engine can start again. */
void kannu_call_engine_stop(KannuCallEngine* engine);
/* Muted, the engine sends silence and keeps its links. */
void kannu_call_engine_set_muted(KannuCallEngine* engine, int muted);

/* Each returns the description complete with this device's candidates, or with those found when
 * the gathering timeout ran out. A link of the same name is replaced. */
KannuCallStatus kannu_call_engine_offer(KannuCallEngine* engine, const char* link, char** sdp,
                                        char** error);
KannuCallStatus kannu_call_engine_answer(KannuCallEngine* engine, const char* link,
                                         const char* offer, char** sdp, char** error);
KannuCallStatus kannu_call_engine_accept(KannuCallEngine* engine, const char* link,
                                         const char* answer, char** error);
void kannu_call_engine_close(KannuCallEngine* engine, const char* link);

/* Audio packets a link has sent and received, as WebRTC's statistics count them. */
KannuCallStatus kannu_call_engine_audio_counters(KannuCallEngine* engine, const char* link,
                                                 uint64_t* sent, uint64_t* received);

#ifdef __cplusplus
}
#endif

#endif
