#include "quest_audio.h"
#include "hpvr/quest_frontend.h"
#include "hpvr/quest_music_cache.h"

#include <android/log.h>
#if defined(__ANDROID__)
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>
#endif

#include <algorithm>
#include <cstring>
#include <cmath>
#include <limits>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace hpvr::quest {
namespace {

constexpr std::uint32_t kOutputRate = 48000;
constexpr float kAmbientGain = 0.16F;
constexpr float kWandTraceGain = 0.28F;
constexpr float kWandStartGain = 0.72F;
constexpr float kSpellCastGain = 0.60F;
constexpr float kIncantationGain = 0.92F;
constexpr float kSpellHitGain = 0.72F;
constexpr const char* kAudioLogTag = "HPVRQuest";

std::int16_t ClampSample(const float value) {
    return static_cast<std::int16_t>(std::clamp(
        value, static_cast<float>(std::numeric_limits<std::int16_t>::min()),
        static_cast<float>(std::numeric_limits<std::int16_t>::max())));
}

}  // namespace

QuestAudio::~QuestAudio() { Stop(); }

std::vector<std::int16_t> QuestAudio::ResampleMono48k(
    const wand::Hp1PcmSound& source) {
    if (source.status != wand::Hp1ProfileStatus::ok ||
        source.sample_rate == 0 || source.samples.empty() ||
        (source.channel_count != 1 && source.channel_count != 2) ||
        source.samples.size() % source.channel_count != 0) {
        return {};
    }
    const std::size_t source_frames =
        source.samples.size() / source.channel_count;
    const std::uint64_t output_frames_wide =
        static_cast<std::uint64_t>(source_frames) * kOutputRate /
        source.sample_rate;
    if (output_frames_wide == 0 ||
        output_frames_wide > std::numeric_limits<std::size_t>::max()) {
        return {};
    }
    std::vector<std::int16_t> output(
        static_cast<std::size_t>(output_frames_wide));
    const auto mono = [&source](const std::size_t frame) {
        const std::size_t base = frame * source.channel_count;
        if (source.channel_count == 1) return source.samples[base];
        return static_cast<std::int16_t>(
            (static_cast<std::int32_t>(source.samples[base]) +
             static_cast<std::int32_t>(source.samples[base + 1])) /
            2);
    };
    for (std::size_t index = 0; index < output.size(); ++index) {
        const double source_position =
            static_cast<double>(index) * source.sample_rate / kOutputRate;
        const std::size_t first = std::min(
            static_cast<std::size_t>(source_position), source_frames - 1);
        const std::size_t second = std::min(first + 1, source_frames - 1);
        const float fraction = static_cast<float>(
            source_position - static_cast<double>(first));
        output[index] = ClampSample(
            static_cast<float>(mono(first)) * (1.0F - fraction) +
            static_cast<float>(mono(second)) * fraction);
    }
    return output;
}

