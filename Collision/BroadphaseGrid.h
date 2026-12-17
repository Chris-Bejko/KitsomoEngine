#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <utility>
#include <vector>

// Axis-aligned box: min inclusive corner, max exclusive corner.
struct BroadphaseBox
{
    float minX = 0.f;
    float minY = 0.f;
    float maxX = 0.f;
    float maxY = 0.f;
};

// Uniform-grid broadphase. Each box is bucketed into every grid cell it
// touches; only boxes sharing a cell become candidate pairs, and candidates
// are then filtered by an exact box-overlap test. For n colliders spread over
// the world this is ~O(n) instead of the O(n^2) all-pairs loop.
//
// Boxes spanning more than kMaxCellsPerBox cells (huge floors, world bounds)
// are not bucketed; they are tested against every other box instead, so one
// giant collider cannot flood thousands of cells.
class BroadphaseGrid
{
public:
    static constexpr int kMaxCellsPerBox = 64;

    explicit BroadphaseGrid(float cellSize = 128.f) { SetCellSize(cellSize); }

    // Ignored unless > 0. Roughly the size of a typical collider works best.
    void SetCellSize(float size)
    {
        if (size > 0.f && std::isfinite(size))
            cellSize = size;
    }

    float GetCellSize() const { return cellSize; }

    // Index pairs (i < j) whose boxes overlap, each pair once, sorted.
    // Boxes with non-finite or inverted extents are ignored.
    const std::vector<std::pair<std::uint32_t, std::uint32_t>> &FindPairs(const std::vector<BroadphaseBox> &boxes)
    {
        // Emptying buckets (rather than erasing them) avoids reallocating each
        // step. Moving objects keep touching new cells, though, so drop the
        // whole map once stale keys clearly outnumber what is in use.
        if (cells.size() > 4 * boxes.size() + 1024)
            cells.clear();
        for (auto &cell : cells)
            cell.second.clear();
        large.clear();
        candidates.clear();
        pairs.clear();

        for (std::uint32_t i = 0; i < boxes.size(); ++i)
        {
            const BroadphaseBox &b = boxes[i];
            if (!IsValid(b))
                continue;

            const std::int64_t x0 = CellCoord(b.minX), x1 = CellCoord(b.maxX);
            const std::int64_t y0 = CellCoord(b.minY), y1 = CellCoord(b.maxY);

            if ((x1 - x0 + 1) * (y1 - y0 + 1) > kMaxCellsPerBox)
            {
                large.push_back(i);
                continue;
            }

            for (std::int64_t x = x0; x <= x1; ++x)
                for (std::int64_t y = y0; y <= y1; ++y)
                    cells[CellKey(x, y)].push_back(i);
        }

        for (const auto &cell : cells)
        {
            const auto &members = cell.second;
            for (size_t a = 0; a < members.size(); ++a)
                for (size_t b = a + 1; b < members.size(); ++b)
                    candidates.push_back(PairKey(members[a], members[b]));
        }

        for (std::uint32_t big : large)
        {
            for (std::uint32_t i = 0; i < boxes.size(); ++i)
            {
                if (i != big && IsValid(boxes[i]))
                    candidates.push_back(PairKey(big, i));
            }
        }

        // A pair sharing several cells (or two large boxes) appears more than once.
        std::sort(candidates.begin(), candidates.end());
        candidates.erase(std::unique(candidates.begin(), candidates.end()), candidates.end());

        for (std::uint64_t key : candidates)
        {
            const auto i = static_cast<std::uint32_t>(key >> 32);
            const auto j = static_cast<std::uint32_t>(key & 0xFFFFFFFFu);
            if (Overlap(boxes[i], boxes[j]))
                pairs.emplace_back(i, j);
        }

        return pairs;
    }

    static bool Overlap(const BroadphaseBox &a, const BroadphaseBox &b)
    {
        return a.minX < b.maxX && b.minX < a.maxX && a.minY < b.maxY && b.minY < a.maxY;
    }

private:
    static bool IsValid(const BroadphaseBox &b)
    {
        return std::isfinite(b.minX) && std::isfinite(b.minY) && std::isfinite(b.maxX) && std::isfinite(b.maxY) &&
               b.minX <= b.maxX && b.minY <= b.maxY;
    }

    std::int64_t CellCoord(float v) const
    {
        return static_cast<std::int64_t>(std::floor(v / cellSize));
    }

    static std::uint64_t CellKey(std::int64_t x, std::int64_t y)
    {
        return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(x)) << 32) |
               static_cast<std::uint32_t>(y);
    }

    static std::uint64_t PairKey(std::uint32_t a, std::uint32_t b)
    {
        if (a > b)
            std::swap(a, b);
        return (static_cast<std::uint64_t>(a) << 32) | b;
    }

    float cellSize = 128.f;
    std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> cells;
    std::vector<std::uint32_t> large;
    std::vector<std::uint64_t> candidates;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> pairs;
};
