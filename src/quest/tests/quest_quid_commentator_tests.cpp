#include "hpvr/quest_quid_commentator.h"

#include "hpvr/hp1_gesture.h"

#include <iostream>
#include <set>
#include <stdexcept>

namespace {
using namespace hpvr::quest::quidditch;
void Check(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }

// Builds a UE1 tagged property: name index, info byte, [struct name], [size], [index], value.
void Tag(std::vector<std::uint8_t>& out, std::uint8_t type, const std::vector<std::uint8_t>& value, int index = -1) {
    out.push_back(5); // arbitrary name index
    std::uint8_t info = type;
    info |= static_cast<std::uint8_t>(5 << 4); // size in a following byte
    if (index >= 0) info |= 0x80;
    out.push_back(info);
    if (type == 10) out.push_back(7); // struct name index
    out.push_back(static_cast<std::uint8_t>(value.size()));
    if (index >= 0) out.push_back(static_cast<std::uint8_t>(index));
    out.insert(out.end(), value.begin(), value.end());
}
std::vector<std::uint8_t> Str(const std::string& text) {
    std::vector<std::uint8_t> value{static_cast<std::uint8_t>(text.size() + 1)};
    value.insert(value.end(), text.begin(), text.end());
    value.push_back(0);
    return value;
}
} // namespace