wand::Hp1PcmSound QuestAudio::DecodeMpeg(
    const wand::Hp1MpegSound& source) {
    wand::Hp1PcmSound decoded;
    if (source.status != wand::Hp1ProfileStatus::ok ||
        source.encoded_bytes.size() < 4 || source.sample_rate == 0 ||
        source.channel_count == 0) {
        decoded.error = "invalid MPEG source";
        return decoded;
    }
#if !defined(__ANDROID__)
    // PCVR: the installer prepares every PCM cache; there is no runtime decoder.
    decoded.error = "PCVR has no runtime MPEG Layer II decoder; re-run the installer";
    return decoded;
#else
    const char* mime = "audio/mpeg-L2";
    AMediaCodec* codec = AMediaCodec_createDecoderByType(mime);
    if (codec == nullptr) {
        mime = "audio/mpeg";
        codec = AMediaCodec_createDecoderByType(mime);
    }
    if (codec == nullptr) {
        decoded.error = "Quest has no MPEG Layer II decoder";
        return decoded;
    }
    AMediaFormat* format = AMediaFormat_new();
    AMediaFormat_setString(format, AMEDIAFORMAT_KEY_MIME, mime);
    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_SAMPLE_RATE,
                          static_cast<std::int32_t>(source.sample_rate));
    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_CHANNEL_COUNT,
                          static_cast<std::int32_t>(source.channel_count));
    const bool configured =
        AMediaCodec_configure(codec, format, nullptr, nullptr, 0) ==
            AMEDIA_OK &&
        AMediaCodec_start(codec) == AMEDIA_OK;
    AMediaFormat_delete(format);
    if (!configured) {
        AMediaCodec_delete(codec);
        decoded.error = "Quest MPEG Layer II decoder rejected stream";
        return decoded;
    }

    constexpr std::array<int, 16> kMpeg1Layer2Kbps{
        0, 32, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384, 0};
    constexpr std::array<int, 16> kMpeg2Layer2Kbps{
        0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0};
    std::size_t source_offset = 0;
    std::uint64_t queued_frames = 0;
    bool input_eos = false;
    bool output_eos = false;
    int idle_polls = 0;
    while (!output_eos && idle_polls < 250) {
        bool progressed = false;
        if (!input_eos) {
            const ssize_t input_index =
                AMediaCodec_dequeueInputBuffer(codec, 2000);
            if (input_index >= 0) {
                std::size_t capacity = 0;
                std::uint8_t* input = AMediaCodec_getInputBuffer(
                    codec, static_cast<std::size_t>(input_index), &capacity);
                if (input == nullptr) break;
                if (source_offset >= source.encoded_bytes.size()) {
                    AMediaCodec_queueInputBuffer(
                        codec, static_cast<std::size_t>(input_index), 0, 0,
                        static_cast<std::uint64_t>(queued_frames * 1152ULL *
                            1000000ULL / source.sample_rate),
                        AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM);
                    input_eos = true;
                } else {
                    if (source.encoded_bytes.size() - source_offset < 4) break;
                    const auto* frame = source.encoded_bytes.data() + source_offset;
                    const std::uint32_t header =
                        (static_cast<std::uint32_t>(frame[0]) << 24U) |
                        (static_cast<std::uint32_t>(frame[1]) << 16U) |
                        (static_cast<std::uint32_t>(frame[2]) << 8U) |
                        static_cast<std::uint32_t>(frame[3]);
                    const unsigned version = (header >> 19U) & 3U;
                    const unsigned bitrate_index = (header >> 12U) & 15U;
                    const unsigned padding = (header >> 9U) & 1U;
                    const int kbps = version == 3
                        ? kMpeg1Layer2Kbps[bitrate_index]
                        : kMpeg2Layer2Kbps[bitrate_index];
                    const std::size_t frame_bytes = static_cast<std::size_t>(
                        144000LL * kbps / source.sample_rate + padding);
                    if ((header & 0xFFE60000U) != 0xFFE40000U || version == 1 || kbps == 0 ||
                        frame_bytes < 4 || frame_bytes > capacity ||
                        frame_bytes > source.encoded_bytes.size() - source_offset) {
                        break;
                    }
                    std::memcpy(input, frame, frame_bytes);
                    AMediaCodec_queueInputBuffer(
                        codec, static_cast<std::size_t>(input_index), 0,
                        frame_bytes,
                        static_cast<std::uint64_t>(queued_frames * 1152ULL *
                            1000000ULL / source.sample_rate), 0);
                    source_offset += frame_bytes;
                    ++queued_frames;
                }
                progressed = true;
            }
        }
        AMediaCodecBufferInfo info{};
        const ssize_t output_index =
            AMediaCodec_dequeueOutputBuffer(codec, &info, 2000);
        if (output_index >= 0) {
            std::size_t capacity = 0;
            std::uint8_t* output = AMediaCodec_getOutputBuffer(
                codec, static_cast<std::size_t>(output_index), &capacity);
            if (output != nullptr && info.size > 0 && info.offset >= 0 &&
                static_cast<std::size_t>(info.offset) <= capacity &&
                static_cast<std::size_t>(info.size) <=
                    capacity - static_cast<std::size_t>(info.offset)) {
                const auto* samples = reinterpret_cast<const std::int16_t*>(
                    output + info.offset);
                decoded.samples.insert(decoded.samples.end(), samples,
                    samples + static_cast<std::size_t>(info.size) / 2U);
            }
            output_eos = (info.flags &
                          AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) != 0;
            AMediaCodec_releaseOutputBuffer(
                codec, static_cast<std::size_t>(output_index), false);
            progressed = true;
        }
        idle_polls = progressed ? 0 : idle_polls + 1;
    }
    AMediaCodec_stop(codec);
    AMediaCodec_delete(codec);
    if (decoded.samples.empty()) {
        decoded = {};
        decoded.error = "Quest MPEG Layer II decoder produced no PCM";
        return decoded;
    }
    decoded.status = wand::Hp1ProfileStatus::ok;
    decoded.object_name = source.object_name;
    decoded.sample_rate = source.sample_rate;
    decoded.channel_count = source.channel_count;
    return decoded;
#endif
}

std::vector<std::int16_t> QuestAudio::DecodeCachedMpeg(
    const wand::Hp1MpegSound& source, const std::filesystem::path& cache_directory) {
    // Private, owned-data PCM cache: the encoded-source checksum prevents
    // accidentally playing a clip from another language/package revision.
    std::uint32_t hash = 2166136261U;
    for (const auto byte : source.encoded_bytes) hash = (hash ^ byte) * 16777619U;
    std::ostringstream filename;
    filename << source.object_name << '.' << std::hex << std::setfill('0')
             << std::setw(8) << hash << ".s16";
    const auto path = cache_directory / filename.str();
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (input) {
        const auto size = input.tellg();
        if (size > 960 && size <= 48000 * 2 * 180 && size % 2 == 0) {
            std::vector<std::int16_t> samples(static_cast<std::size_t>(size) / 2U);
            input.seekg(0);
            input.read(reinterpret_cast<char*>(samples.data()), size);
            if (input && std::ranges::any_of(samples, [](auto v) { return v != 0; })) {
                __android_log_print(ANDROID_LOG_INFO, kAudioLogTag,
                    "[hpvr.quest.audio.cache] status=PCM_READY clip=%s samples=%zu rate=48000",
                    source.object_name.c_str(), samples.size());
                return samples;
            }
        }
    }
    const auto decoded = DecodeMpeg(source);
    auto samples = ResampleMono48k(decoded);
    if (samples.empty()) __android_log_print(ANDROID_LOG_ERROR, kAudioLogTag,
        "[hpvr.quest.audio.cache] status=MISSING_PCM clip=%s decoder=%s",
        source.object_name.c_str(), decoded.error.c_str());
    return samples;
}

