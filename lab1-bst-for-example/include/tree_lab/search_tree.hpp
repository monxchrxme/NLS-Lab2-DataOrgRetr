#pragma once

#include "queue.hpp"
#include "stack.hpp"
#include "value_codec.hpp"

#include <concepts>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <optional>
#include <stdexcept>
#include <type_traits>
#include <utility>

enum class TraversalOrder {
    root_left_right, // pre-order (прямой)
    root_right_left, // (прямой справа налево)
    left_root_right, // in-order (симметричный)
    left_right_root, // post-order (обратный)
    right_root_left, // (обратный симметричный)
    right_left_root, // (обратный справа налево)
    breadth_first    // (в ширину)
};

enum class TreeBranch { 
    root, 
    left, 
    right 
};

template <typename K, typename V>
struct Entry {
    K key;
    V value;

    friend bool operator==(const Entry&, const Entry&) = default;
};

template <typename T>
class OrderedSet;

template <typename K, typename V = void>
class SearchTree {
public:
    using key_type = K;
    using mapped_type = V;
    using value_type = std::conditional_t<std::is_void_v<V>, K, Entry<K, V>>;
    using Compare = std::function<bool(const K&, const K&)>;

private:
    template <typename T>
    friend class OrderedSet;

    static constexpr const char* format_id_ = std::is_void_v<V> ? "TREE1" : "TREE2";

    static const K& key_of(const value_type& item) noexcept {
        if constexpr (std::is_void_v<V>) {
            return item;
        } else {
            return item.key;
        }
    }

    struct Node {
        value_type value;
        std::shared_ptr<Node> left{nullptr};
        std::shared_ptr<Node> right{nullptr};

        explicit Node(value_type item) : value(std::move(item)) {}
    };

    using NodePtr = std::shared_ptr<Node>;

    enum class Step { 
        visit, 
        left, 
        right 
    };

    static constexpr Step dfs_steps_[][3] = {
        {Step::visit, Step::left, Step::right},
        {Step::visit, Step::right, Step::left},
        {Step::left, Step::visit, Step::right},
        {Step::left, Step::right, Step::visit},
        {Step::right, Step::visit, Step::left},
        {Step::right, Step::left, Step::visit}
    };

    Compare compare_;
    NodePtr root_ = nullptr;
    std::size_t size_ = 0;

    NodePtr find_node(const K& key) const {
        auto current = root_;
        while (current) {
            const auto& current_key = key_of(current->value);
            if (compare_(key, current_key)) {
                current = current->left;
            } else if (compare_(current_key, key)) {
                current = current->right;
            } else {
                return current;
            }
        }
        return nullptr;
    }

    template <typename U>
    bool insert_value(U&& value) {
        const auto& key = key_of(value);
        auto current = root_;
        NodePtr parent;
        bool is_left = false;
        while (current) {
            parent = current;
            const auto& current_key = key_of(current->value);
            if (compare_(key, current_key)) {
                is_left = true;
                current = current->left;
            } else if (compare_(current_key, key)) {
                is_left = false;
                current = current->right;
            } else {
                return false;
            }
        }

        auto node = std::make_shared<Node>(std::forward<U>(value));
        if (!parent) {
            root_ = std::move(node);
        } else if (is_left) {
            parent->left = std::move(node);
        } else {
            parent->right = std::move(node);
        }
        ++size_;
        return true;
    }

    SearchTree copy_subtree(const NodePtr& source) const {
        SearchTree result(compare_);
        if (!source) return result;

        result.root_ = std::make_shared<Node>(source->value);
        result.size_ = 1;
        struct PendingCopy {
            NodePtr original;
            NodePtr copy;
        };
        Stack<PendingCopy> pending;
        pending.push({source, result.root_});
        while (!pending.empty()) {
            const auto [original, copy] = std::move(pending.top());
            pending.pop();
            if (original->right) {
                copy->right = std::make_shared<Node>(original->right->value);
                ++result.size_;
                pending.push({original->right, copy->right});
            }
            if (original->left) {
                copy->left = std::make_shared<Node>(original->left->value);
                ++result.size_;
                pending.push({original->left, copy->left});
            }
        }
        return result;
    }

    static SerializationResult<std::optional<value_type>> read_item(std::istream& in) {
        auto key = read_value<K>(in);
        if constexpr (std::is_void_v<V>) {
            return key;
        } else {
            if (!key) return std::unexpected(key.error());
            if (!*key) return std::optional<value_type>{};
            auto value = read_value<V>(in);
            if (!value) return std::unexpected(value.error());
            if (!*value) return std::unexpected(SerializationErrors::missing_field);
            return std::optional<value_type>{value_type{std::move(**key), std::move(**value)}};
        }
    }

