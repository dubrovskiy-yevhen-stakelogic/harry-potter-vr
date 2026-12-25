#include "hpvr/quest_quid_commentator.h"

#include "hpvr/hp1_gesture.h"

#include <span>
#include <stdexcept>

namespace hpvr::quest::quidditch {
namespace {

struct EvidenceLines { Comment comment; std::vector<std::string_view> lines; };

// DlgNames per comment slot (identifiers only).
std::vector<EvidenceLines> Evidence() {
    return {
        {Comment::HasQuaffle, {"127Commentary2", "127Commentary6", "127Commentary12", "127Commentary20",
                               "127Commentary4", "127Commentary9", "127Commentary10", "127Commentary21",
                               "127Commentary3", "127Commentary8", "127Commentary11", "127Commentary75",
                               "127Commentary1", "127Commentary5", "127Commentary7", "127Commentary19"}},
        {Comment::Scores, {"127Commentary13", "127Commentary14", "127Commentary15", "127Commentary74"}},
        {Comment::WinsSlyth, {"127Commentary84"}},
        {Comment::WinsAgain, {"127Commentary83"}},
        {Comment::WinsMatch, {"127Commentary82", "QuidCom_1", "QuidCom_4", "QuidCom_3", "QuidCom_5"}},
        {Comment::WinsCup, {"QuidCom_2"}},
        {Comment::TheresTheSnitch, {"127Commentary22", "127Commentary23", "127Commentary24"}},
        {Comment::HereComesSeeker, {"127Commentary98", "127Commentary25", "127Commentary26", "127Commentary27",
                                    "127Commentary100", "127Commentary99", "127Commentary101"}},
        {Comment::ClosingOnSnitch, {"127Commentary28", "127Commentary29", "127Commentary79", "127Commentary80",
                                    "127Commentary81", "127Commentary85", "127Commentary86", "127Commentary95"}},
        {Comment::ClosingOnSnitch2, {"127Commentary96", "127Commentary67", "127Commentary68", "127Commentary106",
                                     "127Commentary107", "127Commentary111", "127Commentary113"}},
        {Comment::ReachingForSnitch, {"127Commentary36", "127Commentary87"}},
        {Comment::MissedSnitch, {"127Commentary30", "127Commentary31", "127Commentary32", "127Commentary33",
                                 "127Commentary34", "127Commentary69", "127Commentary109", "127Commentary78"}},
        {Comment::CaughtSnitch, {"127Commentary37", "127Commentary38", "127Commentary39", "127Commentary40",
                                 "127Commentary41", "127Commentary88"}},
        {Comment::DontGiveUp, {"127Commentary97"}},
        {Comment::BludgerPursuit, {"127Commentary43", "127Commentary47"}},
        {Comment::BludgerPursuitMulti, {"127Commentary49"}},
        {Comment::BludgerMiss, {"127Commentary42", "127Commentary44", "127Commentary45"}},
        {Comment::BludgerHit, {"127Commentary46", "127Commentary48", "127Commentary73", "127Commentary77"}},
        {Comment::HitNearDeath, {"127Commentary52", "127Commentary58", "127Commentary116"}},
        {Comment::HitDying, {"127Commentary50"}},
        {Comment::Dying, {"127Commentary51", "127Commentary53", "127Commentary54", "127Commentary112"}},
        {Comment::Dead, {"127Commentary55", "127Commentary56", "127Commentary57"}},
        {Comment::ReturnToFlight, {"127Commentary59", "127Commentary60", "127Commentary61"}},
        {Comment::KeeperDives, {"127Commentary17", "127Commentary18"}},
        {Comment::Block, {"127Commentary16"}},
        {Comment::Foul, {"127Commentary76"}},
        {Comment::Positive, {"127Commentary104", "127Commentary105", "127Commentary108"}},
        {Comment::SigningOff, {"127Commentary66"}},
    };
}

// Minimal UE1 tagged-property walker used for nested struct defaults.
class Stream {
public:
    explicit Stream(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}
    [[nodiscard]] bool done() const { return at_ >= bytes_.size(); }
    std::uint8_t U8() {
        if (at_ >= bytes_.size()) throw std::runtime_error("truncated property stream");
        return bytes_[at_++];
    }
    std::int32_t Compact() {
        const std::uint8_t first = U8();
        std::int32_t value = first & 0x3F;
        if (first & 0x40) {
            int shift = 6;
            for (unsigned i = 0; i < 4; ++i) {
                const std::uint8_t next = U8();
                value |= static_cast<std::int32_t>(next & 0x7F) << shift;
                shift += 7;
                if (!(next & 0x80)) break;
            }
        }
        return (first & 0x80) ? -value : value;
    }
    std::span<const std::uint8_t> Take(std::size_t count) {
        if (count > bytes_.size() - at_) throw std::runtime_error("property value overruns stream");
        const auto result = bytes_.subspan(at_, count);
        at_ += count;
        return result;
    }

private:
    std::span<const std::uint8_t> bytes_;
    std::size_t at_ = 0;
};

struct RawTag {
    std::uint8_t type = 0;
    std::size_t index = 0;
    std::span<const std::uint8_t> value;
};

// Reads tags until the terminating `None` (the last compact index).
std::vector<RawTag> ReadTags(std::span<const std::uint8_t> bytes) {
    Stream in(bytes);
    std::vector<RawTag> tags;
    while (!in.done()) {
        (void)in.Compact(); // property name
        if (in.done()) break; // that was None
        const std::uint8_t info = in.U8();
        RawTag tag;
        tag.type = info & 0x0F;
        if (tag.type == 10) (void)in.Compact(); // struct name
        std::size_t size = 0;
        switch ((info >> 4) & 7) {
            case 0: size = 1; break;
            case 1: size = 2; break;
            case 2: size = 4; break;
            case 3: size = 12; break;
            case 4: size = 16; break;
            case 5: size = in.U8(); break;
            case 6: { const std::size_t lo = in.U8(); size = lo | (std::size_t(in.U8()) << 8); break; }
            default: {
                std::size_t value = 0;
                for (unsigned b = 0; b < 4; ++b) value |= std::size_t(in.U8()) << (8 * b);
                size = value;
                break;
            }
        }
        if (tag.type != 3 && (info & 0x80)) {
            const std::uint8_t b = in.U8();
            if (!(b & 0x80)) tag.index = b;
            else if ((b & 0xC0) == 0x80) tag.index = (std::size_t(b & 0x7F) << 8) | in.U8();
            else {
                std::size_t value = std::size_t(b & 0x3F) << 24;
                value |= std::size_t(in.U8()) << 16;
                value |= std::size_t(in.U8()) << 8;
                value |= in.U8();
                tag.index = value;
            }
        }
        if (tag.type == 3) size = 0;
        tag.value = in.Take(size);
        tags.push_back(tag);
    }
    return tags;
}

std::string ReadString(std::span<const std::uint8_t> value) {
    Stream in(value);
    const auto count = in.Compact();
    if (count <= 0) return {};
    const auto bytes = in.Take(static_cast<std::size_t>(count));
    std::string text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    while (!text.empty() && text.back() == '\0') text.pop_back();
    return text;
}

bool LooksLikeDlgName(const std::string& text) {
    if (text.empty() || text.size() > 64) return false;
    for (const char c : text)
        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_')) return false;
    return true;
}

std::string ReadInlineString(Stream& in) {
    const auto count = in.Compact();
    if (count == 0) return {};
    if (count < 0) throw std::runtime_error("UTF-16 commentator string not supported");
    const auto bytes = in.Take(static_cast<std::size_t>(count));
    std::string text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    while (!text.empty() && text.back() == '\0') text.pop_back();
    return text;
}

// Class defaultproperties hold HouseDependentCommentInfo in the struct's
// binary layout (verified against owned Hub2.u: 313 bytes for one line):
// CommentInfo = String DlgName, Sound DlgSound (compact index), String
// DlgText, bool (1 byte), float; VarCommentInfo = CommentInfo[8], int,
// bool, float; HouseDependentCommentInfo = VarCommentInfo[4], bool, float.
bool DecodeBinaryComment(std::span<const std::uint8_t> bytes,
                         std::array<std::vector<std::string>, 4>& houses, std::size_t& lines) {
    std::array<std::vector<std::string>, 4> result{};
    std::size_t found = 0;
    try {
        Stream in(bytes);
        for (auto& house : result) {
            std::array<std::string, kMaxCommentVariants> variants{};
            for (auto& variant : variants) {
                variant = ReadInlineString(in);
                (void)in.Compact();          // DlgSound
                (void)ReadInlineString(in);  // DlgText
                (void)in.Take(1 + 4);        // bHasBeenSaid, fTimeLastSaid
            }
            (void)in.Take(4 + 1 + 4);        // Variations, bHasBeenSaid, fTimeLastSaid
            for (auto& variant : variants) {
                if (variant.empty()) break;  // dense from index 0, as retail looks them up
                if (!LooksLikeDlgName(variant)) return false;
                house.push_back(std::move(variant));
                ++found;
            }
        }
        (void)in.Take(1 + 4);
        if (!in.done()) return false;
    } catch (const std::exception&) {
        return false;
    }
    houses = std::move(result);
    lines += found;
    return true;
}

} // namespace

CommentTable FallbackCommentTable() {
    CommentTable table;
    for (const auto& entry : Evidence()) {
        auto& houses = table.variants[static_cast<std::size_t>(entry.comment)];
        for (std::size_t i = 0; i < entry.lines.size(); ++i) {
            auto& house = houses[i < kMaxCommentVariants ? 0 : 1];
            if (house.size() < kMaxCommentVariants) house.emplace_back(entry.lines[i]);
        }
    }
    return table;
}

bool DecodeCommentTable(const std::vector<wand::Hp1ClassDefaultProperty>& defaults, CommentTable& table,
                        std::string* error) {
    CommentTable decoded;
    std::size_t lines = 0;
    try {
        for (const auto& property : defaults) {
            if (Fold(property.name) != "comments" || property.kind != 10) continue;
            const auto comment = static_cast<std::size_t>(std::max<std::int64_t>(0, property.array_index));
            if (comment >= kCommentCount) continue;
            if (DecodeBinaryComment(property.value, decoded.variants[comment], lines)) continue;
            for (const auto& house : ReadTags(property.value)) {
                if (house.type != 10 || house.index >= 4) continue;
                for (const auto& variant : ReadTags(house.value)) {
                    if (variant.type != 10 || variant.index >= kMaxCommentVariants) continue;
                    for (const auto& field : ReadTags(variant.value)) {
                        if (field.type != 7) continue;
                        auto name = ReadString(field.value);
                        if (!LooksLikeDlgName(name)) continue;
                        auto& list = decoded.variants[comment][house.index];
                        if (list.size() <= variant.index) list.resize(variant.index + 1);
                        list[variant.index] = std::move(name);
                        ++lines;
                        break; // DlgName is the first string field
                    }
                }
            }
        }
    } catch (const std::exception& failure) {
        if (error) *error = failure.what();
        return false;
    }
    // Variants are looked up densely from index 0, as in retail.
    for (auto& comment : decoded.variants)
        for (auto& house : comment) {
            const auto hole = std::ranges::find(house, std::string{});
            house.erase(hole, house.end());
        }
    if (lines == 0) {
        if (error) *error = "no commentator DlgNames decoded";
        return false;
    }
    decoded.decoded_from_class = true;
    table = std::move(decoded);
    return true;
}

Commentator::Commentator(CommentTable table, House opponent, DurationLookup duration, std::uint32_t seed)
    : table_(std::move(table)), opponent_(opponent), duration_(std::move(duration)), random_(seed) {}

float Commentator::TimeLeftUntilSafe(bool no_gap, double now) const {
    return static_cast<float>(next_time_ - now) + 0.1F + (no_gap ? kCommentNoGapSeconds : gap_);
}

bool Commentator::HasBeenSaid(Comment comment) const {
    const auto index = static_cast<std::size_t>(comment);
    return index < kCommentCount && said_[index];
}

bool Commentator::Say(Comment comment, Team team, bool no_gap, double now) {
    const auto slot = static_cast<std::size_t>(comment);
    if (comment == Comment::None || slot >= kCommentCount) return false;
    if (now < next_time_ + (no_gap ? kCommentNoGapSeconds : gap_)) return false;
    std::size_t house = 0;
    if (team == Team::Opponent) house = std::min<std::size_t>(static_cast<std::size_t>(opponent_), 3);
    const auto& houses = table_.variants[slot];
    if (houses[house].empty()) {
        if (team != Team::Opponent) return false;
        house = 1;
        if (houses[house].empty()) {
            house = 0;
            if (houses[house].empty()) return false;
        }
    }
    const auto& variants = houses[house];
    auto& states = state_[slot][house];
    std::size_t chosen = 0;
    double oldest = now;
    int tied = 0;
    for (std::size_t v = 0; v < variants.size() && v < kMaxCommentVariants; ++v) {
        if (states[v].said) {
            if (states[v].last < oldest) { chosen = v; oldest = states[v].last; }
        } else {
            ++tied;
            if (random_.FRand() <= 1.0F / static_cast<float>(tied)) { chosen = v; oldest = -1.0; }
        }
    }
    auto& state = states[chosen];
    if (state.said && !(now > state.last + kCommentRepeatLockSeconds)) return false;
    const float seconds = duration_ ? duration_(variants[chosen]) : 2.0F;
    if (!(seconds > 0) || !std::isfinite(seconds)) return false;
    state.said = true;
    state.last = now;
    said_[slot] = true;
    next_time_ = now + seconds;
    gap_ = random_.FRand() * (kCommentMaxGapSeconds - kCommentMinGapSeconds) + kCommentMinGapSeconds;
    queue_.push_back({comment, static_cast<House>(house), variants[chosen], now});
    return true;
}

std::vector<Utterance> Commentator::TakeUtterances() {
    std::vector<Utterance> result;
    result.swap(queue_);
    return result;
}

} // namespace hpvr::quest::quidditch