bool QuestAudio::Configure(const wand::Hp1PcmSound& ambient,
                           const wand::Hp1MpegSound& wand_trace,
                           const wand::Hp1MpegSound& wand_start,
                           const wand::Hp1MpegSound& spell_cast,
                           const wand::Hp1MpegSound& incantation,
                           const wand::Hp1PcmSound& spell_hit,
                           const wand::Hp1MpegSound& basic_cast,
                           const std::vector<wand::Hp1MpegSound>& dialogue,
                           const std::filesystem::path& cache_directory) {
    if (stream_ != nullptr) return false;
    bean_sound_index_=std::numeric_limits<std::size_t>::max();
    scroll_sound_index_=std::numeric_limits<std::size_t>::max();
    bean_cue_.Reset();
    card_cue_.Reset();card_sound_index_=std::numeric_limits<std::size_t>::max();
    card_appearance_cue_.Reset();card_appearance_index_=std::numeric_limits<std::size_t>::max();
    cache_directory_ = cache_directory;
    const auto decode = [&cache_directory](const wand::Hp1MpegSound& source) {
        return DecodeCachedMpeg(source, cache_directory);
    };
    auto ambient_samples = ResampleMono48k(ambient);
    auto wand_trace_samples = decode(wand_trace);
    auto wand_start_samples = decode(wand_start);
    auto cast_samples = decode(spell_cast);
    auto basic_samples = decode(basic_cast);
    if(basic_samples.empty())return false;
    auto incantation_samples = decode(incantation);
    auto hit_samples = ResampleMono48k(spell_hit);
    std::vector<std::vector<std::int16_t>> dialogue_samples;
    dialogue_samples.reserve(dialogue.size());
    std::size_t dialogue_sample_count = 0;
    for (const auto& source : dialogue) {
        auto samples = decode(source);
        dialogue_sample_count += samples.size();
        dialogue_samples.push_back(std::move(samples));
    }
    __android_log_print(
        ANDROID_LOG_INFO, kAudioLogTag,
        "[hpvr.quest.audio.mpeg] trace=%zu ready=%zu cast=%zu voice=%zu",
        wand_trace_samples.size(), wand_start_samples.size(),
        cast_samples.size(), incantation_samples.size());
    __android_log_print(
        ANDROID_LOG_INFO, kAudioLogTag,
        "[hpvr.quest.audio.dialogue] clips=%zu samples=%zu rate=48000",
        dialogue_samples.size(), dialogue_sample_count);
    if (ambient_samples.empty() || hit_samples.empty() ||
        dialogue_samples.empty()) return false;
    // A few undecoded lines stay silent (their cues end at once); a bank that is mostly
    // missing means the audio was never prepared, which the load error has to say.
    const auto silent=static_cast<std::size_t>(std::ranges::count_if(dialogue_samples,[](const auto& clip){return clip.empty();}));
    if(silent!=0)__android_log_print(ANDROID_LOG_ERROR,kAudioLogTag,"[hpvr.quest.audio.dialogue] status=%s silent=%zu of=%zu",
        silent*4>dialogue_samples.size()?"REJECTED":"PARTIAL",silent,dialogue_samples.size());
    if(silent*4>dialogue_samples.size())return false;
    // Missing optional audio stays explicitly unavailable, never a successful
    // one-sample silent clip. Ambient rendering remains usable for diagnostics.
    ambient_ = std::move(ambient_samples);
    wand_trace_ = std::move(wand_trace_samples);
    wand_start_ = std::move(wand_start_samples);
    spell_cast_ = std::move(cast_samples);
    basic_cast_ = std::move(basic_samples);
    basic_cast_cursor_.store(kIdleCursor, std::memory_order_release);
    incantation_ = std::move(incantation_samples);
    spell_hit_ = std::move(hit_samples);
    dialogue_ = std::move(dialogue_samples);
    ambient_cursor_ = 0;
    wand_trace_cursor_ = 0;
    wand_start_cursor_.store(kIdleCursor, std::memory_order_release);
    spell_cast_cursor_.store(kIdleCursor, std::memory_order_release);
    incantation_cursor_.store(kIdleCursor, std::memory_order_release);
    spell_hit_cursor_.store(kIdleCursor, std::memory_order_release);
    StopDialogue();
    dialogue_index_.store(std::numeric_limits<std::uint32_t>::max(),
                          std::memory_order_release);
    wand_drawing_.store(false, std::memory_order_release);
    return true;
}

