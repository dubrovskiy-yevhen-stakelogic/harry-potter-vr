// AAudio subset on WASAPI shared mode for the PCVR build.
//
// Output: a render thread pulls PCM from the AAudio data callback into the
// default endpoint. The stream follows the Windows default device, so audio
// moves to the headset when SteamVR / Oculus switches the default output.
// Input: a capture thread fills a ring buffer that AAudioStream_read drains.
// Format, channel count and rate conversion are done by the Windows audio
// engine (AUTOCONVERTPCM), so the shared runtime receives exactly what it asked for.

#include <aaudio/AAudio.h>
#include <android/log.h>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <audioclient.h>
#include <mmdeviceapi.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct AAudioStreamBuilderStruct {
    aaudio_direction_t direction = AAUDIO_DIRECTION_OUTPUT;
    aaudio_format_t format = AAUDIO_FORMAT_PCM_I16;
    int32_t sample_rate = 48000;
    int32_t channel_count = 2;
    AAudioStream_dataCallback callback = nullptr;
    void* user_data = nullptr;
};

struct AAudioStreamStruct {
    AAudioStreamBuilderStruct config;
    std::thread worker;
    std::atomic<bool> running{false};
    std::atomic<int64_t> frames_written{0};
    std::atomic<int64_t> frames_read{0};
    std::mutex ring_mutex;
    std::condition_variable ring_ready;
    std::deque<int16_t> ring;  // input only, interleaved samples
    std::atomic<aaudio_result_t> error{AAUDIO_OK};
    int64_t lockstep_ns = 0;  // AdvanceBenchAudio
};

namespace {

constexpr char kTag[] = "HPVR.PCVR.Audio";
constexpr REFERENCE_TIME kBufferDuration = 40 * 10000;  // 40 ms
constexpr std::size_t kMaxInputSeconds = 4;

template <typename T>
void SafeRelease(T*& value) {
    if (value != nullptr) {
        value->Release();
        value = nullptr;
    }
}

std::wstring DefaultDeviceId(IMMDeviceEnumerator* enumerator, EDataFlow flow) {
    IMMDevice* device = nullptr;
    std::wstring id;
    if (SUCCEEDED(enumerator->GetDefaultAudioEndpoint(flow, eConsole, &device))) {
        LPWSTR raw = nullptr;
        if (SUCCEEDED(device->GetId(&raw)) && raw != nullptr) {
            id = raw;
            CoTaskMemFree(raw);
        }
    }
    SafeRelease(device);
    return id;
}

struct Endpoint {
    IMMDevice* device = nullptr;
    IAudioClient* client = nullptr;
    IAudioRenderClient* render = nullptr;
    IAudioCaptureClient* capture = nullptr;
    UINT32 buffer_frames = 0;
    std::wstring id;

    void Release() {
        if (client != nullptr) client->Stop();
        SafeRelease(render);
        SafeRelease(capture);
        SafeRelease(client);
        SafeRelease(device);
        buffer_frames = 0;
        id.clear();
    }

    bool Open(IMMDeviceEnumerator* enumerator, const AAudioStreamBuilderStruct& config, HANDLE event) {
        const EDataFlow flow = config.direction == AAUDIO_DIRECTION_INPUT ? eCapture : eRender;
        if (FAILED(enumerator->GetDefaultAudioEndpoint(flow, eConsole, &device))) return false;
        LPWSTR raw = nullptr;
        if (SUCCEEDED(device->GetId(&raw)) && raw != nullptr) {
            id = raw;
            CoTaskMemFree(raw);
        }
        if (FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                                    reinterpret_cast<void**>(&client)))) {
            Release();
            return false;
        }
        WAVEFORMATEX format{};
        format.wFormatTag = WAVE_FORMAT_PCM;
        format.nChannels = static_cast<WORD>(config.channel_count);
        format.nSamplesPerSec = static_cast<DWORD>(config.sample_rate);
        format.wBitsPerSample = 16;
        format.nBlockAlign = static_cast<WORD>(format.nChannels * 2);
        format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;
        const DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK |
                            AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM |
                            AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
        HRESULT hr = client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, kBufferDuration, 0,
                                        &format, nullptr);
        if (FAILED(hr)) {
            __android_log_print(ANDROID_LOG_ERROR, kTag,
                                "[hpvr.pcvr.audio] status=INIT_FAILED direction=%s hr=0x%08lx",
                                flow == eCapture ? "INPUT" : "OUTPUT", static_cast<unsigned long>(hr));
            Release();
            return false;
        }
        if (FAILED(client->SetEventHandle(event)) || FAILED(client->GetBufferSize(&buffer_frames))) {
            Release();
            return false;
        }
        hr = flow == eCapture
                 ? client->GetService(__uuidof(IAudioCaptureClient), reinterpret_cast<void**>(&capture))
                 : client->GetService(__uuidof(IAudioRenderClient), reinterpret_cast<void**>(&render));
        if (FAILED(hr)) {
            Release();
            return false;
        }
        if (render != nullptr) {
            // Prime with silence so the first period does not glitch.
            BYTE* data = nullptr;
            if (SUCCEEDED(render->GetBuffer(buffer_frames, &data)))
                render->ReleaseBuffer(buffer_frames, AUDCLNT_BUFFERFLAGS_SILENT);
        }
        if (FAILED(client->Start())) {
            Release();
            return false;
        }
        __android_log_print(ANDROID_LOG_INFO, kTag,
                            "[hpvr.pcvr.audio] status=OPEN direction=%s rate=%d channels=%d buffer_frames=%u",
                            flow == eCapture ? "INPUT" : "OUTPUT", config.sample_rate,
                            config.channel_count, buffer_frames);
        return true;
    }
};

