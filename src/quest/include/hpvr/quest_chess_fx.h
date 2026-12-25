#pragma once

// Presentation for the wizard chess pieces: retail asset names, animation
// choice per motion, sound cues and the explosion debris (ChessExplo + 6
// chunks). Consumes chess::Controller events; owns no rendering objects.

#include "hpvr/quest_chess.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace hpvr::quest::chess {

// Deterministic xorshift32 so traces and tests are reproducible.
struct Rng {
    std::uint32_t state{0x9e3779b9U};
    std::uint32_t Next() {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    }
    float Unit() { return static_cast<float>(Next() >> 8) / 16777216.0F; }  // [0,1)
    float Range(float lo, float hi) { return lo + (hi - lo) * Unit(); }
};

inline std::string_view KindName(PieceKind kind) {
    switch (kind) {
    case PieceKind::pawn: return "pawn";
    case PieceKind::king: return "king";
    case PieceKind::rook: return "rook";
    case PieceKind::bishop: return "bishop";
    }
    return "pawn";
}

// HPModels.sk{pawn,king,rook,bishop}_{white,black}Mesh / ...Anims.
inline std::string MeshName(PieceIdentity id) {
    return "HPModels.sk" + std::string(KindName(id.kind)) + (id.white ? "_whiteMesh" : "_blackMesh");
}
inline std::string AnimationSetName(PieceIdentity id) {
    return "HPModels.sk" + std::string(KindName(id.kind)) + (id.white ? "_whiteAnims" : "_blackAnims");
}
inline std::string ChunkMeshName(bool white, int index) {
    return std::string(white ? "HProps.ChessWhiteChunk" : "HProps.ChessBlackChunk") +
           static_cast<char>('1' + (index % 3));
}

inline constexpr std::string_view kMoveSound = "HPSounds.Hub5_sfx.chess_piece_move";
inline constexpr std::string_view kExplodeSound = "HPSounds.Hub5_sfx.chess_piece_explode";
inline constexpr std::string_view kAmbientSound = "HPSounds.Hub5_sfx.AMB_chess_room";
inline constexpr std::string_view kExplosionParticle = "HPParticle.ChessExplo";
inline constexpr std::string_view kTrailParticle = "HPParticle.ChessTrail";
inline constexpr std::string_view kSelectSquareProp = "HProps.ChessSelectFlaredSquare";
inline constexpr std::string_view kHelpPopupKey = "ingame_help_25";  // pickup.int; VR text replaces "ARROW KEYS"
inline constexpr std::string_view kStartMusic = "JS_Chess_v3_mx";
inline constexpr std::string_view kEndMusic = "JS_Chess_end_mx";

// One of Hub5_sfx.sword1..13 or swordswipe1..6.
inline std::string ClashSound(Rng& rng) {
    const auto pick = static_cast<int>(rng.Next() % 19U);
    return pick < 13 ? "HPSounds.Hub5_sfx.sword" + std::to_string(pick + 1)
                     : "HPSounds.Hub5_sfx.swordswipe" + std::to_string(pick - 12);
}

inline std::string_view MotionAnimation(PieceMotion motion, bool idle_left) {
    switch (motion) {
    case PieceMotion::moving: return "advance";
    case PieceMotion::attacking:
    case PieceMotion::defending: return "Attack";
    case PieceMotion::idle:
    case PieceMotion::destroyed: break;
    }
    return idle_left ? "gesture_left" : "gesture_right";
}

struct Chunk {
    std::string mesh;
    std::array<float, 3> position{};
    std::array<float, 3> velocity{};
    float age{};
    bool resting{};
};

inline constexpr float kUnrealGravity = -950.0F;

// explode(): 6 chunks (1..3 twice), +50 z, velocity +-200 xy and 50..250 z.
inline std::array<Chunk, 6> SpawnChunks(const std::array<float, 3>& at, bool white, Rng& rng) {
    std::array<Chunk, 6> chunks;
    for (int i = 0; i < 6; ++i) {
        auto& c = chunks[static_cast<std::size_t>(i)];
        c.mesh = ChunkMeshName(white, i);
        c.position = {at[0], at[1], at[2] + 50};
        c.velocity = {rng.Range(-200, 200), rng.Range(-200, 200), rng.Range(50, 250)};
    }
    return chunks;
}

