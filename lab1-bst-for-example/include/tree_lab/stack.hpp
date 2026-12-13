#pragma once

#include "dynamic_array.hpp"

template <typename T>
class Stack {
private:
    DynamicArray<T> elements_;

public:
    Stack() = default;

    void push(const T& value) { 
        elements_.push_back(value); 
    }

    void push(T&& value) { 
        elements_.push_back(std::move(value)); 
    }

    bool pop() { return elements_.pop_back(); }

    // Requires a nonempty stack; use try_top() if it might be empty
    T& top() { 
        return elements_.back(); 
    }

    const T& top() const { 
        return elements_.back(); 
    }

    std::optional<std::reference_wrapper<T>> try_top() {
        return elements_.try_back();
    }

    std::optional<std::reference_wrapper<const T>> try_top() const {
        return elements_.try_back();
    }

    bool empty() const noexcept { 
        return elements_.empty(); 
    }

    std::size_t size() const noexcept { 
        return elements_.size();
    }

    void clear() {
        elements_.clear(); 
    }
};