    static SerializationResult<SearchTree> read_tree(std::istream& in, Compare compare) {
        SearchTree result(std::move(compare));
        if (auto format = read_format(in, format_id_); !format) {
            return std::unexpected(format.error());
        }
        struct Pending {
            NodePtr parent;
            bool is_left;
            NodePtr lower;
            NodePtr upper;
        };
        Stack<Pending> pending;
        pending.push({nullptr, false, nullptr, nullptr});
        while (!pending.empty()) {
            const auto [parent, is_left, lower, upper] = std::move(pending.top());
            pending.pop();
            auto value = read_item(in);
            if (!value) return std::unexpected(value.error());
            if (!*value) continue;

            const auto& key = key_of(**value);
            if ((lower && !result.compare_(key_of(lower->value), key)) ||
                (upper && !result.compare_(key, key_of(upper->value)))) {
                return std::unexpected(SerializationErrors::invalid_bst_ordering);
            }
            auto node = std::make_shared<Node>(std::move(**value));
            if (!parent) {
                result.root_ = node;
            } else if (is_left) {
                parent->left = node;
            } else {
                parent->right = node;
            }
            ++result.size_;
            pending.push({node, false, node, upper});
            pending.push({node, true, lower, node});
        }
        return result;
    }

    SerializationResult<void> write_tree(std::ostream& out) const {
        if (!(out << format_id_)) return std::unexpected(SerializationErrors::stream_error);
        Stack<NodePtr> pending;
        pending.push(root_);
        while (!pending.empty()) {
            const auto node = std::move(pending.top());
            pending.pop();
            if (!(out << ' ')) return std::unexpected(SerializationErrors::stream_error);
            if (!node) {
                if (!(out << '#')) return std::unexpected(SerializationErrors::stream_error);
                continue;
            }

            auto key = write_value(out, key_of(node->value));
            if (!key) return key;
            if constexpr (!std::is_void_v<V>) {
                if (!(out << ' ')) return std::unexpected(SerializationErrors::stream_error);
                auto value = write_value(out, node->value.value);
                if (!value) return value;
            }
            pending.push(node->right);
            pending.push(node->left);
        }
        return {};
    }

public:
    class ValueRange;

    class const_iterator {
    private:
        friend class ValueRange;

        struct Task {
            NodePtr node;
            bool visit_value;
        };

        const Step* steps_ = nullptr; // null step sequence selects BFS
        NodePtr current_;
        Stack<Task> dfs_pending_;
        Queue<NodePtr> bfs_pending_;

        const_iterator(const NodePtr& root, const Step* steps) : steps_(steps) {
            if (!root) return;
            if (steps_) {
                dfs_pending_.push({root, false});
                advance_dfs();
            } else {
                current_ = root;
            }
        }

        void advance_dfs() {
            while (!dfs_pending_.empty()) {
                auto [node, visit_value] = std::move(dfs_pending_.top());
                dfs_pending_.pop();
                if (visit_value) {
                    current_ = std::move(node);
                    return;
                }
                for (int i = 2; i >= 0; --i) {
                    if (steps_[i] == Step::visit) {
                        dfs_pending_.push({node, true});
                    } else {
                        const auto& child = steps_[i] == Step::left ? node->left : node->right;
                        if (child) dfs_pending_.push({child, false});
                    }
                }
            }
            current_.reset();
        }

    public:
        using iterator_category = std::input_iterator_tag;
        using value_type = typename SearchTree::value_type;
        using difference_type = std::ptrdiff_t;
        using pointer = const value_type*;
        using reference = const value_type&;

        const_iterator() = default;

        reference operator*() const { return current_->value; }
        pointer operator->() const { return std::addressof(current_->value); }

        const_iterator& operator++() {
            if (steps_) {
                advance_dfs();
            } else {
                if (current_->left) bfs_pending_.push(current_->left);
                if (current_->right) bfs_pending_.push(current_->right);
                if (bfs_pending_.empty()) {
                    current_.reset();
                } else {
                    current_ = std::move(bfs_pending_.front());
                    bfs_pending_.pop();
                }
            }
            return *this;
        }

        const_iterator operator++(int) {
            auto previous = *this;
            ++*this;
            return previous;
        }

        friend bool operator==(const const_iterator& a, const const_iterator& b) noexcept {
            return a.current_ == b.current_ && (!a.current_ || a.steps_ == b.steps_);
        }
    };

    class ValueRange {
    private:
        friend class SearchTree;
        const SearchTree& tree_;
        const Step* steps_;

        ValueRange(const SearchTree& tree, const Step* steps) : tree_(tree), steps_(steps) {}

    public:
        const_iterator begin() const { return const_iterator(tree_.root_, steps_); }
        const_iterator end() const { return {}; }
    };

