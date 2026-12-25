// Converts the speech, music and sounds of one level to the 48 kHz PCM cache, without ffmpeg.
// The headset setup runs it; the input game files are always read-only.
#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_ambient_audio_plan.h"
#include "hpvr/quest_frontend.h"
#include "hpvr/quest_level_select.h"
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#include "dr_mp3.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
namespace fs = std::filesystem;
using hpvr::wand::Hp1MpegSound;
constexpr unsigned kRate = 48000;

struct Pcm { unsigned rate = 0, channels = 0; std::vector<float> samples; };

Pcm Decode(const std::vector<std::uint8_t>& bytes) {
    Pcm out;
    auto decoder = std::make_unique<drmp3dec>();
    drmp3dec_init(decoder.get());
    std::vector<short> frame(DRMP3_MAX_SAMPLES_PER_FRAME);
    std::size_t offset = 0;
    while (offset < bytes.size()) {
        drmp3dec_frame_info info{};
        const int count = drmp3dec_decode_frame(decoder.get(), bytes.data() + offset,
            static_cast<int>(std::min<std::size_t>(bytes.size() - offset, 1U << 20U)), frame.data(), &info);
        if (info.frame_bytes <= 0) break;
        offset += static_cast<std::size_t>(info.frame_bytes);
        if (count <= 0) continue;
        if (out.rate == 0) { out.rate = static_cast<unsigned>(info.hz); out.channels = static_cast<unsigned>(info.channels); }
        if (static_cast<unsigned>(info.hz) != out.rate || static_cast<unsigned>(info.channels) != out.channels)
            throw std::runtime_error("the sound changes its format inside one clip");
        for (int i = 0; i < count * info.channels; ++i) out.samples.push_back(static_cast<float>(frame[static_cast<std::size_t>(i)]));
    }
    if (out.samples.empty()) throw std::runtime_error("the sound could not be decoded");
    return out;
}

// Windowed-sinc conversion to 48 kHz. The sources are at or below 48 kHz.
std::vector<std::int16_t> Convert(const Pcm& in, unsigned channels) {
    const std::size_t frames = in.samples.size() / in.channels;
    std::vector<float> source(frames * channels);
    for (std::size_t i = 0; i < frames; ++i) {
        const float left = in.samples[i * in.channels];
        const float right = in.samples[i * in.channels + (in.channels - 1U)];
        if (channels == 1) source[i] = in.channels == 1 ? left : (left + right) * 0.5F;
        else { source[i * 2U] = left; source[i * 2U + 1U] = right; }
    }
    unsigned a = kRate, b = in.rate;
    while (b != 0) { const unsigned next = a % b; a = b; b = next; }
    const std::uint64_t up = kRate / a, down = in.rate / a;
    constexpr int kHalf = 24;
    constexpr double kPi = 3.14159265358979323846;
    const double cutoff = in.rate == kRate ? 1.0 : std::min(1.0, static_cast<double>(kRate) / in.rate) * 0.97;
    std::vector<float> filter(static_cast<std::size_t>(up) * kHalf * 2U);
    for (std::size_t phase = 0; phase < up; ++phase) {
        double sum = 0;
        for (int tap = 0; tap < kHalf * 2; ++tap) {
            const double x = tap - (kHalf - 1) - static_cast<double>(phase) / static_cast<double>(up);
            const double sinc = std::abs(x) < 1e-9 ? cutoff : std::sin(kPi * x * cutoff) / (kPi * x);
            const double w = 0.42 + 0.5 * std::cos(kPi * x / kHalf) + 0.08 * std::cos(2 * kPi * x / kHalf);
            const double value = std::abs(x) >= kHalf ? 0 : sinc * w;
            filter[phase * kHalf * 2U + static_cast<std::size_t>(tap)] = static_cast<float>(value);
            sum += value;
        }
        for (int tap = 0; tap < kHalf * 2; ++tap)
            filter[phase * kHalf * 2U + static_cast<std::size_t>(tap)] /= static_cast<float>(sum);
    }
    const std::size_t count = static_cast<std::size_t>((static_cast<std::uint64_t>(frames) * up + down - 1U) / down);
    std::vector<std::int16_t> out(count * channels);
    for (std::size_t i = 0; i < count; ++i) {
        const std::uint64_t position = static_cast<std::uint64_t>(i) * down;
        const auto base = static_cast<std::int64_t>(position / up);
        const float* taps = &filter[static_cast<std::size_t>(position % up) * kHalf * 2U];
        for (unsigned c = 0; c < channels; ++c) {
            float value = 0;
            for (int tap = 0; tap < kHalf * 2; ++tap) {
                const std::int64_t at = base + tap - (kHalf - 1);
                if (at >= 0 && at < static_cast<std::int64_t>(frames))
                    value += source[static_cast<std::size_t>(at) * channels + c] * taps[tap];
            }
            out[i * channels + c] = static_cast<std::int16_t>(std::lrint(std::clamp(value, -32768.0F, 32767.0F)));
        }
    }
    return out;
}

