#include "Level.hpp"

#include "Collision.hpp"
#include "Random.hpp"

namespace Collector {

    Lens::Vec2 HazardPath::positionAt(float time) const
    {
        const float length = Lens::distance(from, to);
        const float trips = length > 0.0f ? (time * speed) / length + phase : 0.0f;
        return Lens::lerp(from, to, pingPong(trips));
    }

    namespace {

        // Hazards patrol lanes that alternate between running along X and along Z, spread evenly across the arena.
        // The lanes never pass through the centre, where the player starts.
        std::vector<HazardPath> makeHazards(const LevelConfig& config, Random& random)
        {
            std::vector<HazardPath> hazards;
            const float edge = config.halfExtent - 1.0f;
            const float laneRange = config.halfExtent - 2.0f;
            for (int i = 0; i < config.hazards; ++i) {
                const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(config.hazards);
                const float lane = Lens::lerp(-laneRange, laneRange, t);
                HazardPath path;
                const bool alongX = (i % 2) == 0;
                path.from = alongX ? Lens::Vec2{-edge, lane} : Lens::Vec2{lane, -edge};
                path.to = alongX ? Lens::Vec2{edge, lane} : Lens::Vec2{lane, edge};
                path.speed = random.range(config.hazardSpeedMin, config.hazardSpeedMax);
                path.phase = random.range(0.0f, 2.0f);
                hazards.push_back(path);
            }
            return hazards;
        }

        bool farFromAll(const Lens::Vec2& candidate, const std::vector<Lens::Vec2>& others, float spacing)
        {
            for (const Lens::Vec2& other : others) {
                if (Lens::distance(candidate, other) < spacing) return false;
            }
            return true;
        }

        std::vector<Lens::Vec2> makeCoins(const LevelConfig& config, const Lens::Vec2& start, Random& random)
        {
            constexpr int attemptsPerCoin = 200;
            const float limit = config.halfExtent - 1.0f;

            std::vector<Lens::Vec2> coins;
            for (int i = 0; i < config.coins; ++i) {
                Lens::Vec2 candidate;
                for (int attempt = 0; attempt < attemptsPerCoin; ++attempt) {
                    candidate = {random.range(-limit, limit), random.range(-limit, limit)};
                    if (Lens::distance(candidate, start) >= config.startClearance && farFromAll(candidate, coins, config.coinSpacing)) {
                        break;
                    }
                }
                // If the arena is too crowded to honour the spacing, the last candidate is used anyway: a level must
                // always have all its coins.
                coins.push_back(candidate);
            }
            return coins;
        }

    } // namespace

    LevelLayout generateLevel(const LevelConfig& config, uint32_t seed)
    {
        Random random(seed);
        LevelLayout layout;
        layout.halfExtent = config.halfExtent;
        layout.playerStart = {0.0f, 0.0f};
        layout.hazards = makeHazards(config, random);
        layout.coins = makeCoins(config, layout.playerStart, random);
        return layout;
    }

} // Collector