#ifdef HPVR_DEVELOPER_MAPS
// Picture tests (XRSIM_LOCKSTEP=1, tools/deskbench): speech ends and subtitles leave by the position of the sound, so
// with a virtual clock the sound has to follow that clock too. No device then: AdvanceBenchAudio pulls the samples.
std::mutex g_lockstep_mutex;
std::vector<AAudioStream*> g_lockstep_streams;
bool LockstepAudio() {
    static const bool on = [] {
        char value[8]{};
        return GetEnvironmentVariableA("XRSIM_LOCKSTEP", value, sizeof(value)) > 0 && value[0] == '1';
    }();
    return on;
}
void RemoveLockstepStream(AAudioStream* stream) {
    std::lock_guard lock(g_lockstep_mutex);
    std::erase(g_lockstep_streams, stream);
}
#endif

void RunStream(AAudioStream* stream) {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IMMDeviceEnumerator* enumerator = nullptr;
    HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&enumerator))) ||
        event == nullptr) {
        stream->error.store(AAUDIO_ERROR_UNAVAILABLE);
        stream->running.store(false);
        stream->ring_ready.notify_all();
        if (event != nullptr) CloseHandle(event);
        SafeRelease(enumerator);
        if (SUCCEEDED(com)) CoUninitialize();
        return;
    }
    const bool input = stream->config.direction == AAUDIO_DIRECTION_INPUT;
    const EDataFlow flow = input ? eCapture : eRender;
    const auto channels = static_cast<std::size_t>(stream->config.channel_count);
    const std::size_t ring_limit = static_cast<std::size_t>(stream->config.sample_rate) * channels * kMaxInputSeconds;
    if (!input) SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    char mute_value[8]{};
    const bool muted = !input && GetEnvironmentVariableA("HPVR_MUTE", mute_value, sizeof(mute_value)) > 0 &&
                       mute_value[0] == '1';

    Endpoint endpoint;
    auto next_device_check = std::chrono::steady_clock::now();
    std::vector<int16_t> scratch;
    while (stream->running.load(std::memory_order_acquire)) {
        const auto now = std::chrono::steady_clock::now();
        if (endpoint.client != nullptr && now >= next_device_check) {
            next_device_check = now + std::chrono::seconds(1);
            const std::wstring current = DefaultDeviceId(enumerator, flow);
            if (!current.empty() && current != endpoint.id) {
                __android_log_print(ANDROID_LOG_INFO, kTag,
                                    "[hpvr.pcvr.audio] status=DEFAULT_DEVICE_CHANGED direction=%s",
                                    input ? "INPUT" : "OUTPUT");
                endpoint.Release();
            }
        }
        if (endpoint.client == nullptr) {
            if (!endpoint.Open(enumerator, stream->config, event)) {
                if (input) {
                    stream->error.store(AAUDIO_ERROR_UNAVAILABLE);
                    stream->ring_ready.notify_all();
                }
                Sleep(500);
                continue;
            }
            stream->error.store(AAUDIO_OK);
            next_device_check = std::chrono::steady_clock::now() + std::chrono::seconds(1);
        }
        if (WaitForSingleObject(event, 200) != WAIT_OBJECT_0) continue;

        if (!input) {
            UINT32 padding = 0;
            HRESULT hr = endpoint.client->GetCurrentPadding(&padding);
            if (FAILED(hr)) { endpoint.Release(); continue; }
            const UINT32 available = endpoint.buffer_frames - padding;
            if (available == 0) continue;
            BYTE* data = nullptr;
            hr = endpoint.render->GetBuffer(available, &data);
            if (FAILED(hr)) { endpoint.Release(); continue; }
            aaudio_data_callback_result_t result = AAUDIO_CALLBACK_RESULT_CONTINUE;
            if (stream->config.callback != nullptr) {
                result = stream->config.callback(stream, stream->config.user_data, data,
                                                 static_cast<int32_t>(available));
            } else {
                std::memset(data, 0, available * channels * sizeof(int16_t));
            }
            // HPVR_MUTE=1 (test runs): keep the mixer running, play silence.
            endpoint.render->ReleaseBuffer(available, muted ? AUDCLNT_BUFFERFLAGS_SILENT : 0);
            stream->frames_written.fetch_add(available, std::memory_order_relaxed);
            if (result == AAUDIO_CALLBACK_RESULT_STOP) stream->running.store(false);
            continue;
        }

        UINT32 packet = 0;
        while (SUCCEEDED(endpoint.capture->GetNextPacketSize(&packet)) && packet != 0) {
            BYTE* data = nullptr;
            UINT32 frames = 0;
            DWORD flags = 0;
            if (FAILED(endpoint.capture->GetBuffer(&data, &frames, &flags, nullptr, nullptr))) {
                endpoint.Release();
                break;
            }
            scratch.assign(static_cast<std::size_t>(frames) * channels, 0);
            if ((flags & AUDCLNT_BUFFERFLAGS_SILENT) == 0 && data != nullptr)
                std::memcpy(scratch.data(), data, scratch.size() * sizeof(int16_t));
            endpoint.capture->ReleaseBuffer(frames);
            {
                std::lock_guard lock(stream->ring_mutex);
                stream->ring.insert(stream->ring.end(), scratch.begin(), scratch.end());
                if (stream->ring.size() > ring_limit) {
                    const std::size_t drop = stream->ring.size() - ring_limit;
                    stream->ring.erase(stream->ring.begin(), stream->ring.begin() + static_cast<std::ptrdiff_t>(drop));
                    stream->frames_read.fetch_add(static_cast<int64_t>(drop / channels), std::memory_order_relaxed);
                }
            }
            stream->frames_written.fetch_add(frames, std::memory_order_relaxed);
            stream->ring_ready.notify_all();
        }
    }
    endpoint.Release();
    CloseHandle(event);
    SafeRelease(enumerator);
    if (SUCCEEDED(com)) CoUninitialize();
    stream->ring_ready.notify_all();
}

}  // namespace

