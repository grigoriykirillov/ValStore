#pragma once

#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

#include "quad_tree.hpp"

namespace valstore::storage::types::geo::detail {

class SearchMatches {
public:
    using Id = QuadTree::Id;

    struct Match {
        Id id;
        double distance;
    };

    SearchMatches(bool ascending, size_t limit) : better_{ascending}, limit_(limit) {}

    void add(Id id, double distance) {
        const Match candidate{id, distance};
        if (!limit_ || matches_.size() < limit_) {
            matches_.push_back(candidate);
            if (matches_.size() == limit_) {
                std::ranges::make_heap(matches_, better_);
            }
            return;
        }

        if (better_(candidate, matches_.front())) {
            std::ranges::pop_heap(matches_, better_);
            matches_.back() = candidate;
            std::ranges::push_heap(matches_, better_);
        }
    }

    [[nodiscard]] bool full() const noexcept {
        return limit_ && matches_.size() == limit_;
    }

    [[nodiscard]] double worst_distance() const noexcept {
        return matches_.front().distance;
    }

    std::vector<Match> finish() && {
        if (full()) {
            std::ranges::sort_heap(matches_, better_);
        } else {
            std::ranges::sort(matches_, better_);
        }

        return std::move(matches_);
    }

private:
    struct Better {
        bool ascending;

        bool operator()(const Match& left, const Match& right) const noexcept {
            if (left.distance == right.distance) return left.id < right.id;
            return ascending ? left.distance < right.distance : left.distance > right.distance;
        }
    };

    Better better_;
    size_t limit_;
    std::vector<Match> matches_;
};

} // namespace valstore::storage::types::geo::detail