bool QuestAudio::ConfigureTutorialFrog(const wand::Hp1PcmSound& source){
    auto samples=ResampleMono48k(source);if(samples.empty())return false;
    dialogue_.push_back(std::move(samples));return true;
}
bool QuestAudio::ConfigureBeanPickup(std::size_t index){
    if(stream_ || index>=dialogue_.size() || dialogue_[index].empty())return false;
    bean_sound_index_=index;bean_cue_.Reset();
    return true;
}
bool QuestAudio::ConfigureScrollPickup(const wand::Hp1PcmSound& source){
    if(stream_)return false;
    auto samples=ResampleMono48k(source);if(samples.empty())return false;
    scroll_sound_index_=dialogue_.size();dialogue_.push_back(std::move(samples));return true;
}
void QuestAudio::PlayScrollPickup(){
    if(scroll_sound_index_<dialogue_.size())(void)PlayWorldEffect(scroll_sound_index_,.85F,effect_mix::Priority::interface);
}
bool QuestAudio::ConfigureCardPickup(std::size_t index){
    if(stream_||index>=dialogue_.size()||dialogue_[index].empty())return false;
    card_sound_index_=index;card_cue_.Reset();return true;
}
void QuestAudio::PlayCardPickup(){card_cue_.Request();}
bool QuestAudio::ConfigureCardAppearance(std::size_t index){
    if(stream_||index>=dialogue_.size())return false;
    card_appearance_index_=index;card_appearance_cue_.Reset();return true;
}
void QuestAudio::PlayCardAppearance(){card_appearance_cue_.Request();}
bool QuestAudio::ConfigureMusic(const std::vector<wand::Hp1MpegSound>& sources,
                               const std::filesystem::path& cache) {
    if(stream_)return false;
    std::string error;
    std::vector<std::string> missing;
    if(!LoadQuestMusicCache(sources,cache,&music_,&error,&missing)){
        __android_log_print(ANDROID_LOG_ERROR,kAudioLogTag,
            "[hpvr.quest.music] status=REJECTED requested=%zu error=%s",
            sources.size(),error.c_str());
        return false;
    }
    for(const auto& why:missing)
        __android_log_print(ANDROID_LOG_ERROR,kAudioLogTag,"[hpvr.quest.music] status=TRACK_SILENT error=%s",why.c_str());
    music_pump_.Reset();
    __android_log_print(ANDROID_LOG_INFO,kAudioLogTag,
        "[hpvr.quest.music] status=READY tracks=%zu channels=2 rate=48000",music_.size());
    return true;
}
void QuestAudio::SelectMusic(unsigned index,bool loop,world_audio::MusicTransition transition){
    // Every selection resets the MusicEvent extras; the
    // world-audio runtime reapplies its boost gain on the next frame.
    music_gain_.store(1,std::memory_order_relaxed);
    music_pump_.Request(index,loop,transition);
    __android_log_print(ANDROID_LOG_INFO,kAudioLogTag,"[hpvr.quest.music] status=SELECT track=%d loop=%d transition=%d",
        index==music::kNoSong?-1:static_cast<int>(index),loop?1:0,static_cast<int>(transition));
}
void QuestAudio::SetAmbientLoopGain(float gain){
    ambient_loop_gain_.store(std::isfinite(gain)?std::clamp(gain,0.0F,1.0F):0.0F,std::memory_order_relaxed);
}
bool QuestAudio::ConfigureAmbientLoops(const std::vector<wand::Hp1PcmSound>& pcm,
                                       const std::vector<wand::Hp1MpegSound>& mpeg,
                                       const std::filesystem::path& cache_directory){
    if(stream_!=nullptr||pcm.size()>kMaximumAmbientLoops||pcm.size()!=mpeg.size())return false;
    std::array<std::vector<std::int16_t>,kMaximumAmbientLoops> decoded{};
    std::size_t ready=0;
    for(std::size_t i=0;i<pcm.size();++i){
        // MPEG loops read the installer's PCM cache first (same key as Configure);
        // an undecodable loop stays empty and only its own emitters go silent.
        decoded[i]=pcm[i].status==wand::Hp1ProfileStatus::ok?ResampleMono48k(pcm[i]):DecodeCachedMpeg(mpeg[i],cache_directory);
        if(!decoded[i].empty())++ready;
    }
    extra_ambient_=std::move(decoded);extra_ambient_count_=pcm.size();
    for(std::size_t i=0;i<kMaximumAmbientLoops;++i){extra_ambient_cursor_[i]=0;extra_ambient_gain_[i].store(0,std::memory_order_relaxed);}
    __android_log_print(ANDROID_LOG_INFO,kAudioLogTag,"[hpvr.quest.audio.ambient] status=%s extra_loops=%zu missing=%zu",
        ready==pcm.size()?"READY":"PARTIAL",ready,pcm.size()-ready);
    return ready!=0;
}
bool QuestAudio::AmbientLoopReady(std::size_t loop) const noexcept{
    return loop>=1&&loop<=extra_ambient_count_&&!extra_ambient_[loop-1].empty();
}
void QuestAudio::SetAmbientLoopGain(std::size_t loop,float gain){
    if(loop==0){SetAmbientLoopGain(gain);return;}
    if(loop>kMaximumAmbientLoops)return;
    extra_ambient_gain_[loop-1].store(std::isfinite(gain)?std::clamp(gain,0.0F,1.0F):0.0F,std::memory_order_relaxed);
}
void QuestAudio::SetPresentationAudio(bool ambient,bool paused){
    ambient_enabled_.store(ambient,std::memory_order_release);
    narrative_paused_.store(paused,std::memory_order_release);
}
void QuestAudio::StopDialogue(){dialogue_cursor_.store(kIdleCursor,std::memory_order_release);under_dialogue_cursor_.store(kIdleCursor,std::memory_order_release);}

