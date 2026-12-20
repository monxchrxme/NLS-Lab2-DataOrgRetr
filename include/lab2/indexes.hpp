#pragma once

#include "sorted_sequence.hpp"
#include <tree_lab/search_tree.hpp>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <functional>
#include <optional>
#include <utility>
#include <concepts>
#include <stdexcept>

using Positions = DynamicArray<std::size_t>;

template <typename Key>
class TreeIndex {
    SearchTree<Key, Positions> tree_;

public:
    using Compare = typename SearchTree<Key, Positions>::Compare;
    TreeIndex() requires std::default_initializable<SearchTree<Key, Positions>> = default;
    explicit TreeIndex(Compare compare) : tree_(std::move(compare)) {}

    template <typename Sequence, typename GetKey>
    void build(const Sequence& records, GetKey get_key) {
        SearchTree<Key, Positions> next(tree_.key_comp());

        for (std::size_t i = 0; i < records.size(); ++i) {
            Key key = get_key(records[i]);

            if (auto positions = next.find_value(key)) {
                positions->get().push_back(i);
            }
            else {
                [[maybe_unused]] const bool inserted = next.insert({std::move(key), Positions{i}});
                assert(inserted);
            }
        }
        next.rebalance();
        tree_.swap(next);
    }

    [[nodiscard]] Positions exact(const Key& key) const {
        const auto positions = tree_.find_value(key);

        return positions ? positions->get() : Positions{};
    }

    [[nodiscard]] Positions range(const Key& low, const Key& high) const {
        const auto& compare = tree_.key_comp();
        assert(!compare(high, low));
        Positions result;

        for (const auto& entry : tree_.values(TraversalOrder::left_root_right)) {
            if (compare(entry.key, low)) 
                continue;

            if (compare(high, entry.key)) 
                break;

            for (const auto position : entry.value) {
                result.push_back(position);
            }
        }
        return result;
    }
    [[nodiscard]] auto entries() const & { return tree_.values(TraversalOrder::left_root_right); }
    auto entries() const && = delete;
    void clear() noexcept { tree_.clear(); }
    std::size_t unique_keys() const noexcept { return tree_.size(); }
    
    [[nodiscard]] std::optional<std::size_t> height() const {
        if (tree_.empty()) 
            return std::nullopt;

        std::size_t maximum = 0;
        tree_.for_each_node(
            [&](const auto&, std::size_t depth, TreeBranch) { 
                maximum = std::max(maximum, depth); 
            }
        );

        return maximum;
    }
};

template <typename Key>
class SortedIndex {
public:
    using Compare = std::function<bool(const Key&, const Key&)>;

private:
    using Record = Entry<Key, std::size_t>;
    struct EntryCompare {
        Compare compare;
        bool operator()(const Record& a, const Record& b) const {
            if (compare(a.key, b.key)) 
                return true;

            if (compare(b.key, a.key)) 
                return false;

            return a.value < b.value;
        }
        bool operator()(const Record& a, const Key& b) const { return compare(a.key, b); }
        bool operator()(const Key& a, const Record& b) const { return compare(a, b.key); }
    };
    SortedSequence<Record> entries_;

    // The sequence owns the sole comparator; every construction preserves this target type
    const EntryCompare& entry_comp() const {
        const auto* compare = entries_.key_comp().template target<EntryCompare>();
        assert(compare);
        
        return *compare;
    }
    Positions collect(std::size_t first, std::size_t last) const {
        Positions result(last - first);

        for (auto i = first; i < last; ++i) {
            result.push_back(entries_[i].value);
        }

        return result;
    }
public:
    SortedIndex() requires std::predicate<std::less<>, const Key&, const Key&>
        : SortedIndex(std::less<Key>{}) {}
    explicit SortedIndex(Compare compare) : entries_(EntryCompare{std::move(compare)}) {
        if (!entry_comp().compare) 
            throw std::invalid_argument("Comparator must not be empty");
    }
    template <typename Sequence, typename GetKey>
    void build(const Sequence& records, GetKey get_key) {
        DynamicArray<Record> entries(records.size());

        for (std::size_t i = 0; i < records.size(); ++i) {
            entries.push_back({get_key(records[i]), i});
        }

        SortedSequence<Record> next(std::move(entries), entry_comp());
        entries_.swap(next);
    }
    [[nodiscard]] Positions exact(const Key& key, const SplitPolicy& policy = {}) const {
        const auto bounds = search_equal_range(entries_, key, policy, entry_comp());

        return collect(bounds.first, bounds.last);
    }
    [[nodiscard]] Positions range(const Key& low, const Key& high, const SplitPolicy& policy = {}) const {
        assert(!entry_comp().compare(high, low));

        return collect(
            search_lower_bound(entries_, low, policy, entry_comp()),
            search_upper_bound(entries_, high, policy, entry_comp())
        );
    }
    [[nodiscard]] const SortedSequence<Record>& entries() const & { return entries_; }
    const SortedSequence<Record>& entries() const && = delete;
    void clear() { entries_.clear(); }
    std::size_t size() const noexcept { return entries_.size(); }
};