int main() {
    try {
        // Fallback table carries the evidence identifiers.
        const auto fallback = FallbackCommentTable();
        Check(fallback.variants[static_cast<std::size_t>(Comment::WinsSlyth)][0].front() == "127Commentary84", "WinsSlyth line");
        Check(fallback.variants[static_cast<std::size_t>(Comment::SigningOff)][0].front() == "127Commentary66", "SigningOff line");
        Check(fallback.variants[static_cast<std::size_t>(Comment::HasQuaffle)][0].size() == 8 &&
              fallback.variants[static_cast<std::size_t>(Comment::HasQuaffle)][1].size() == 8, "16 HasQuaffle lines split 8/8");
        Check(!fallback.decoded_from_class, "fallback is flagged");

        // Gap and repeat lock.
        Commentator c(fallback, House::Slytherin, [](std::string_view) { return 2.0F; }, 3);
        Check(c.Say(Comment::WinsSlyth, Team::Gryffindor, true, 1), "first line said");
        Check(!c.Say(Comment::SigningOff, Team::Gryffindor, true, 2.0), "busy while the 2 s line plays");
        Check(c.Say(Comment::SigningOff, Team::Gryffindor, true, 3.11), "no-gap caller may speak 0.1 s after");
        Check(c.TimeLeftUntilSafe(true, 3.11) > 2.0F, "time left reflects the new line");
        Check(!c.Say(Comment::WinsSlyth, Team::Gryffindor, true, 11), "single variant locked for 45 s");
        Check(c.Say(Comment::WinsSlyth, Team::Gryffindor, true, 47), "repeat allowed after 45 s");
        Check(c.HasBeenSaid(Comment::WinsSlyth) && !c.HasBeenSaid(Comment::Dead), "said flags");
        const auto lines = c.TakeUtterances();
        Check(lines.size() == 3 && lines[0].dialogue == "127Commentary84" && lines[1].dialogue == "127Commentary66", "queued DlgNames");

        // Gapped callers wait 1.0-2.4 s after the line.
        Commentator g(fallback, House::Slytherin, [](std::string_view) { return 1.0F; }, 9);
        Check(g.Say(Comment::Block, Team::Gryffindor, false, 1), "block");
        Check(!g.Say(Comment::Foul, Team::Gryffindor, false, 2.5), "gap >= 1.0 s after the 1 s line");
        Check(g.Say(Comment::Foul, Team::Gryffindor, false, 4.5), "gap <= 2.4 s");

        // Variants: never-said ones first, then least recently said.
        Commentator v(fallback, House::Slytherin, [](std::string_view) { return .5F; }, 11);
        std::set<std::string> distinct;
        for (int i = 0; i < 3; ++i) {
            Check(v.Say(Comment::TheresTheSnitch, Team::Gryffindor, true, 1 + i * 1.0), "variant said");
            distinct.insert(v.TakeUtterances().front().dialogue);
        }
        Check(distinct.size() == 3, "all three variants before any repeat");
        Check(!v.Say(Comment::TheresTheSnitch, Team::Gryffindor, true, 10), "all locked inside 45 s");

        // Opponent fallback: no Slytherin-specific line -> House 1 -> House 0.
        CommentTable opponent;
        opponent.variants[static_cast<std::size_t>(Comment::HereComesSeeker)][0] = {"generic"};
        opponent.variants[static_cast<std::size_t>(Comment::HereComesSeeker)][1] = {"opponent"};
        Commentator o(opponent, House::Slytherin, [](std::string_view) { return 1.0F; });
        Check(o.Say(Comment::HereComesSeeker, Team::Opponent, true, 1) && o.TakeUtterances().front().dialogue == "opponent",
              "opponent falls back to generic opponent house");
        opponent.variants[static_cast<std::size_t>(Comment::HereComesSeeker)][3] = {"slytherin"};
        Commentator s(opponent, House::Slytherin, [](std::string_view) { return 1.0F; });
        Check(s.Say(Comment::HereComesSeeker, Team::Opponent, true, 1) && s.TakeUtterances().front().dialogue == "slytherin",
              "opponent-specific house wins");
        Commentator missing(opponent, House::Slytherin, [](std::string_view) { return 0.0F; });
        Check(!missing.Say(Comment::HereComesSeeker, Team::Gryffindor, true, 1), "missing sound is not said");
        Check(!s.Say(Comment::Dead, Team::Gryffindor, true, 5), "no lines for that comment");

        // Nested struct decoder: Comments[3] -> House[0] -> Variant[0] -> DlgName.
        std::vector<std::uint8_t> info;
        Tag(info, 7, Str("127Commentary84"));
        Tag(info, 7, Str("Display text with spaces"));
        info.push_back(0); // None
        std::vector<std::uint8_t> variants;
        Tag(variants, 10, info, 0);
        variants.push_back(0);
        std::vector<std::uint8_t> house;
        Tag(house, 10, variants, 0);
        house.push_back(0);
        hpvr::wand::Hp1ClassDefaultProperty comments;
        comments.name = "Comments";
        comments.kind = 10;
        comments.array_index = 3;
        comments.value = house;
        CommentTable decoded;
        std::string error;
        Check(DecodeCommentTable({comments}, decoded, &error), error.c_str());
        Check(decoded.decoded_from_class && decoded.variants[3][0].size() == 1 && decoded.variants[3][0][0] == "127Commentary84",
              "decoder finds DlgName and skips display text");
        Check(!DecodeCommentTable({}, decoded), "nothing to decode");

        // Binary class-default layout: House[1].Variant[0] = "QuidCom_2".
        std::vector<std::uint8_t> binary;
        for (int hb = 0; hb < 4; ++hb) {
            for (int vb = 0; vb < 8; ++vb) {
                if (hb == 1 && vb == 0) {
                    const auto name = Str("QuidCom_2");
                    binary.insert(binary.end(), name.begin(), name.end());
                    binary.insert(binary.end(), {0, 0, 0, 0, 0, 0, 0});
                } else {
                    binary.insert(binary.end(), {0, 0, 0, 0, 0, 0, 0, 0});
                }
            }
            binary.insert(binary.end(), {0, 0, 0, 0, 0, 0, 0, 0, 0});
        }
        binary.insert(binary.end(), {0, 0, 0, 0, 0});
        comments.array_index = 6;
        comments.value = binary;
        CommentTable binary_table;
        Check(DecodeCommentTable({comments}, binary_table, &error), error.c_str());
        Check(binary_table.variants[6][1].size() == 1 && binary_table.variants[6][1][0] == "QuidCom_2" &&
              binary_table.variants[6][0].empty(), "binary struct layout decodes per house");

        std::cout << "QUID_COMMENTATOR_TESTS=PASS\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "QUID_COMMENTATOR_TESTS=FAIL " << error.what() << '\n';
        return 1;
    }
}