bool QuestAudio::Start() {
    if (!IsConfigured()) return false;
    if (stream_ != nullptr) return true;
    AAudioStreamBuilder* builder = nullptr;
    if (AAudio_createStreamBuilder(&builder) != AAUDIO_OK ||
        builder == nullptr) return false;
    AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setSharingMode(builder, AAUDIO_SHARING_MODE_SHARED);
    AAudioStreamBuilder_setPerformanceMode(
        builder, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_I16);
    AAudioStreamBuilder_setSampleRate(builder, kOutputRate);
    AAudioStreamBuilder_setChannelCount(builder, 2);
    AAudioStreamBuilder_setDataCallback(builder, &QuestAudio::DataCallback,
                                        this);
    const aaudio_result_t opened =
        AAudioStreamBuilder_openStream(builder, &stream_);
    AAudioStreamBuilder_delete(builder);
    if (opened != AAUDIO_OK || stream_ == nullptr) {
        stream_ = nullptr;
        return false;
    }
    if (AAudioStream_getFormat(stream_) != AAUDIO_FORMAT_PCM_I16 ||
        AAudioStream_getSampleRate(stream_) !=
            static_cast<std::int32_t>(kOutputRate) ||
        AAudioStream_getChannelCount(stream_) != 2) {
        AAudioStream_close(stream_);
        stream_ = nullptr;
        return false;
    }
    if (AAudioStream_requestStart(stream_) != AAUDIO_OK) {
        AAudioStream_close(stream_);
        stream_ = nullptr;
        return false;
    }
    return true;
}

void QuestAudio::Stop() {
    if (stream_ != nullptr) {
        const auto stats = effects_.Stats();
        __android_log_print(ANDROID_LOG_INFO, kAudioLogTag,
            "[hpvr.quest.audio.effects] voices=%zu started=%llu merged=%llu stolen=%llu dropped=%llu overflowed=%llu",
            effect_mix::kVoiceCount, static_cast<unsigned long long>(stats.started),
            static_cast<unsigned long long>(stats.merged), static_cast<unsigned long long>(stats.stolen),
            static_cast<unsigned long long>(stats.dropped), static_cast<unsigned long long>(stats.overflowed));
    }
    wand_drawing_.store(false, std::memory_order_release);
    StopDialogue();
    if (stream_ == nullptr) {bean_cue_.Reset();card_cue_.Reset();card_appearance_cue_.Reset();return;}
    AAudioStream_requestStop(stream_);
    AAudioStream_close(stream_);
    stream_ = nullptr;
    bean_cue_.Reset();
    card_cue_.Reset();card_appearance_cue_.Reset();
}

void QuestAudio::SetWandDrawing(const bool drawing) {
    const bool was_drawing =
        wand_drawing_.exchange(drawing, std::memory_order_acq_rel);
    if (drawing && !was_drawing) {
        wand_start_cursor_.store(0, std::memory_order_release);
    }
}

void QuestAudio::PlayBasicCast() {
    basic_cast_cursor_.store(0, std::memory_order_release);
}
void QuestAudio::PlaySpellCast(bool speak_flipendo) {
    spell_cast_cursor_.store(0, std::memory_order_release);
    incantation_cursor_.store(kIdleCursor, std::memory_order_release);
    incantation_clip_.store(std::numeric_limits<std::uint32_t>::max(), std::memory_order_release);
    incantation_cursor_.store(speak_flipendo?0:kIdleCursor, std::memory_order_release);
}
bool QuestAudio::PlaySpellCastWithIncantation(const std::size_t dialogue_index) {
    if (dialogue_index >= dialogue_.size() || dialogue_[dialogue_index].empty() ||
        dialogue_index >= std::numeric_limits<std::uint32_t>::max()) return false;
    spell_cast_cursor_.store(0, std::memory_order_release);
    // Park the channel before switching its source so the mixer never reads
    // a new clip at the old position.
    incantation_cursor_.store(kIdleCursor, std::memory_order_release);
    incantation_clip_.store(static_cast<std::uint32_t>(dialogue_index), std::memory_order_release);
    incantation_cursor_.store(0, std::memory_order_release);
    return true;
}

void QuestAudio::PlaySpellHit() {
    spell_hit_cursor_.store(0, std::memory_order_release);
}