inline void StepChunk(Chunk& c, float seconds, float floor_z) {
    if (!std::isfinite(seconds) || seconds <= 0) return;
    c.age += seconds;
    if (c.resting) return;
    c.velocity[2] += kUnrealGravity * seconds;
    for (int a = 0; a < 3; ++a) c.position[static_cast<std::size_t>(a)] += c.velocity[static_cast<std::size_t>(a)] * seconds;
    if (c.position[2] <= floor_z) {
        c.position[2] = floor_z;
        c.velocity = {};
        c.resting = true;
    }
}

struct AudioCue {
    std::string sound;
    std::array<float, 3> position{};
    friend bool operator==(const AudioCue&, const AudioCue&) = default;
};

struct Burst {
    std::array<float, 3> position{};
    float age{};
};

// Event -> sound / particle / debris bookkeeping.
class Presentation {
public:
    explicit Presentation(std::uint32_t seed = 0x9e3779b9U, float chunk_lifetime = 6.0F,
                          float burst_lifetime = 1.5F)
        : chunk_lifetime_(chunk_lifetime), burst_lifetime_(burst_lifetime) {
        rng_.state = seed ? seed : 1U;
    }

    void Consume(const std::vector<Event>& events, const Controller& controller) {
        const auto& pieces = controller.pieces();
        if (idle_left_.size() != pieces.size()) idle_left_.assign(pieces.size(), true);
        if (trail_.size() != pieces.size()) trail_.assign(pieces.size(), false);
        for (const auto& e : events) {
            const bool has_piece = e.piece >= 0 && static_cast<std::size_t>(e.piece) < pieces.size();
            switch (e.kind) {
            case EventKind::piece_move:
                audio_.push_back({std::string(kMoveSound), e.position});
                if (has_piece) trail_[static_cast<std::size_t>(e.piece)] = true;
                break;
            case EventKind::piece_arrived:
                if (has_piece) trail_[static_cast<std::size_t>(e.piece)] = false;
                break;
            case EventKind::clash: audio_.push_back({ClashSound(rng_), e.position}); break;
            case EventKind::piece_explode:
                if (!has_piece) break;
                audio_.push_back({std::string(kExplodeSound), e.position});
                bursts_.push_back({e.position, 0});
                for (auto& c : SpawnChunks(e.position, pieces[static_cast<std::size_t>(e.piece)].setup.id.white, rng_))
                    chunks_.push_back(std::move(c));
                trail_[static_cast<std::size_t>(e.piece)] = false;
                break;
            default: break;
            }
        }
    }

    void Advance(float seconds, float floor_z) {
        for (auto& c : chunks_) StepChunk(c, seconds, floor_z);
        std::erase_if(chunks_, [this](const Chunk& c) { return c.age > chunk_lifetime_; });
        for (auto& b : bursts_) b.age += std::isfinite(seconds) && seconds > 0 ? seconds : 0;
        std::erase_if(bursts_, [this](const Burst& b) { return b.age > burst_lifetime_; });
    }

    // Idle loops alternate gesture_left / gesture_right at random on AnimEnd.
    void OnIdleAnimationEnd(int piece) {
        if (piece >= 0 && static_cast<std::size_t>(piece) < idle_left_.size())
            idle_left_[static_cast<std::size_t>(piece)] = (rng_.Next() & 1U) != 0;
    }
    [[nodiscard]] std::string_view Animation(const Controller& controller, int piece) const {
        const auto& actor = controller.pieces()[static_cast<std::size_t>(piece)];
        const bool left = static_cast<std::size_t>(piece) >= idle_left_.size() || idle_left_[static_cast<std::size_t>(piece)];
        return MotionAnimation(actor.motion, left);
    }
    [[nodiscard]] bool Trail(int piece) const {
        return piece >= 0 && static_cast<std::size_t>(piece) < trail_.size() && trail_[static_cast<std::size_t>(piece)];
    }

    [[nodiscard]] std::vector<AudioCue> DrainAudio() { return std::exchange(audio_, {}); }
    [[nodiscard]] const std::vector<Chunk>& chunks() const { return chunks_; }
    [[nodiscard]] const std::vector<Burst>& bursts() const { return bursts_; }
    void Reset() {
        chunks_.clear();
        bursts_.clear();
        audio_.clear();
        idle_left_.clear();
        trail_.clear();
    }

private:
    Rng rng_{};
    float chunk_lifetime_{};
    float burst_lifetime_{};
    std::vector<AudioCue> audio_;
    std::vector<Chunk> chunks_;
    std::vector<Burst> bursts_;
    std::vector<bool> idle_left_;
    std::vector<bool> trail_;
};

}  // namespace hpvr::quest::chess
