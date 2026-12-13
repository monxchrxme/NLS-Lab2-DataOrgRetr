#pragma once

#include <lab2/heap_sort.hpp>
#include "binary_search.hpp"
#include <tree_lab/dynamic_array.hpp>

#include <concepts>
#include <functional>
#include <optional>
#include <stdexcept>
#include <type_traits>
#include <utility>

template <typename T>
requires (std::default_initializable<T> && std::movable<T>)
class SortedSequence {
public:
    using Compare = std::function<bool(const T&, const T&)>;

private:
    DynamicArray<T> values_;
    Compare compare_;

public:
    SortedSequence() requires std::predicate<std::less<>, const T&, const T&>
        : SortedSequence(std::less<T>{}) {}
    explicit SortedSequence(Compare compare) : compare_(std::move(compare)) {
        if (!compare_) throw std::invalid_argument("Comparator must not be empty");
    }
    explicit SortedSequence(DynamicArray<T> values)
        requires std::predicate<std::less<>, const T&, const T&>
        : SortedSequence(std::move(values), std::less<T>{}) {}
    SortedSequence(DynamicArray<T> values, Compare compare) : SortedSequence(std::move(compare)) {
        values_.swap(values);
        if (size() > 1) 
            heap_sort(values_, compare_);
    }
    SortedSequence(const SortedSequence&)
        requires (std::copy_constructible<T> && std::is_copy_assignable_v<T>) = default;
    SortedSequence(SortedSequence&& other) : compare_(other.compare_) { values_.swap(other.values_); }
    SortedSequence& operator=(const SortedSequence& other)
        requires (std::copy_constructible<T> && std::is_copy_assignable_v<T>) {
        if (this != &other) { 
            SortedSequence next(other); 
            swap(next); 
        }
        return *this;
    }
    SortedSequence& operator=(SortedSequence&& other) {
        if (this != &other) { 
            SortedSequence next(std::move(other)); 
            swap(next); 
        }
        return *this;
    }
    void swap(SortedSequence& other) noexcept {
        values_.swap(other.values_);
        compare_.swap(other.compare_);
    }

    const Compare& key_comp() const noexcept { return compare_; }

    void add(T value) {
        const auto position = search_upper_bound(*this, value, {}, compare_);
        values_.push_back(T{});

        for (auto i = size() - 1; i > position; --i) 
            values_[i] = std::move(values_[i - 1]);

        values_[position] = std::move(value);
    }

    const T& operator[](std::size_t index) const { return values_[index]; }
    const T& first() const { return values_[0]; }
    const T& last() const { return values_.back(); }
    [[nodiscard]] auto try_at(std::size_t index) const { return values_.try_at(index); }
    [[nodiscard]] auto try_first() const { return try_at(0); }
    [[nodiscard]] auto try_last() const { return values_.try_back(); }
    [[nodiscard]] std::optional<std::size_t> index_of(const T& value) const {
        return search_exact(*this, value, {}, compare_);
    }
    // Both endpoints are included; invalid endpoints are an ordinary absence
    [[nodiscard]] std::optional<SortedSequence> subsequence(std::size_t first, std::size_t last) const
        requires std::copy_constructible<T> {

        if (first > last || last >= size()) 
            return std::nullopt;

        SortedSequence result(compare_);
        result.values_.reserve(last - first + 1);
        
        for (auto i = first; i <= last; ++i) 
            result.values_.push_back(values_[i]);

        return result;
    }
    std::size_t size() const noexcept { return values_.size(); }
    bool empty() const noexcept { return values_.empty(); }
    void clear() { values_.clear(); }
    const T* begin() const noexcept { return values_.begin(); }
    const T* end() const noexcept { return values_.end(); }
};