// ---- Pooled effect mixer ------------------------------------
bool QuestAudio::PlayWorldEffect(std::size_t index,float gain){
    return PlayWorldEffect(index,gain,index<effect_priorities_.size()?effect_priorities_[index]:effect_mix::Priority::gameplay);
}
bool QuestAudio::PlayWorldEffect(std::size_t index,float gain,effect_mix::Priority priority,effect_mix::EffectSource source){
    if(index>=dialogue_.size()||index>std::numeric_limits<std::uint32_t>::max())return false;
    effect_mix::EffectRequest request;
    request.bank=effect_mix::kGameplayBank;request.clip=static_cast<std::uint32_t>(index);
    request.gain=gain;request.priority=priority;request.source=source.actor;request.slot=source.slot;
    return effects_.Submit(request);
}
// PlaySound(..., Pitch): the pooled mixer steps a fractional cursor.
// The emitter is the actor and its UE1 slot, as in PlayWorldEffectFrom.
bool QuestAudio::PlayWorldEffectPitched(std::size_t index,float gain,float pitch,effect_mix::EffectSource source){
    if(index>=dialogue_.size()||index>std::numeric_limits<std::uint32_t>::max())return false;
    effect_mix::EffectRequest request;
    request.bank=effect_mix::kGameplayBank;request.clip=static_cast<std::uint32_t>(index);
    request.gain=gain;request.pitch=pitch;request.source=source.actor;request.slot=source.slot;
    request.priority=index<effect_priorities_.size()?effect_priorities_[index]:effect_mix::Priority::gameplay;
    return effects_.Submit(request);
}
bool QuestAudio::PlayWorldEffectFrom(std::size_t index,float gain,effect_mix::EffectSource source){
    return PlayWorldEffect(index,gain,index<effect_priorities_.size()?effect_priorities_[index]:effect_mix::Priority::gameplay,source);
}
bool QuestAudio::PlayWorldEffectAt(std::size_t index,float volume,const std::array<float,3>& position,float radius_m,
                                   effect_mix::Priority priority,effect_mix::EffectSource source,float pitch){
    if(index>=dialogue_.size()||index>std::numeric_limits<std::uint32_t>::max())return false;
    effect_mix::EffectRequest request;
    request.bank=effect_mix::kGameplayBank;request.clip=static_cast<std::uint32_t>(index);
    request.gain=volume;request.priority=priority;request.positional=true;request.position=position;request.radius_m=radius_m;
    request.source=source.actor;request.slot=source.slot;request.pitch=pitch;
    return effects_.Submit(request);
}
bool QuestAudio::StopWorldEffect(effect_mix::EffectSource source){
    effect_mix::EffectRequest request;request.stop=true;request.source=source.actor;request.slot=source.slot;
    return effects_.Submit(request);
}
void QuestAudio::SetEffectPriority(std::size_t index,effect_mix::Priority priority){
    if(index>=dialogue_.size())return;
    if(effect_priorities_.size()<dialogue_.size())effect_priorities_.resize(dialogue_.size(),effect_mix::Priority::gameplay);
    effect_priorities_[index]=priority;
}
void QuestAudio::SetEffectListener(const std::array<float,3>& listener){effects_.SetListener(listener);}
void QuestAudio::ClearEffects(){effects_.Clear();}
void QuestAudio::PlayBeanPickup(){
    bean_cue_.Request();
}
bool QuestAudio::PlayDialogue(const std::size_t index, const bool over) {
    if (index >= dialogue_.size() || dialogue_[index].empty() ||
        index > std::numeric_limits<std::uint32_t>::max()) return false;
    const auto playing = dialogue_cursor_.load(std::memory_order_acquire);
    const bool keep = over && playing != kIdleCursor && dialogue_index_.load(std::memory_order_acquire) != index;
    under_dialogue_cursor_.store(kIdleCursor, std::memory_order_release);
    if (keep) {
        under_dialogue_index_.store(dialogue_index_.load(std::memory_order_acquire), std::memory_order_release);
        dialogue_cursor_.store(kIdleCursor, std::memory_order_release);
        under_dialogue_cursor_.store(playing, std::memory_order_release);
    }
    dialogue_index_.store(static_cast<std::uint32_t>(index),
                          std::memory_order_release);
    dialogue_cursor_.store(0, std::memory_order_release);
    dialogue_starts_.fetch_add(1, std::memory_order_acq_rel);
    return true;
}

float QuestAudio::DialogueDurationSeconds(const std::size_t index) const {
    if (index >= dialogue_.size()) return 0.0F;
    return static_cast<float>(dialogue_[index].size()) /
           static_cast<float>(kOutputRate);
}
bool QuestAudio::DialogueFinished(std::size_t index) const {
    if (under_dialogue_index_.load(std::memory_order_acquire)==index &&
        under_dialogue_cursor_.load(std::memory_order_acquire)!=kIdleCursor) return false;
    return dialogue_index_.load(std::memory_order_acquire)!=index ||
        dialogue_cursor_.load(std::memory_order_acquire)==kIdleCursor;
}

std::size_t QuestAudio::DialogueClipCount() const noexcept {
    return dialogue_.size();
}

bool QuestAudio::IsConfigured() const noexcept {
    return !ambient_.empty() && !spell_hit_.empty() && !dialogue_.empty();
}

bool QuestAudio::IsRunning() const noexcept { return stream_ != nullptr; }

