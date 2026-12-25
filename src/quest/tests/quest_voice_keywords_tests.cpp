// Static checks of the shipped keyword vocabulary against the
// decoder's spell table. No model or microphone is needed; with the pinned
// tokens.txt (argv[4]) every token is also checked against the model alphabet.
#include "hpvr/quest_voice_cast.h"
#include "hpvr/quest_voice_spells.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
unsigned checks = 0;
void Check(bool value, const std::string& message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}
using namespace hpvr::quest;

std::string ReadBytes(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    Check(static_cast<bool>(input), "opens " + path.string());
    std::ostringstream text;
    text << input.rdbuf();
    return text.str();
}
std::vector<std::string> Lines(const std::string& bytes) {
    std::vector<std::string> lines;
    std::istringstream input(bytes);
    for (std::string line; std::getline(input, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
    }
    return lines;
}
std::vector<std::string> Split(const std::string& line) {
    std::vector<std::string> words;
    std::istringstream input(line);
    for (std::string word; input >> word;) words.push_back(word);
    return words;
}

// FIPS 180-4 SHA-256, only to compare against the VOICE-ASSETS.psd1 pin.
std::string Sha256Hex(const std::string& bytes) {
    static constexpr std::array<std::uint32_t, 64> k{
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
        0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
        0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
        0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
    std::array<std::uint32_t, 8> h{0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
                                   0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    std::string data = bytes;
    const std::uint64_t bits = static_cast<std::uint64_t>(bytes.size()) * 8;
    data.push_back(static_cast<char>(0x80));
    while (data.size() % 64 != 56) data.push_back('\0');
    for (int shift = 56; shift >= 0; shift -= 8) data.push_back(static_cast<char>((bits >> shift) & 0xff));
    const auto rotr = [](std::uint32_t x, unsigned n) { return (x >> n) | (x << (32 - n)); };
    for (std::size_t block = 0; block < data.size(); block += 64) {
        std::array<std::uint32_t, 64> w{};
        for (unsigned i = 0; i < 16; ++i)
            for (unsigned b = 0; b < 4; ++b)
                w[i] = (w[i] << 8) | static_cast<unsigned char>(data[block + i * 4 + b]);
        for (unsigned i = 16; i < 64; ++i) {
            const auto s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const auto s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        auto v = h;
        for (unsigned i = 0; i < 64; ++i) {
            const auto s1 = rotr(v[4], 6) ^ rotr(v[4], 11) ^ rotr(v[4], 25);
            const auto choose = (v[4] & v[5]) ^ (~v[4] & v[6]);
            const auto t1 = v[7] + s1 + choose + k[i] + w[i];
            const auto s0 = rotr(v[0], 2) ^ rotr(v[0], 13) ^ rotr(v[0], 22);
            const auto majority = (v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]);
            v = {t1 + s0 + majority, v[0], v[1], v[2], v[3] + t1, v[4], v[5], v[6]};
        }
        for (unsigned i = 0; i < 8; ++i) h[i] += v[i];
    }
    static constexpr char digits[] = "0123456789ABCDEF";
    std::string hex;
    for (const auto word : h)
        for (int shift = 28; shift >= 0; shift -= 4) hex.push_back(digits[(word >> shift) & 15]);
    return hex;
}

struct Path {
    VoiceSpell spell;
    std::vector<std::string> tokens;
};

std::vector<Path> ParseKeywords(const std::string& bytes) {
    std::vector<Path> paths;
    std::set<std::string> seen;
    unsigned line_number = 0;
    for (const auto& line : Lines(bytes)) {
        ++line_number;
        const auto where = "keyword line " + std::to_string(line_number);
        if (line.empty()) continue;
        const auto words = Split(line);
        Check(!words.empty() && words.back().size() > 1 && words.back()[0] == '@', where + " ends with an @LABEL");
        const auto label = words.back().substr(1);
        bool known = false;
        Path path{VoiceSpell::Flipendo, {}};
        for (const auto spell : kVoiceSpells)
            if (VoiceKeywordLabel(spell) == label) { known = true; path.spell = spell; }
        Check(known, where + " labels a voice-castable spell: " + label);
        for (std::size_t i = 0; i + 1 < words.size(); ++i) {
            const auto& word = words[i];
            // '#threshold' and ':boost' are per-path decoder options, not tokens.
            if (word[0] == '#' || word[0] == ':') {
                Check(i + 2 == words.size() || words[i + 1][0] == '#' || words[i + 1][0] == ':',
                      where + " puts path options after its tokens");
                const auto value = std::stod(word.substr(1));
                Check(value > 0 && value < 1.0 + (word[0] == ':' ? 9.0 : 0.0), where + " option is in range");
                continue;
            }
            path.tokens.push_back(word);
        }
        Check(!path.tokens.empty(), where + " has tokens");
        Check(static_cast<std::int32_t>(path.tokens.size()) >= VoiceMinimumKeywordTokens(path.spell),
              where + " can reach the decoder's minimum token count for " + label);
        Check(path.tokens.size() <= 32, where + " fits the decoder's 32-token result bound");
        Check(path.tokens.front().rfind("\xE2\x96\x81", 0) == 0, where + " starts on a word boundary token");
        std::string key;
        for (const auto& token : path.tokens) key += token + ' ';
        Check(seen.insert(key).second, where + " is not a duplicate or a path of another spell");
        paths.push_back(std::move(path));
    }
    return paths;
}

void TestSpellTable() {
    std::set<std::string_view> keywords, labels;
    for (unsigned i = 0; i < kVoiceSpells.size(); ++i) {
        const auto spell = kVoiceSpells[i];
        Check(static_cast<unsigned>(spell) == i, "kVoiceSpells follows VoiceSpell order");
        Check(!VoiceKeyword(spell).empty() && !VoiceKeywordLabel(spell).empty(), "every listed spell is castable");
        keywords.insert(VoiceKeyword(spell));
        labels.insert(VoiceKeywordLabel(spell));
        std::string upper(VoiceKeyword(spell));
        for (auto& c : upper) c = static_cast<char>(c - 'a' + 'A');
        Check(upper == VoiceKeywordLabel(spell), "label is the upper-case keyword");
        Check(VoiceSpokenWords(spell).starts_with(VoiceKeywordLabel(spell)), "the prompt names the keyword it listens for");
        Check(VoiceMinimumKeywordTokens(spell) >= 2, "a single token never casts");
        Check(VoiceMinimumWordSeconds(spell) > 0 && VoiceMaximumWordSeconds(spell) > VoiceMinimumWordSeconds(spell),
              "every spell has a non-empty duration window");
        VoiceCastArm arm{9, true, true, true, true, true, spell};
        Check(UnpackVoiceArm(PackVoiceArm(arm)).spell == spell && VoiceMayListen(arm), "every spell survives transport");
    }
    Check(keywords.size() == kVoiceSpells.size() && labels.size() == kVoiceSpells.size(), "identities are distinct");
    for (unsigned value = static_cast<unsigned>(kVoiceSpells.size()); value < 8; ++value) {
        const auto spell = static_cast<VoiceSpell>(value);
        Check(VoiceKeyword(spell).empty() && VoiceKeywordLabel(spell).empty(), "unassigned ids have no keyword or label");
    }
    for (unsigned value = 0; value < kGestureSpellCount; ++value) {
        const auto gesture = static_cast<GestureSpell>(value);
        const auto voice = VoiceSpellForGesture(gesture);
        Check(voice.has_value() && GestureSpellHasVoice(gesture) && static_cast<unsigned>(*voice) == value,
              "every gesture spell arms the voice keyword with the same id");
    }
    Check(kGestureSpellCount == kVoiceSpells.size(), "gesture and voice spell sets match");
    // spellFastFlip (Lev3_Troll ForceSpellType 13) is spoken as Flipendo.
    Check(VoiceKeyword(VoiceSpell::Flipendo) == "flipendo", "fast Flipendo keeps the Flipendo word");
}

void TestKeywordFile(const std::filesystem::path& file, const std::filesystem::path& tokens_file) {
    const auto paths = ParseKeywords(ReadBytes(file));
    std::map<VoiceSpell, unsigned> per_spell;
    for (const auto& path : paths) ++per_spell[path.spell];
    for (const auto spell : kVoiceSpells)
        Check(per_spell[spell] >= 3, "spell has at least three pronunciation paths: " + std::string(VoiceKeyword(spell)));
    if (tokens_file.empty()) return;
    std::set<std::string> alphabet;
    for (const auto& line : Lines(ReadBytes(tokens_file))) {
        const auto words = Split(line);
        if (words.size() == 2) alphabet.insert(words[0]);
    }
    Check(alphabet.size() > 100, "tokens.txt is the model alphabet");
    for (const auto& path : paths)
        for (const auto& token : path.tokens)
            Check(alphabet.contains(token), "token exists in the pinned model alphabet: " + token);
}

void TestDictionary(const std::filesystem::path& file) {
    for (const auto& line : Lines(ReadBytes(file))) {
        if (line.empty()) continue;
        const auto words = Split(line);
        Check(words.size() >= 2, "dictionary line has a word and phonemes");
        bool known = false;
        for (const auto spell : kVoiceSpells) known |= VoiceKeyword(spell) == words[0];
        Check(known, "dictionary word is a voice keyword: " + words[0]);
        for (std::size_t i = 1; i < words.size(); ++i)
            for (const char c : words[i]) Check(c >= 'A' && c <= 'Z', "phonemes are upper-case ARPAbet");
    }
}

void TestManifest(const std::filesystem::path& manifest, const std::filesystem::path& keywords) {
    const auto expected = "'flipendo.keywords' = '" + Sha256Hex(ReadBytes(keywords)) + "'";
    Check(Sha256Hex("abc") == "BA7816BF8F01CFEA414140DE5DAE2223B00361A396177A9CB410FF61F20015AD", "SHA-256 self check");
    Check(ReadBytes(manifest).find(expected) != std::string::npos,
          "VOICE-ASSETS.psd1 pins the current keyword file (" + expected + ")");
}
}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc < 4) throw std::runtime_error("usage: voice_keywords_tests KEYWORDS DICT VOICE-ASSETS.psd1 [TOKENS]");
        TestSpellTable();
        TestKeywordFile(argv[1], argc > 4 ? argv[4] : "");
        TestDictionary(argv[2]);
        TestManifest(argv[3], argv[1]);
        std::cout << "voice keyword vocabulary: PASS (" << checks << " checks"
                  << (argc > 4 ? ", model alphabet checked" : ", model alphabet not supplied") << ")\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "voice keyword vocabulary: FAIL: " << error.what() << '\n';
        return 1;
    }
}
