#include "quad_tree.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <utility>

namespace valstore::storage::types::geo::detail {

size_t QuadTree::Cell::quadrant(Point point) const noexcept {
    const size_t east = point.longitude.value() >= longitude;
    const size_t north = point.latitude.value() >= latitude;
    return 2 * north + east;
}

QuadTree::Cell QuadTree::Cell::child(size_t quadrant) const noexcept {
    const double x = longitude + ((quadrant & 1) ? width : -width) / 4;
    const double y = latitude + ((quadrant & 2) ? height : -height) / 4;
    return {x, y, width / 2, height / 2};
}

bool QuadTree::Cell::intersects(const Bounds& bounds) const noexcept {
    if (latitude + height / 2 < bounds.south || latitude - height / 2 > bounds.north) {
        return false;
    }

    const double difference = std::abs(longitude - bounds.center.longitude.value());
    const double longitude_delta = std::min(difference, 360 - difference);
    if (longitude_delta > width / 2 + bounds.half_width) return false;
    if (bounds.inner_angle == 0) return true;

    const double latitude_span = std::abs(latitude - bounds.center.latitude.value()) + height / 2;
    const double longitude_span = longitude_delta + width / 2;
    const double path_via_parallel = latitude_span + longitude_span * bounds.latitude_cosine;
    return path_via_parallel >= bounds.inner_angle;
}

QuadTree::Id QuadTree::insert(Point point) {
    const Id id = points_.size();
    points_.push_back({point, 0});

    place(id, 0, {}, 0);
    return id;
}

void QuadTree::place(Id id, size_t node, Cell cell, size_t depth) {
    if (!nodes_[node].first_child) {
        auto& ids = nodes_[node].ids;
        if (ids.size() < kBucketSize || depth == kMaxDepth) {
            points_[id].position = ids.size();
            ids.push_back(id);
            return;
        }

        auto previous = std::move(ids);
        nodes_[node].first_child = nodes_.size();
        nodes_.resize(nodes_.size() + 4);

        for (Id old : previous) {
            place(old, node, cell, depth);
        }
    }

    const size_t quadrant_index = cell.quadrant(at(id));
    place(id, nodes_[node].first_child + quadrant_index, cell.child(quadrant_index), depth + 1);
}

void QuadTree::update(Id id, Point point) {
    const auto previous = at(id);
    if (previous.longitude == point.longitude && previous.latitude == point.latitude) {
        return;
    }

    size_t node = 0;
    Cell cell;
    bool same_leaf = true;
    while (nodes_[node].first_child) {
        const size_t quadrant_index = cell.quadrant(at(id));
        if (cell.quadrant(point) != quadrant_index) {
            same_leaf = false;
        }

        node = nodes_[node].first_child + quadrant_index;
        cell = cell.child(quadrant_index);
    }

    points_[id].point = point;
    if (same_leaf) return;

    auto& ids = nodes_[node].ids;
    const size_t position = points_[id].position;
    assert(position < ids.size() && ids[position] == id);

    const Id last = ids.back();
    ids[position] = last;
    points_[last].position = position;
    ids.pop_back();

    const size_t previous_size = nodes_.size();
    place(id, 0, {}, 0);

    if (nodes_.size() > previous_size && nodes_.size() > points_.size() + 4 * kMaxDepth) {
        nodes_ = std::vector<Node>(1);
        for (Id member = 0; member < points_.size(); ++member) {
            place(member, 0, {}, 0);
        }
    }
}

size_t QuadTree::bytes() const noexcept {
    return points_.size() * (sizeof(Point) + sizeof(Id)) + nodes_.size() * sizeof(Node);
}

} // namespace valstore::storage::types::geo::detail