    // Keep the tree alive and start a new traversal after a structural change
    ValueRange values(TraversalOrder order) const & {
        if (order == TraversalOrder::breadth_first) return ValueRange(*this, nullptr);

        const auto index = static_cast<std::size_t>(order);
        if (index >= std::size(dfs_steps_)) {
            throw std::invalid_argument("Unknown traversal order");
        }
        return ValueRange(*this, dfs_steps_[index]);
    }

    ValueRange values(TraversalOrder order) const && = delete;

    const_iterator begin() const { return values(TraversalOrder::left_root_right).begin(); }
    const_iterator end() const { return {}; }

    SearchTree() requires std::predicate<std::less<>, const K&, const K&>
        : SearchTree(std::less<K>{}) {}

    // The comparator must define a stable strict weak ordering for stored keys.
    explicit SearchTree(Compare compare) : compare_(std::move(compare)) {
        if (!compare_) throw std::invalid_argument("Comparator must not be empty");
    }

    SearchTree(std::initializer_list<value_type> values)
        requires (std::predicate<std::less<>, const K&, const K&> &&
                  std::is_copy_constructible_v<value_type>)
        : SearchTree(values, std::less<K>{}) {}

    SearchTree(std::initializer_list<value_type> values, Compare compare)
        requires std::is_copy_constructible_v<value_type>
        : SearchTree(std::move(compare)) {
        for (const auto& value : values) {
            insert(value);
        }
    }

    SearchTree(const SearchTree& other) requires std::is_copy_constructible_v<value_type>
        : SearchTree(other.compare_) {
        auto copy = other.copy_subtree(other.root_);
        root_ = std::move(copy.root_);
        size_ = std::exchange(copy.size_, 0);
    }

    SearchTree(SearchTree&& other)
        : compare_(other.compare_), root_(std::move(other.root_)),
          size_(std::exchange(other.size_, 0)) {}

    SearchTree& operator=(const SearchTree& other) requires std::is_copy_constructible_v<value_type> {
        if (this != &other) {
            auto copy = other.copy_subtree(other.root_);
            clear();
            compare_ = std::move(copy.compare_);
            root_ = std::move(copy.root_);
            size_ = std::exchange(copy.size_, 0);
        }
        return *this;
    }

    SearchTree& operator=(SearchTree&& other) {
        if (this != &other) {
            Compare compare(other.compare_);
            clear();
            compare_ = std::move(compare);
            root_ = std::move(other.root_);
            size_ = std::exchange(other.size_, 0);
        }
        return *this;
    }

    ~SearchTree() noexcept { clear(); }

    void swap(SearchTree& other) noexcept {
        compare_.swap(other.compare_);
        root_.swap(other.root_);
        std::swap(size_, other.size_);
    }

    const Compare& key_comp() const noexcept { return compare_; }
    std::size_t size() const noexcept { return size_; }
    bool empty() const noexcept { return size_ == 0; }

    // Rotate left children upward, then delete childless roots
    void clear() noexcept {
        while (root_) {
            if (root_->left) {
                auto left = std::move(root_->left);
                root_->left = std::move(left->right);
                left->right = std::move(root_);
                root_ = std::move(left);
            } else {
                auto old_root = std::move(root_);
                root_ = std::move(old_root->right);
            }
        }
        size_ = 0;
    }

    bool insert(const value_type& value) requires std::is_copy_constructible_v<value_type> {
        return insert_value(value);
    }
    bool insert(value_type&& value) { return insert_value(std::move(value)); }

    // The returned references borrow the value until its node is erased or destroyed
    std::optional<std::reference_wrapper<const value_type>> find(const K& key) const {
        const auto node = find_node(key);
        if (node) { return std::cref(node->value); }
        return std::nullopt;
    }

    template <typename U = V>
        requires (!std::is_void_v<U> && std::is_same_v<U, V>)
    std::optional<std::reference_wrapper<U>> find_value(const K& key) {
        const auto node = find_node(key);
        if (node) return std::ref(node->value.value);
        return std::nullopt;
    }

    template <typename U = V>
        requires (!std::is_void_v<U> && std::is_same_v<U, V>)
    std::optional<std::reference_wrapper<const U>> find_value(const K& key) const {
        const auto node = find_node(key);
        if (node) return std::cref(node->value.value);
        return std::nullopt;
    }

    bool contains(const K& key) const {
        return find_node(key) != nullptr;
    }

