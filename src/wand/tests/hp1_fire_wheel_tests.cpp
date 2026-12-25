// SPARK_Wheel FireTextures (hp1_fire_wheel.h). The reference values come from stepping
// through the instruction listing of the retail Fire.dll (RedrawSparks and both blur paths) with the
// same random table; the sparks of that reference are made up, so nothing retail is stored here.
// With the owned install root as argument the four cauldron textures of HPParticle.u are read too.
#include "../src/hp1_fire_wheel.h"
#include "hpvr/hp1_gesture.h"
#include "hpvr/hp1_package_linker.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

namespace {
using namespace hpvr::wand;
using namespace hpvr::wand::detail;

int checks = 0;
void Check(bool value, const std::string& message) { ++checks; if (!value) throw std::runtime_error(message); }

std::uint32_t Crc(const void* data, std::size_t size) {
    std::uint32_t crc = 0xffffffffU;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= static_cast<const std::uint8_t*>(data)[i];
        for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1U) ^ ((crc & 1U) ? 0xEDB88320U : 0U);
    }
    return ~crc;
}

// The random table of Fire.dll, filled from a linear congruential generator as msvcrt rand() does.
struct RetailRandom {
    std::array<std::uint8_t, 256> table{};
    std::uint32_t at{};
    RetailRandom() { std::uint32_t seed = 1; for (auto& b : table) { seed = seed * 214013U + 2531011U; b = static_cast<std::uint8_t>(seed >> 16U); } }
    std::uint32_t operator()() {
        std::uint32_t value{}, target{};
        std::memcpy(&value, table.data() + ((at + 0x80U) & 0xFCU), 4);
        at = (at + 4U) & 0xFCU;
        std::memcpy(&target, table.data() + at, 4);
        target ^= value;
        std::memcpy(table.data() + at, &target, 4);
        return value;
    }
};
struct Reference { int step; std::size_t sparks; std::uint32_t heat, list; };

FireSource Made() { return {32, 32, 100, false, {{26, 240, 11, 20, 40, 30, 24, 190}, {26, 255, 3, 30, 200, 96, 16, 60}}}; }

void Compare(const std::string& name, const FireSource& source, std::size_t limit, std::initializer_list<Reference> references) {
    WheelFire<RetailRandom> fire(source, limit, {});
    int step = 0;
    for (const auto& r : references) {
        for (; step < r.step; ++step) fire.Step();
        Check(fire.sparks().size() == r.sparks && Crc(fire.sparks().data(), fire.sparks().size() * sizeof(FireSpark)) == r.list,
              name + ": retail spark list at step " + std::to_string(r.step));
        Check(Crc(fire.heat().data(), fire.heat().size()) == r.heat, name + ": retail heat at step " + std::to_string(r.step));
    }
}

void Rule() {
    static_assert(sizeof(FireSpark) == 8);
    Compare("made", Made(), 512, {{1, 4, 0x284e111f, 0x4fe3ee08}, {2, 6, 0x50b1e471, 0x7d0de80f}, {50, 82, 0xd718cf4d, 0x8eeddb13},
        {97, 128, 0xf34bcbeb, 0xe3347017}, {98, 128, 0x7e7b488b, 0xba2a744d}, {150, 130, 0x1f875a5a, 0x09aaad97}, {300, 130, 0x5b112214, 0xac93ea8a}});
    Check(WheelSine(0) == 0 && WheelSine(64) == 127 && WheelSine(128) == -1 && WheelSine(192) == -128, "sine table ends");
    Check(WheelCooled(1020, 255) == 255 && WheelCooled(0, 255) == 1 && WheelCooled(400, 100) == 91 && WheelCooled(20, 100) == 0, "cooling table");
    Check(WheelFrameRate(30) == 30 && WheelFrameRate(0) == 60 && WheelFrameRate(100) == 60, "frame rate");
}

void Loop() {
    const auto source = Made();
    Check(WheelPeriod(source) == 32, "period of C = 24 and 16");
    const auto loop = SimulateWheelLoop(source, 512);
    Check(loop.size() == 32 && loop.front().size() == 1024, "one image per step");
    Check(loop == SimulateWheelLoop(source, 512), "deterministic");
    Check(loop[0] != loop[16], "the picture moves");
    auto other = source;
    other.sparks[0].type = 4;
    Check(SimulateWheelLoop(other, 512).empty(), "other sparks are refused");
    other = source; other.rising = true;
    Check(SimulateWheelLoop(other, 512).empty(), "a rising fire is refused");
    other = source; other.sparks[0].x = 32;
    Check(SimulateWheelLoop(other, 512).empty(), "a spark outside the picture is refused");
    other = source; other.sparks[0].c = 1;
    Check(SimulateWheelLoop(other, 512).empty(), "a 256 step loop is refused");
}

