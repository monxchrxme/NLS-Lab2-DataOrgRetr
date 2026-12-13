#pragma once

#include <cassert>
#include <concepts>
#include <cstddef>
#include <functional>
#include <utility>

template <typename Sequence, typename Compare>
requires requires(Sequence& values, std::size_t index) {
    { values.size() } -> std::convertible_to<std::size_t>;
    std::swap(values[index], values[index]);
    requires std::strict_weak_order<const Compare&, decltype(values[index]), decltype(values[index])>;
}
void sift_down(Sequence& values, std::size_t root, std::size_t count, const Compare& compare) {
    assert(count <= static_cast<std::size_t>(values.size()));
    // Test for a child before calculating its index, including for very large heaps
    while (root < count / 2) {
        auto child = 2 * root + 1;
        
        if (child + 1 < count && compare(values[child], values[child + 1])) 
            ++child;

        if (!compare(values[root], values[child])) 
            break;

        std::swap(values[root], values[child]);
        root = child;
    }
}

template <typename Sequence, typename Compare = std::less<>>
requires requires(Sequence& values, const Compare& compare) {
    sift_down(values, std::size_t{}, std::size_t{}, compare);
}
void heap_sort(Sequence& values, const Compare& compare = {}) {
    const std::size_t count = values.size();

    for (auto i = count / 2; i > 0; --i) {
        sift_down(values, i - 1, count, compare);
    }

    for (auto end = count; end > 1; --end) {
        std::swap(values[0], values[end - 1]);
        sift_down(values, 0, end - 1, compare);
    }
}