struct Totals { std::size_t planned = 0, written = 0, silent = 0; };

void Store(const fs::path& folder, const Hp1MpegSound& sound, bool stereo, std::set<std::string>& seen, Totals& totals) {
    const std::string key = hpvr::quest::AudioCacheName(sound, stereo);
    if (!seen.insert(key).second) return;
    ++totals.planned;
    const fs::path path = folder / key;
    std::error_code error;
    if (fs::is_regular_file(path, error) && fs::file_size(path, error) > 0) return;  // finished by an earlier level or run
    const auto samples = Convert(Decode(sound.encoded_bytes), stereo ? 2U : 1U);
    if (std::ranges::all_of(samples, [](std::int16_t v) { return v == 0; })) { ++totals.silent; std::cout << "SILENT=" << key << '\n'; }
    fs::path part = path;
    part += ".part";
    {
        std::ofstream file(part, std::ios::binary | std::ios::trunc);
        file.write(reinterpret_cast<const char*>(samples.data()), static_cast<std::streamsize>(samples.size() * sizeof(std::int16_t)));
        file.flush();
        if (!file) throw std::runtime_error("cannot write " + part.string() + " (is the storage full?)");
    }
    fs::rename(part, path);  // a complete file or none
    ++totals.written;
}
}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 4) { std::cerr << "usage: hpvr_quest_prepare_audio <owned-root> <audio-cache> <map id>\n"; return 2; }
        const auto map = std::ranges::find_if(hpvr::quest::kQuestMaps,
            [&](const auto& row) { return row.shipped && std::to_string(row.id) == argv[3]; });
        if (map == std::end(hpvr::quest::kQuestMaps)) throw std::runtime_error("unknown level");
        const fs::path root(argv[1]), folder(argv[2]);
        fs::create_directories(folder);
        auto front = std::make_unique<hpvr::quest::QuestFrontEnd>();
        if (!hpvr::quest::LoadFrontAssets(root, &front->assets, map->id)) throw std::runtime_error(front->assets.error);
        std::set<std::string> seen;
        Totals totals;
        for (const auto& page : front->assets.story) Store(folder, page.voice, false, seen, totals);
        for (const auto& music : front->assets.music) Store(folder, music, true, seen, totals);
        for (const auto& sound : front->assets.gameplay_audio) Store(folder, sound, false, seen, totals);
        std::string error;
        for (const auto& sound : hpvr::quest::AuthoredAmbientMpegLoops(root, map->id, &error)) Store(folder, sound, false, seen, totals);
        if (!error.empty()) throw std::runtime_error(error);
        for (const auto& sound : hpvr::quest::WorldAudioMpegClips(root, map->id, &error)) Store(folder, sound, false, seen, totals);
        if (!error.empty()) throw std::runtime_error(error);
        // The clips of the first scene and the wand are loaded by name, on every level.
        const std::pair<const char*, std::vector<std::string>> named[]{
            {"Sounds/AllDialog.uax", {"111DumbledoreInfo1", "111DumbledoreInfo2", "111DumbledoreInfo3", "111DumbledoreInfo4", "Dumbledore_01"}},
            {"Sounds/Magic_sfx.uax", {"spell_tracing_loop", "wand_ready_loop", "spell_cast", "flipendo_no"}}};
        if (map->id == 0) for (const auto& [package, names] : named) {
            const auto census = hpvr::wand::inspect_hp1_sound_assets(root / package);
            for (const auto& name : names) {
                const auto found = std::ranges::find_if(census.sounds, [&](const auto& sound) { return sound.object_name == name; });
                if (found == census.sounds.end()) throw std::runtime_error("missing sound " + name);
                const auto sound = hpvr::wand::load_hp1_mpeg_sound(root / package, found->sound_reference);
                if (sound.status != hpvr::wand::Hp1ProfileStatus::ok) throw std::runtime_error("unreadable sound " + name);
                Store(folder, sound, false, seen, totals);
            }
        }
        std::cout << "AUDIO=PASS map=" << map->id << " clips=" << totals.planned << " written=" << totals.written
                  << " silent=" << totals.silent << std::endl;
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "ERROR=" << error.what() << std::endl;
        return 1;
    }
}