// The loop is as bright as the rolling retail rule: inside the range of its 32-step windows.
void Brightness() {
    const auto mean = [](const std::vector<std::uint8_t>& heat) { return std::accumulate(heat.begin(), heat.end(), 0.0) / static_cast<double>(heat.size()); };
    const FireSource three{32, 32, 150, false, {{26, 250, 12, 13, 60, 90, 16, 220}, {26, 250, 19, 12, 150, 90, 16, 220}, {26, 250, 16, 20, 230, 90, 16, 220}}};
    for (const auto& source : {Made(), three}) {
        WheelFire<RetailRandom> retail(source, 1024, {});
        for (int i = 0; i < 320; ++i) retail.Step();
        double low = 255, high = 0, loop = 0;
        for (int window = 0; window < 100; ++window) {
            double sum = 0;
            for (int i = 0; i < 32; ++i) { retail.Step(); sum += mean(retail.heat()) / 32; }
            low = std::min(low, sum); high = std::max(high, sum);
        }
        for (const auto& image : SimulateWheelLoop(source, 1024)) loop += mean(image) / 32;
        Check(loop > low && loop < high, "loop heat " + std::to_string(loop) + " outside retail " + std::to_string(low) + ".." + std::to_string(high));
    }
}

void Owned(const std::filesystem::path& root, const char* dump) {
    const auto package = root / "System/HPParticle.u";
    const auto table = inspect_hp1_package_link_table(package);
    Check(table.status == Hp1ProfileStatus::ok, "owned HPParticle.u");
    int found = 0;
    for (const auto& e : table.exports) {
        if (e.qualified_class_name != "Fire.FireTexture" || e.object_path.empty()) continue;
        const auto& name = e.object_path.back();
        const auto fire = load_hp1_fire_wheel(package, e.reference);
        const bool wanted = name == "spin" || name == "SpinV" || name == "SpinO" || name == "SpinG" || name == "SpinB";
        if (!wanted) continue;
        ++found;
        Check(fire.status == Hp1ProfileStatus::ok, name + ": " + fire.error);
        Check(fire.width == 32 && fire.height == 32 && fire.frame_count == 32 && fire.rgba8.size() == 32U * 32 * 4 * 32, name + " size");
        Check(fire.frame_rate == (name == "spin" ? 15.0F : 30.0F), name + " rate");
        std::uint64_t red = 0, green = 0, blue = 0, edge = 0;
        for (std::size_t i = 0; i < fire.rgba8.size(); i += 4) {
            red += fire.rgba8[i]; green += fire.rgba8[i + 1]; blue += fire.rgba8[i + 2];
            const auto x = i / 4 % 32, y = i / 128 % 32;
            if (x == 0 || y == 0 || x == 31 || y == 31) edge = std::max<std::uint64_t>(edge, std::max({fire.rgba8[i], fire.rgba8[i + 1], fire.rgba8[i + 2]}));
        }
        // Seam: the step from the last image to the first is no larger than the others.
        const auto change = [&](std::size_t a, std::size_t b) {
            std::uint64_t sum = 0;
            for (std::size_t i = 0; i < 4096; ++i) sum += static_cast<std::uint64_t>(std::abs(int(fire.rgba8[a * 4096 + i]) - int(fire.rgba8[b * 4096 + i])));
            return sum;
        };
        std::uint64_t largest = 0;
        for (std::size_t f = 0; f + 1 < 32; ++f) largest = std::max(largest, change(f, f + 1));
        std::printf("owned %s: mean rgb %.1f %.1f %.1f edge=%llu step=%llu seam=%llu\n", name.c_str(), red / 32768.0, green / 32768.0, blue / 32768.0,
            static_cast<unsigned long long>(edge), static_cast<unsigned long long>(largest), static_cast<unsigned long long>(change(31, 0)));
        Check(change(31, 0) <= largest * 5 / 4, name + " loops without a jump");
        if (name == "SpinG") Check(green > red && green > blue, "SpinG is green");
        // Their palettes are straight ramps of the heat; the bounds are the 32-step windows of a long run of the retail rule.
        const auto within = [&](std::uint64_t channel, double low, double high) { Check(channel / 32768.0 > low && channel / 32768.0 < high, name + " brightness"); };
        if (name == "SpinV") within(red, 98.6, 116.3);
        if (name == "SpinO") within(red, 68.8, 82.3);
        if (name == "SpinG") within(green, 68.1, 80.4);
        if (dump) std::ofstream(std::filesystem::path(dump) / (name + ".rgba"), std::ios::binary).write(reinterpret_cast<const char*>(fire.rgba8.data()), static_cast<std::streamsize>(fire.rgba8.size()));
    }
    Check(found == 5, "owned spin, SpinV, SpinO, SpinG, SpinB");
}
}  // namespace

int main(int argc, char** argv) {
    try {
        Rule();
        Loop();
        Brightness();
        if (argc > 1) Owned(argv[1], argc > 2 ? argv[2] : nullptr);
    } catch (const std::exception& error) {
        std::printf("HP1_FIRE_WHEEL=FAIL %s\n", error.what());
        return 1;
    }
    std::printf("HP1_FIRE_WHEEL=PASS checks=%d\n", checks);
    return 0;
}
