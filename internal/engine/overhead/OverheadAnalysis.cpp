#include "engine/overhead/OverheadAnalysis.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <stdexcept>
#include <vector>

namespace Lens::Internal {

    namespace {

        // A small fixed generator (splitmix64), so the same numbers give the same interval on every machine and standard library.
        class Generator {
        public:
            explicit Generator(uint64_t seed) : state_(seed) {}
            size_t below(size_t limit)
            {
                state_ += 0x9E3779B97F4A7C15ull;
                uint64_t z = state_;
                z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
                z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
                return static_cast<size_t>((z ^ (z >> 31)) % limit);
            }

        private:
            uint64_t state_;
        };

        void checkOptions(const OverheadOptions& options)
        {
            if (options.resamples < 100) throw std::invalid_argument("Overhead: at least 100 resamples are needed for an interval");
            if (!(options.confidence > 0.5 && options.confidence < 1.0)) throw std::invalid_argument("Overhead: the confidence must be between 0.5 and 1");
        }

        double mean(std::span<const double> values)
        {
            return std::accumulate(values.begin(), values.end(), 0.0) / static_cast<double>(values.size());
        }

        // The interval between the (1-c)/2 and (1+c)/2 percentiles of the sorted statistics.
        Interval percentileInterval(std::vector<double>& statistics, double confidence)
        {
            std::sort(statistics.begin(), statistics.end());
            const double tail = (1.0 - confidence) / 2.0;
            const size_t last = statistics.size() - 1;
            const size_t low = static_cast<size_t>(std::floor(tail * static_cast<double>(last)));
            const size_t high = static_cast<size_t>(std::ceil((1.0 - tail) * static_cast<double>(last)));
            return {statistics[low], statistics[high]};
        }

        // Least squares through the points picked by `picks`. False when all the sizes are the same (no slope exists).
        bool leastSquares(std::span<const double> sizes, std::span<const double> overheads, std::span<const size_t> picks, double& slope, double& intercept)
        {
            double sumX = 0.0;
            double sumY = 0.0;
            for (const size_t i : picks) {
                sumX += sizes[i];
                sumY += overheads[i];
            }
            const double count = static_cast<double>(picks.size());
            const double meanX = sumX / count;
            const double meanY = sumY / count;
            double covariance = 0.0;
            double variance = 0.0;
            for (const size_t i : picks) {
                covariance += (sizes[i] - meanX) * (overheads[i] - meanY);
                variance += (sizes[i] - meanX) * (sizes[i] - meanX);
            }
            if (variance <= 0.0) return false;
            slope = covariance / variance;
            intercept = meanY - slope * meanX;
            return true;
        }

        size_t distinctSizes(std::span<const double> sizes)
        {
            std::vector<double> sorted(sizes.begin(), sizes.end());
            std::sort(sorted.begin(), sorted.end());
            return static_cast<size_t>(std::unique(sorted.begin(), sorted.end()) - sorted.begin());
        }

    } // namespace

    OverheadEstimate estimateOverhead(std::span<const double> baseline, std::span<const double> variant, const OverheadOptions& options)
    {
        checkOptions(options);
        if (baseline.size() != variant.size()) throw std::invalid_argument("Overhead: the baseline and the variant must have the same number of rounds");
        if (baseline.size() < 2) throw std::invalid_argument("Overhead: at least 2 rounds of each are needed");
        std::vector<double> differences(baseline.size());
        for (size_t i = 0; i < differences.size(); ++i) differences[i] = variant[i] - baseline[i];
        Generator generator(options.seed);
        std::vector<double> means(options.resamples);
        for (double& resampled : means) {
            double sum = 0.0;
            for (size_t i = 0; i < differences.size(); ++i) sum += differences[generator.below(differences.size())];
            resampled = sum / static_cast<double>(differences.size());
        }
        return {mean(differences), percentileInterval(means, options.confidence), differences.size()};
    }

    double noiseFloor(const OverheadEstimate& sameAgainstSame)
    {
        return std::max(std::abs(sameAgainstSame.interval.low), std::abs(sameAgainstSame.interval.high));
    }

    bool isMeasurable(const OverheadEstimate& estimate, double noise)
    {
        return !estimate.interval.contains(0.0) && std::abs(estimate.mean) > noise;
    }

    ScalingFit fitScaling(std::span<const double> sizes, std::span<const double> overheads, const OverheadOptions& options)
    {
        checkOptions(options);
        if (sizes.size() != overheads.size()) throw std::invalid_argument("Overhead: every size needs an overhead");
        if (sizes.size() < 3 || distinctSizes(sizes) < 2) throw std::invalid_argument("Overhead: a fit needs at least 3 points and 2 different sizes");
        std::vector<size_t> all(sizes.size());
        std::iota(all.begin(), all.end(), size_t{0});
        ScalingFit fit;
        leastSquares(sizes, overheads, all, fit.slope, fit.intercept);

        Generator generator(options.seed);
        std::vector<double> slopes;
        slopes.reserve(options.resamples);
        std::vector<size_t> picks(sizes.size());
        for (size_t round = 0; round < options.resamples; ++round) {
            for (size_t& pick : picks) pick = generator.below(sizes.size());
            double slope = 0.0;
            double intercept = 0.0;
            if (leastSquares(sizes, overheads, picks, slope, intercept)) slopes.push_back(slope); // a resample of one size only has no slope: left out
        }
        fit.slopeInterval = slopes.empty() ? Interval{fit.slope, fit.slope} : percentileInterval(slopes, options.confidence);
        return fit;
    }

    bool scalingMatches(const ScalingFit& fit, CostClass costClass)
    {
        return costClass == CostClass::Linear || fit.slopeInterval.low <= 0.0;
    }

    bool regressedAgainstHistory(double current, double previous, double noise)
    {
        return current - previous > noise;
    }

} // Lens::Internal
