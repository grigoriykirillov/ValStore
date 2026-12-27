#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "database/storage/values/geo/coordinates/coordinates.hpp"

namespace valstore::storage::types::geo::detail {

struct Bounds {
    Point center;
    double half_width;
    double south;
    double north;
    double latitude_cosine;
    double inner_angle = 0;
    bool farthest_first = false;

    [[nodiscard]] bool contains(Point point) const noexcept {
        if (point.latitude.value() < south || point.latitude.value() > north) {
            return false;
        }

        const double difference = std::abs(point.longitude.value() - center.longitude.value());
        return std::min(difference, 360 - difference) <= half_width;
    }
};

class QuadTree {
public:
    using Id = size_t;

    Id insert(Point point);
    void update(Id id, Point point);

    [[nodiscard]] Point at(Id id) const noexcept { return points_[id].point; }
    [[nodiscard]] size_t bytes() const noexcept;

    template <typename Visitor>
    void visit_candidates(const Bounds& bounds, Visitor visit) const {
        visit_cell(bounds, 0, {}, visit);
    }

private:
    struct Cell {
        double longitude = 0;
        double latitude = 0;
        double width = 360;
        double height = 180;

        size_t quadrant(Point point) const noexcept;
        Cell child(size_t quadrant) const noexcept;
        bool intersects(const Bounds& bounds) const noexcept;
    };

    struct Node {
        size_t first_child = 0;
        std::vector<Id> ids;
    };

    struct IndexedPoint {
        Point point;
        size_t position;
    };

    static constexpr size_t kBucketSize = 32;
    static constexpr size_t kMaxDepth = 20;

    std::vector<IndexedPoint> points_;
    std::vector<Node> nodes_{1};

    void place(Id id, size_t node, Cell cell, size_t depth);

    template <typename Visitor>
    void visit_cell(const Bounds& bounds, size_t node, Cell cell, Visitor& visit) const {
        const auto& current = nodes_[node];
        if (!current.first_child) {
            for (Id id : current.ids) {
                const auto point = at(id);
                if (bounds.contains(point)) {
                    visit(id, point);
                }
            }

            return;
        }

        const size_t nearest = cell.quadrant(bounds.center);
        const size_t first = bounds.farthest_first ? 3 - nearest : nearest;
        for (size_t offset = 0; offset < 4; ++offset) {
            const size_t quadrant = first ^ offset;
            const auto child = cell.child(quadrant);
            if (child.intersects(bounds)) {
                visit_cell(bounds, current.first_child + quadrant, child, visit);
            }
        }
    }
};

} // namespace valstore::storage::types::geo::detail