    bool erase(const K& key) {
        auto current = root_;
        NodePtr parent;
        while (current) {
            const auto& current_key = key_of(current->value);
            if (compare_(key, current_key)) {
                parent = current;
                current = current->left;
            } else if (compare_(current_key, key)) {
                parent = current;
                current = current->right;
            } else {
                break;
            }
        }
        if (!current) {
            return false;
        }
        NodePtr replacement;
        // Node has no more than 1 child 
        if (!current->left || !current->right) {
            replacement = current->left ? std::move(current->left) : std::move(current->right);
        } 
        // Node has 2 children 
        else {
            auto successor_parent = current;
            auto successor = current->right;
            while (successor->left) {
                successor_parent = successor;
                successor = successor->left;
            }
            if (successor_parent != current) {
                successor_parent->left = std::move(successor->right);
                successor->right = std::move(current->right);
            } else {
                current->right.reset();
            }
            successor->left = std::move(current->left);
            replacement = std::move(successor);
        }
        if (!parent) {
            root_ = std::move(replacement);
        } else if (parent->left == current) {
            parent->left = std::move(replacement);
        } else {
            parent->right = std::move(replacement);
        }
        --size_;
        return true;
    }

    template <typename Function>
    void for_each(Function&& function,
                  TraversalOrder order = TraversalOrder::left_root_right) const {
        for (const value_type& value : values(order)) {
            std::invoke(function, value);
        }
    }

    // Read-only preorder: value, depth (root = 0), branch from the parent
    // As with for_each, the callback must not mutate this tree through an alias
    template <typename Function>
    void for_each_node(Function&& function) const {
        struct Pending {
            NodePtr node;
            std::size_t depth;
            TreeBranch branch;
        };
        Stack<Pending> pending;
        if (root_) { pending.push({root_, 0, TreeBranch::root}); }
        while (!pending.empty()) {
            const auto [node, depth, branch] = std::move(pending.top());
            pending.pop();
            std::invoke(function, std::as_const(node->value), depth, branch);
            if (node->right) {
                pending.push({node->right, depth + 1, TreeBranch::right});
            }
            if (node->left) {
                pending.push({node->left, depth + 1, TreeBranch::left});
            }
        }
    }

    template <typename Function>
    SearchTree map(Function&& function) const {
        SearchTree result(compare_);
        for_each([&](const value_type& value) { result.insert(std::invoke(function, value)); },
                 TraversalOrder::root_left_right);
        return result;
    }

    template <typename Predicate>
    SearchTree where(Predicate&& predicate) const requires std::is_copy_constructible_v<value_type> {
        SearchTree result(compare_);
        for_each([&](const value_type& value) {
            if (std::invoke(predicate, value)) {
                result.insert(value);
            }
        }, TraversalOrder::root_left_right);
        return result;
    }

    template <typename Function, typename Accumulator>
    Accumulator reduce(Function&& function, Accumulator accumulator) const {
        for_each([&](const value_type& value) {
            accumulator = std::invoke(function, value, std::move(accumulator));
        });
        return accumulator;
    }

    std::optional<SearchTree> subtree(const K& key) const requires std::is_copy_constructible_v<value_type> {
        const auto node = find_node(key);
        if (!node) return std::nullopt;
        return copy_subtree(node);
    }

    // Equal keys must also be equivalent under the comparator
    bool contains_subtree(const SearchTree& other) const
        requires requires(const value_type& a, const value_type& b) {
            { a == b } -> std::convertible_to<bool>;
        }
    {
        if (other.empty()) {
            return true;
        }
        struct PendingComparison {
            NodePtr candidate;
            NodePtr pattern;
        };
        Stack<PendingComparison> pending;
        pending.push({find_node(key_of(other.root_->value)), other.root_});
        while (!pending.empty()) {
            const auto [candidate, pattern] = std::move(pending.top());
            pending.pop();
            if (!candidate || !pattern) {
                if (candidate != pattern) {
                    return false;
                }
                continue;
            }
            if (!(candidate->value == pattern->value)) {
                return false;
            }
            pending.push({candidate->left, pattern->left});
            pending.push({candidate->right, pattern->right});
        }
        return true;
    }

    [[nodiscard]] SerializationResult<std::string> to_string() const {
        std::ostringstream out;
        if (auto written = write_tree(out); !written) return std::unexpected(written.error());
        return out.str();
    }

    [[nodiscard]] static SerializationResult<SearchTree>
    from_string(const std::string& text, Compare compare = std::less<K>{}) {
        std::istringstream in(text);
        auto result = read_tree(in, std::move(compare));
        if (!result) return result;
        if (auto end = require_text_end(in); !end) return std::unexpected(end.error());
        return result;
    }

    friend std::ostream& operator<<(std::ostream& out, const SearchTree& tree) {
        if (!tree.write_tree(out)) out.setstate(std::ios::failbit);
        return out;
    }

    friend std::istream& operator>>(std::istream& in, SearchTree& tree) {
        auto replacement = read_tree(in, tree.compare_);
        if (replacement) {
            tree.swap(*replacement);
        } else {
            in.setstate(std::ios::failbit);
        }
        return in;
    }
};