// ---- World one-shots, positional loops, music extras ----
bool QuestAudio::ConfigureWorldAudio(const std::vector<world_audio::WorldSoundClip>& events,
                                     const std::vector<world_audio::WorldSoundClip>& loops){
    if(stream_)return false;
    const auto decode=[this](const world_audio::WorldSoundClip& clip){
        if(clip.pcm.status==wand::Hp1ProfileStatus::ok)return ResampleMono48k(clip.pcm);
        // Same PCM cache as the dialogue clips (PCVR has no decoder).
        if(!cache_directory_.empty())return DecodeCachedMpeg(clip.mpeg,cache_directory_);
        return ResampleMono48k(DecodeMpeg(clip.mpeg));
    };
    std::vector<std::vector<std::int16_t>> decoded_events,decoded_loops;
    std::size_t silent=0;
    for(const auto& clip:events){decoded_events.push_back(decode(clip));silent+=decoded_events.back().empty();}
    for(const auto& clip:loops){decoded_loops.push_back(decode(clip));silent+=decoded_loops.back().empty();}
    world_events_=std::move(decoded_events);world_loops_=std::move(decoded_loops);
    effects_.Reset();  // no stream yet, so the owner may reset
    for(auto& slot:ambient_slots_){slot.loop.store(world_audio::kNoAmbientSound,std::memory_order_relaxed);
        slot.gain.store(0,std::memory_order_relaxed);slot.pitch.store(1,std::memory_order_relaxed);slot.playing=world_audio::kNoAmbientSound;slot.current=0;slot.cursor=0;}
    __android_log_print(ANDROID_LOG_INFO,kAudioLogTag,
        "[hpvr.quest.world_audio] status=CONFIGURED events=%zu loops=%zu undecoded=%zu voices=%zu ambient_voices=%zu",
        world_events_.size(),world_loops_.size(),silent,effect_mix::kVoiceCount,ambient_slots_.size());
    return true;
}
bool QuestAudio::PlayWorldEvent(std::uint32_t clip,float gain,effect_mix::Priority priority,effect_mix::EffectSource source){
    if(clip>=world_events_.size()||world_events_[clip].empty())return false;
    effect_mix::EffectRequest request;
    request.bank=effect_mix::kWorldBank;request.clip=clip;request.gain=gain;request.priority=priority;
    request.source=source.actor;request.slot=source.slot;
    return effects_.Submit(request);
}
bool QuestAudio::PlayWorldEventAt(std::uint32_t clip,float volume,const std::array<float,3>& position,float radius_m,
                                  float scale,effect_mix::Priority priority,effect_mix::EffectSource source){
    if(clip>=world_events_.size()||world_events_[clip].empty())return false;
    effect_mix::EffectRequest request;
    request.bank=effect_mix::kWorldBank;request.clip=clip;request.gain=volume;request.priority=priority;
    request.source=source.actor;request.slot=source.slot;
    request.positional=true;request.position=position;request.radius_m=radius_m;request.scale=scale;
    return effects_.Submit(request);
}
void QuestAudio::SetAmbientVoice(std::size_t voice,std::uint32_t loop,float gain,float pitch){
    if(voice>=ambient_slots_.size())return;
    ambient_slots_[voice].pitch.store(std::isfinite(pitch)?std::clamp(pitch,0.05F,4.0F):1.0F,std::memory_order_relaxed);
    ambient_slots_[voice].loop.store(loop<world_loops_.size()?loop:world_audio::kNoAmbientSound,std::memory_order_relaxed);
    ambient_slots_[voice].gain.store(std::isfinite(gain)?std::clamp(gain,0.0F,1.0F):0.0F,std::memory_order_relaxed);
}
void QuestAudio::SetMusicGain(float gain){
    music_gain_.store(std::isfinite(gain)?std::clamp(gain,0.0F,music::kMaximumBoost):1.0F,std::memory_order_relaxed);
}
bool QuestAudio::MusicFinished() const{return music_pump_.Finished();}
void QuestAudio::SelectReverb(int preset){
    if(preset==reverb_.selected())return;
    reverb_.Select(preset);
    __android_log_print(ANDROID_LOG_INFO,kAudioLogTag,"[hpvr.quest.reverb] preset=%d",preset);
}

aaudio_data_callback_result_t QuestAudio::DataCallback(
    AAudioStream*, void* const user_data, void* const audio_data,
    const std::int32_t frame_count) {
    if (user_data == nullptr || audio_data == nullptr || frame_count < 0) {
        return AAUDIO_CALLBACK_RESULT_STOP;
    }
    const auto result = static_cast<QuestAudio*>(user_data)->Render(
        static_cast<std::int16_t*>(audio_data), frame_count);
    return result;
}