#ifdef HPVR_DEVELOPER_MAPS
namespace hpvr::pcvr {
void AdvanceBenchAudio(int64_t nanoseconds) {
    if (!LockstepAudio() || nanoseconds <= 0) return;
    std::lock_guard lock(g_lockstep_mutex);
    static std::vector<int16_t> scratch;
    for (AAudioStream* stream : g_lockstep_streams) {
        if (!stream->running.load() || stream->config.callback == nullptr) continue;
        // Whole frames up to the new time; the rest of a frame is carried over in lockstep_ns.
        stream->lockstep_ns += nanoseconds;
        const int64_t frames = stream->lockstep_ns * stream->config.sample_rate / 1000000000LL - stream->frames_written.load();
        if (frames <= 0) continue;
        scratch.resize(static_cast<std::size_t>(frames * stream->config.channel_count));
        stream->config.callback(stream, stream->config.user_data, scratch.data(), static_cast<int32_t>(frames));
        stream->frames_written.fetch_add(frames, std::memory_order_relaxed);
    }
}
}  // namespace hpvr::pcvr
#endif

extern "C" {

aaudio_result_t AAudio_createStreamBuilder(AAudioStreamBuilder** builder) {
    if (builder == nullptr) return AAUDIO_ERROR_NULL;
    *builder = new (std::nothrow) AAudioStreamBuilderStruct();
    return *builder != nullptr ? AAUDIO_OK : AAUDIO_ERROR_NO_MEMORY;
}
aaudio_result_t AAudioStreamBuilder_delete(AAudioStreamBuilder* builder) {
    delete builder;
    return AAUDIO_OK;
}
void AAudioStreamBuilder_setDirection(AAudioStreamBuilder* b, aaudio_direction_t v) { b->direction = v; }
void AAudioStreamBuilder_setSharingMode(AAudioStreamBuilder*, aaudio_sharing_mode_t) {}
void AAudioStreamBuilder_setPerformanceMode(AAudioStreamBuilder*, aaudio_performance_mode_t) {}
void AAudioStreamBuilder_setInputPreset(AAudioStreamBuilder*, aaudio_input_preset_t) {}
void AAudioStreamBuilder_setPrivacySensitive(AAudioStreamBuilder*, bool) {}
void AAudioStreamBuilder_setFormat(AAudioStreamBuilder* b, aaudio_format_t v) { b->format = v; }
void AAudioStreamBuilder_setSampleRate(AAudioStreamBuilder* b, int32_t v) { b->sample_rate = v; }
void AAudioStreamBuilder_setChannelCount(AAudioStreamBuilder* b, int32_t v) { b->channel_count = v; }
void AAudioStreamBuilder_setDataCallback(AAudioStreamBuilder* b, AAudioStream_dataCallback callback, void* user) {
    b->callback = callback;
    b->user_data = user;
}

aaudio_result_t AAudioStreamBuilder_openStream(AAudioStreamBuilder* builder, AAudioStream** stream) {
    if (builder == nullptr || stream == nullptr) return AAUDIO_ERROR_NULL;
    if (builder->format != AAUDIO_FORMAT_PCM_I16 || builder->channel_count < 1 ||
        builder->channel_count > 2 || builder->sample_rate < 8000 || builder->sample_rate > 192000)
        return AAUDIO_ERROR_INVALID_FORMAT;
    *stream = new (std::nothrow) AAudioStreamStruct();
    if (*stream == nullptr) return AAUDIO_ERROR_NO_MEMORY;
    (*stream)->config = *builder;
    return AAUDIO_OK;
}

aaudio_result_t AAudioStream_requestStart(AAudioStream* stream) {
    if (stream == nullptr) return AAUDIO_ERROR_NULL;
    if (stream->running.exchange(true)) return AAUDIO_OK;
    if (stream->worker.joinable()) stream->worker.join();
#ifdef HPVR_DEVELOPER_MAPS
    if (LockstepAudio()) {  // a microphone stays silent
        if (stream->config.direction == AAUDIO_DIRECTION_OUTPUT) {
            std::lock_guard lock(g_lockstep_mutex);
            g_lockstep_streams.push_back(stream);
        }
        return AAUDIO_OK;
    }
#endif
    stream->worker = std::thread(RunStream, stream);
    return AAUDIO_OK;
}
aaudio_result_t AAudioStream_requestStop(AAudioStream* stream) {
    if (stream == nullptr) return AAUDIO_ERROR_NULL;
    stream->running.store(false);
#ifdef HPVR_DEVELOPER_MAPS
    RemoveLockstepStream(stream);
#endif
    stream->ring_ready.notify_all();
    if (stream->worker.joinable() && stream->worker.get_id() != std::this_thread::get_id())
        stream->worker.join();
    return AAUDIO_OK;
}
aaudio_result_t AAudioStream_close(AAudioStream* stream) {
    if (stream == nullptr) return AAUDIO_ERROR_NULL;
    AAudioStream_requestStop(stream);
    if (stream->worker.joinable()) stream->worker.detach();
    delete stream;
    return AAUDIO_OK;
}
int32_t AAudioStream_getSampleRate(AAudioStream* s) { return s->config.sample_rate; }
int32_t AAudioStream_getChannelCount(AAudioStream* s) { return s->config.channel_count; }
aaudio_format_t AAudioStream_getFormat(AAudioStream* s) { return s->config.format; }
int64_t AAudioStream_getFramesWritten(AAudioStream* s) { return s->frames_written.load(); }
int64_t AAudioStream_getFramesRead(AAudioStream* s) { return s->frames_read.load(); }

aaudio_result_t AAudioStream_read(AAudioStream* stream, void* buffer, int32_t num_frames,
                                  int64_t timeout_nanoseconds) {
    if (stream == nullptr || buffer == nullptr) return AAUDIO_ERROR_NULL;
    if (stream->config.direction != AAUDIO_DIRECTION_INPUT || num_frames < 0) return AAUDIO_ERROR_ILLEGAL_ARGUMENT;
    const auto channels = static_cast<std::size_t>(stream->config.channel_count);
    const std::size_t wanted = static_cast<std::size_t>(num_frames) * channels;
    auto* output = static_cast<int16_t*>(buffer);
    std::unique_lock lock(stream->ring_mutex);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::nanoseconds(timeout_nanoseconds);
    stream->ring_ready.wait_until(lock, deadline, [&] {
        return stream->ring.size() >= wanted || !stream->running.load() ||
               stream->error.load() != AAUDIO_OK;
    });
    if (!stream->running.load()) return AAUDIO_ERROR_INVALID_STATE;
    const std::size_t frames = std::min(stream->ring.size() / channels, static_cast<std::size_t>(num_frames));
    if (frames == 0 && stream->error.load() != AAUDIO_OK) return stream->error.load();
    std::copy_n(stream->ring.begin(), frames * channels, output);
    stream->ring.erase(stream->ring.begin(), stream->ring.begin() + static_cast<std::ptrdiff_t>(frames * channels));
    stream->frames_read.fetch_add(static_cast<int64_t>(frames), std::memory_order_relaxed);
    return static_cast<aaudio_result_t>(frames);
}

}  // extern "C"
