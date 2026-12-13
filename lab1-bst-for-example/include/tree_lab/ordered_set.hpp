#pragma once

#include "search_tree.hpp"

template <typename T>
class OrderedSet {
public:
    using Compare = typename SearchTree<T>::Compare;

private:
    SearchTree<T> tree_;

    explicit OrderedSet(SearchTree<T> tree) : tree_(std::move(tree)) {}

    static SerializationResult<OrderedSet> read_set(std::istream& in, Compare compare) {
        if (auto format = read_format(in, "SET1"); !format) return std::unexpected(format.error());
        auto tree = SearchTree<T>::read_tree(in, std::move(compare));
        if (!tree) return std::unexpected(tree.error());
        return OrderedSet(std::move(*tree));                 
    }

    SerializationResult<void> write_set(std::ostream& out) const {
        if (!(out << "SET1 ")) return std::unexpected(SerializationErrors::stream_error);
        return tree_.write_tree(out);
    }

public:
    using const_iterator = typename SearchTree<T>::const_iterator;

    OrderedSet() = default;
    explicit OrderedSet(Compare compare) : tree_(std::move(compare)) {}
    OrderedSet(std::initializer_list<T> values)
        requires std::default_initializable<SearchTree<T>>
        : tree_(values) {}
    OrderedSet(std::initializer_list<T> values, Compare compare)
        : tree_(values, std::move(compare)) {}

    bool insert(const T& value) { return tree_.insert(value); }
    bool insert(T&& value) { return tree_.insert(std::move(value)); }
    bool erase(const T& value) { return tree_.erase(value); }
    std::optional<std::reference_wrapper<const T>> find(const T& value) const {
        return tree_.find(value);
    }
    bool contains(const T& value) const { return tree_.contains(value); }

    std::size_t size() const noexcept { return tree_.size(); }
    bool empty() const noexcept { return tree_.empty(); }
    void clear() noexcept { tree_.clear(); }
    const Compare& key_comp() const noexcept { return tree_.key_comp(); }
    void swap(OrderedSet& other) noexcept { tree_.swap(other.tree_); }

    const_iterator begin() const { return tree_.begin(); }
    const_iterator end() const { return tree_.end(); }

    auto values(TraversalOrder order) const & { return tree_.values(order); }
    auto values(TraversalOrder order) const && = delete;

    template <typename Function>
    void for_each(Function&& function,
                  TraversalOrder order = TraversalOrder::left_root_right) const {
        tree_.for_each(std::forward<Function>(function), order);
    }

    template <typename Function>
    OrderedSet map(Function&& function) const {
        return OrderedSet(tree_.map(std::forward<Function>(function)));
    }

    template <typename Predicate>
    OrderedSet where(Predicate&& predicate) const {
        return OrderedSet(tree_.where(std::forward<Predicate>(predicate)));
    }

    template <typename Function, typename Accumulator>
    Accumulator reduce(Function&& function, Accumulator accumulator) const {
        return tree_.reduce(std::forward<Function>(function), std::move(accumulator));
    }

    OrderedSet set_union(const OrderedSet& other) const {
        OrderedSet result(*this);
        other.for_each([&](const T& value) { result.insert(value); },
                       TraversalOrder::root_left_right);
        return result;
    }

    OrderedSet intersection(const OrderedSet& other) const {
        return where([&](const T& value) { return other.contains(value); });
    }

    OrderedSet difference(const OrderedSet& other) const {
        return where([&](const T& value) { return !other.contains(value); });
    }

    bool is_subset_of(const OrderedSet& other) const {
        if (size() > other.size()) {
            return false;
        }
        bool subset = true;
        for_each([&](const T& value) { subset = subset && other.contains(value); });
        return subset;
    }

    bool contains_subset(const OrderedSet& other) const { return other.is_subset_of(*this); }

    [[nodiscard]] SerializationResult<std::string> to_string() const {
        std::ostringstream out;
        if (auto written = write_set(out); !written) return std::unexpected(written.error());
        return out.str();
    }

    [[nodiscard]] static SerializationResult<OrderedSet>
    from_string(const std::string& text, Compare compare = std::less<T>{}) {
        std::istringstream in(text);
        auto result = read_set(in, std::move(compare));
        if (!result) return result;
        if (auto end = require_text_end(in); !end) return std::unexpected(end.error());
        return result;
    }

    friend OrderedSet operator|(const OrderedSet& left, const OrderedSet& right) {
        return left.set_union(right);
    }
    friend OrderedSet operator&(const OrderedSet& left, const OrderedSet& right) {
        return left.intersection(right);
    }
    friend OrderedSet operator-(const OrderedSet& left, const OrderedSet& right) {
        return left.difference(right);
    }

    OrderedSet& operator|=(const OrderedSet& other) {
        auto result = *this | other;
        swap(result);
        return *this;
    }
    OrderedSet& operator&=(const OrderedSet& other) {
        auto result = *this & other;
        swap(result);
        return *this;
    }
    OrderedSet& operator-=(const OrderedSet& other) {
        auto result = *this - other;
        swap(result);
        return *this;
    }
    friend bool operator==(const OrderedSet& left, const OrderedSet& right) {
        return left.size() == right.size() && left.is_subset_of(right) && right.is_subset_of(left);
    }
    friend bool operator!=(const OrderedSet& left, const OrderedSet& right) { return !(left == right); }
    friend bool operator<=(const OrderedSet& left, const OrderedSet& right) { return left.is_subset_of(right); }
    friend bool operator>=(const OrderedSet& left, const OrderedSet& right) { return right <= left; }

    friend std::ostream& operator<<(std::ostream& out, const OrderedSet& set) {
        if (!set.write_set(out)) out.setstate(std::ios::failbit);
        return out;
    }

    friend std::istream& operator>>(std::istream& in, OrderedSet& set) {
        auto replacement = read_set(in, set.key_comp());
        if (replacement) {
            set.swap(*replacement);
        } else {
            in.setstate(std::ios::failbit);
        }
        return in;
    }
};