aaudio_data_callback_result_t QuestAudio::Render(
    std::int16_t* const output, const std::int32_t frame_count) {
    bean_cue_.BeginBlock();
    card_cue_.BeginBlock();
    card_appearance_cue_.BeginBlock();
    const auto effect_banks=EffectBanks();
    effects_.BeginBlock(effect_banks);  // allocate this block's requests
    for (std::int32_t frame = 0; frame < frame_count; ++frame) {
        const bool paused=narrative_paused_.load(std::memory_order_acquire);
        float mixed = ambient_enabled_.load(std::memory_order_acquire) && !paused
            ? static_cast<float>(ambient_[ambient_cursor_])*kAmbientGain*ambient_loop_gain_.load(std::memory_order_relaxed) : 0.0F;
        ambient_cursor_ = (ambient_cursor_ + 1) % ambient_.size();
        for (std::size_t loop = 0; loop < extra_ambient_count_; ++loop) {
            const auto& samples = extra_ambient_[loop];
            if (samples.empty()) continue;
            if (ambient_enabled_.load(std::memory_order_relaxed) && !paused)
                mixed += static_cast<float>(samples[extra_ambient_cursor_[loop]]) * kAmbientGain *
                         extra_ambient_gain_[loop].load(std::memory_order_relaxed);
            extra_ambient_cursor_[loop] = (extra_ambient_cursor_[loop] + 1) % samples.size();
        }
        if (!wand_trace_.empty() && wand_drawing_.load(std::memory_order_acquire)) {
            mixed += static_cast<float>(wand_trace_[wand_trace_cursor_]) *
                     kWandTraceGain;
            wand_trace_cursor_ =
                (wand_trace_cursor_ + 1) % wand_trace_.size();
        } else {
            wand_trace_cursor_ = 0;
        }
        auto mix_one_shot = [&mixed](const std::vector<std::int16_t>& source,
                                     std::atomic<std::uint64_t>& cursor,
                                     const float gain) {
            auto position = cursor.load(std::memory_order_acquire);
            if (position == kIdleCursor) return;
            if (position >= source.size()) {
                cursor.store(kIdleCursor, std::memory_order_release);
                return;
            }
            mixed += static_cast<float>(source[static_cast<std::size_t>(position)]) *
                     gain;
            ++position;
            cursor.store(position < source.size() ? position : kIdleCursor,
                         std::memory_order_release);
        };
        mix_one_shot(wand_start_, wand_start_cursor_, kWandStartGain);
        mix_one_shot(spell_cast_, spell_cast_cursor_, kSpellCastGain);
        mix_one_shot(basic_cast_, basic_cast_cursor_, kSpellCastGain);
        const auto incantation_clip = incantation_clip_.load(std::memory_order_acquire);
        mix_one_shot(incantation_clip < dialogue_.size() ? dialogue_[incantation_clip] : incantation_,
                     incantation_cursor_, kIncantationGain);
        mix_one_shot(spell_hit_, spell_hit_cursor_, kSpellHitGain);
        if(!paused&&ambient_enabled_.load(std::memory_order_relaxed)&&bean_sound_index_<dialogue_.size())
            mixed+=static_cast<float>(bean_cue_.NextSample(dialogue_[bean_sound_index_]))*.85F;
        if(!paused&&ambient_enabled_.load(std::memory_order_relaxed)&&card_sound_index_<dialogue_.size())
            mixed+=static_cast<float>(card_cue_.NextSample(dialogue_[card_sound_index_]))*.9F;
        if(card_appearance_index_<dialogue_.size()&&!paused&&ambient_enabled_.load(std::memory_order_relaxed))
            mixed+=static_cast<float>(card_appearance_cue_.NextSample(dialogue_[card_appearance_index_]))*.85F;
        // Every gameplay and world one-shot on the pooled mixer.
        // Paused presentation freezes the voices, as the old effect cursor did.
        const bool world_audible=!paused&&ambient_enabled_.load(std::memory_order_relaxed);
        if(world_audible)mixed+=effects_.NextSample(effect_banks);
        // positional loops.
        for(auto& slot:ambient_slots_){
            const auto loop=slot.loop.load(std::memory_order_relaxed);
            // Change loops only after the old one faded out (no click).
            if(loop!=slot.playing&&slot.current<=0.0005F){slot.playing=loop;slot.cursor=0;slot.current=0;}
            const float target=world_audible&&loop==slot.playing?slot.gain.load(std::memory_order_relaxed):0.0F;
            slot.current+=(target-slot.current)*(1.0F/480.0F);
            if(slot.playing>=world_loops_.size()||world_loops_[slot.playing].empty()||slot.current<=0.00001F)continue;
            const auto& source=world_loops_[slot.playing];
            // SoundPitch: fractional cursor, linear between samples, wrapping at the loop end.
            if(slot.cursor>=static_cast<double>(source.size()))slot.cursor=std::fmod(slot.cursor,static_cast<double>(source.size()));
            const auto at=static_cast<std::size_t>(slot.cursor);
            const auto from=static_cast<float>(source[at]),to=static_cast<float>(source[at+1<source.size()?at+1:0]);
            mixed+=(from+(to-from)*static_cast<float>(slot.cursor-static_cast<double>(at)))*kAmbientGain*slot.current;
            slot.cursor+=slot.pitch.load(std::memory_order_relaxed);
        }
        const auto dialogue_position =
            dialogue_cursor_.load(std::memory_order_acquire);
        if (dialogue_position != kIdleCursor && !paused) {
            const auto dialogue_index =
                dialogue_index_.load(std::memory_order_acquire);
            if (dialogue_index >= dialogue_.size() ||
                dialogue_position >= dialogue_[dialogue_index].size()) {
                dialogue_cursor_.store(kIdleCursor,
                                       std::memory_order_release);
            } else {
                mixed += static_cast<float>(
                    dialogue_[dialogue_index][dialogue_position]) * 0.92F;
                const auto next = dialogue_position + 1U;
                dialogue_cursor_.store(
                    next < dialogue_[dialogue_index].size()
                        ? next : kIdleCursor,
                    std::memory_order_release);
            }
        }
        if (const auto under = under_dialogue_cursor_.load(std::memory_order_acquire); under != kIdleCursor && !paused) {
            const auto line = under_dialogue_index_.load(std::memory_order_acquire);
            const bool live = line < dialogue_.size() && under < dialogue_[line].size();
            if (live) mixed += static_cast<float>(dialogue_[line][under]) * 0.92F;
            under_dialogue_cursor_.store(live && under + 1U < dialogue_[line].size() ? under + 1U : kIdleCursor, std::memory_order_release);
        }
        float left=mixed,right=mixed;
        reverb_.Process(mixed,left,right);  // every sound but the music, as the driver's sample bus
        // A paused presentation freezes the track and its hand-off.
        float music_left=0,music_right=0;
        if(!paused&&music_pump_.Frame(music_,music_left,music_right)){
            const float gain=(dialogue_position!=kIdleCursor?0.16F:0.32F)*music_gain_.load(std::memory_order_relaxed);
            left+=music_left*gain;right+=music_right*gain;
        }
        output[frame * 2] = ClampSample(left);
        output[frame * 2 + 1] = ClampSample(right);
    }
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

}  // namespace hpvr::quest
