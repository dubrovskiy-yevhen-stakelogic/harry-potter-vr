#pragma once

// Lee Jordan commentary scheduler (Hub2.QuidCommentator behaviour summary):
// - 28 comment types x 4 houses x up to 8 variants, resolved by DlgName;
// - house: Gryffindor/Neutral comments use House 0, Opponent comments use
//   the opponent's house, falling back to House 1 (generic opponent) and
//   then House 0; non-opponent comments without House 0 lines fail;
// - variant: a never-said variant (uniformly among never-said ones) wins,
//   otherwise the least recently said; it may not repeat within 45 s;
// - one line at a time; after a line a random 1.0-2.4 s gap, or 0.1 s for
//   callers that ask for no gap;
// - the commentator is spawned by the referee (no placed actor in the map).
// Sound playback is the caller's job: Say() queues the DlgName.

#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_quid_types.h"

#include <functional>
#include <vector>


namespace hpvr::quest::quidditch {

inline constexpr std::size_t kMaxCommentVariants = 8;
inline constexpr float kCommentNoGapSeconds = 0.1F;
inline constexpr float kCommentMinGapSeconds = 1.0F;
inline constexpr float kCommentMaxGapSeconds = 2.4F;
inline constexpr float kCommentRepeatLockSeconds = 45.0F;

struct CommentTable {
    // variants[comment][house] -> DlgNames (at most 8 each).
    std::array<std::array<std::vector<std::string>, 4>, kCommentCount> variants{};
    bool decoded_from_class = false; // false: built-in fallback table
};

// Fallback table: DlgNames per comment, without the house split. Lines are placed in House 0
// (generic) in order, and overflow beyond 8 variants goes to House 1 (generic opponent).
// INFERRED: DecodeCommentTable gives the real table on owned data.
[[nodiscard]] CommentTable FallbackCommentTable();

// Decodes QuidCommentator's `Comments[n]` default properties (struct
// HouseDependentCommentInfo -> House[h] -> Variant[v] -> DlgName). Class
// defaults store the struct in its binary layout (checked on owned Hub2.u);
// a nested tagged-property stream is accepted as a fallback. Neither needs
// the package name table. Returns false when nothing decodes.
bool DecodeCommentTable(const std::vector<wand::Hp1ClassDefaultProperty>& defaults, CommentTable& table,
                        std::string* error = nullptr);

struct Utterance {
    Comment comment = Comment::None;
    House house = House::Gryffindor;
    std::string dialogue; // DlgName, e.g. 127Commentary84
    double time = 0;
};

class CommentSink {
public:
    virtual ~CommentSink() = default;
    virtual bool Say(Comment comment, Team team, bool no_gap, double now) = 0;
    [[nodiscard]] virtual bool HasBeenSaid(Comment comment) const = 0;
    [[nodiscard]] virtual float TimeLeftUntilSafe(bool no_gap, double now) const = 0;
};

class Commentator final : public CommentSink {
public:
    // Returns the line duration in seconds; <= 0 means the line is missing
    // (it is then not said, as in retail when FindDialog fails).
    using DurationLookup = std::function<float(std::string_view dialogue)>;

    Commentator(CommentTable table, House opponent, DurationLookup duration, std::uint32_t seed = 1);

    bool Say(Comment comment, Team team, bool no_gap, double now) override;
    [[nodiscard]] bool HasBeenSaid(Comment comment) const override;
    [[nodiscard]] float TimeLeftUntilSafe(bool no_gap, double now) const override;

    void SetOpponent(House opponent) { opponent_ = opponent; }
    [[nodiscard]] House opponent() const { return opponent_; }
    [[nodiscard]] std::vector<Utterance> TakeUtterances();
    [[nodiscard]] const CommentTable& table() const { return table_; }

private:
    struct VariantState { bool said = false; double last = 0; };
    CommentTable table_;
    House opponent_;
    DurationLookup duration_;
    Random random_;
    std::array<std::array<std::array<VariantState, kMaxCommentVariants>, 4>, kCommentCount> state_{};
    std::array<bool, kCommentCount> said_{};
    double next_time_ = 0;
    float gap_ = 0;
    std::vector<Utterance> queue_;
};

} // namespace hpvr::quest::quidditch
