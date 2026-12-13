#pragma once

#include <algorithm>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <functional>
#include <numbers>
#include <optional>

enum class SplitMode { 
    half, 
    golden_section, 
    custom 
};

struct SplitPolicy {
    SplitMode mode{SplitMode::half};
    int left{1};
    int right{1};

    [[nodiscard]] bool valid() const noexcept {
        switch (mode) {
        case SplitMode::half:
            return true;
        case SplitMode::golden_section: 
            return true;
        case SplitMode::custom: 
            return left >= 1 && left <= 1000 
                && right >= 1 && right <= 1000;
        }
        return false;
    }
};

struct SearchBounds {
    std::size_t first{};
    std::size_t last{};
    bool operator==(const SearchBounds&) const = default;
};

// Internal algorithms require a checked policy and a nonempty interval
[[nodiscard]] inline std::size_t search_split(
        std::size_t first, 
        std::size_t last,
        const SplitPolicy& policy = {}
    ) {
    assert(first < last && policy.valid());
    const auto count = last - first;

    if (policy.mode == SplitMode::half) 
        // Same as "return (first + last) / 2;"
        return first + count / 2;

    if (policy.mode == SplitMode::custom) {
        const auto left = static_cast<std::size_t>(policy.left);
        const auto total = left + static_cast<std::size_t>(policy.right);

        // Same as "return first + count * left / total"
        return first + (count / total) * left + ((count % total) * left) / total;
    }

    // For golden section 
    const auto offset = static_cast<std::size_t>(
        static_cast<long double>(count) * (2.0L - std::numbers::phi_v<long double>)
    );
    return first + std::min(offset, count - 1);
}

template <typename Predicate>
requires std::predicate<Predicate, std::size_t>
[[nodiscard]] std::size_t search_partition_point(
        std::size_t count, 
        Predicate predicate,
        const SplitPolicy& policy = {}
    ) {
    assert(policy.valid());
    std::size_t first = 0;

    while (count > 0) {
        const auto position = search_split(first, first + count, policy);
        const auto step = position - first;

        if (predicate(position)) {
            first = position + 1;
            count -= step + 1;
        } else {
            count = step;
        }
    }
    return first;
}

template <typename Sequence, typename Key, typename Compare = std::less<>>
[[nodiscard]] std::size_t search_lower_bound(
        const Sequence& values, 
        const Key& key,
        const SplitPolicy& policy = {}, 
        const Compare& compare = {}
    ) {    
    return search_partition_point(
        values.size(), 
        [&](std::size_t i) { return compare(values[i], key); }, 
        policy
    );
}

template <typename Sequence, typename Key, typename Compare = std::less<>>
[[nodiscard]] std::size_t search_upper_bound(
        const Sequence& values, 
        const Key& key,
        const SplitPolicy& policy = {}, 
        const Compare& compare = {}
    ) {
    return search_partition_point(
        values.size(), 
        [&](std::size_t i) { return !compare(key, values[i]); }, 
        policy
    );
}

template <typename Sequence, typename Key, typename Compare = std::less<>>
[[nodiscard]] SearchBounds search_equal_range(
        const Sequence& values, 
        const Key& key,
        const SplitPolicy& policy = {}, 
        const Compare& compare = {}
    ) {
    return {
        search_lower_bound(values, key, policy, compare), 
        search_upper_bound(values, key, policy, compare)
    };
}

template <typename Sequence, typename Key, typename Compare = std::less<>>
[[nodiscard]] std::optional<std::size_t> search_exact(
        const Sequence& values, 
        const Key& key,
        const SplitPolicy& policy = {}, 
        const Compare& compare = {}
    ) {
    const auto position = search_lower_bound(values, key, policy, compare);

    if (position == values.size() || compare(key, values[position])) 
        return std::nullopt;

    return position;
}
