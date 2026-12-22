#pragma once

#include "catalog_error.hpp"
#include "heap_sort.hpp"
#include <tree_lab/dynamic_array.hpp>

#include <optional>
#include <utility>
#include <variant> // IWYU pragma: keep

enum class SearchAlgorithm { 
    linear, 
    tree, 
    binary 
};
enum class SearchKind { 
    exact, 
    range 
};
enum class IndexState { 
    not_built, 
    current, 
    stale 
};
enum class IndexKind { 
    tree, 
    sorted 
};

template <typename Schema>
struct BasicSearchQuery {
    using Field = typename Schema::Field;
    using Value = typename Schema::Value;

    Field field{};
    SearchKind kind = SearchKind::exact;
    Value low = [] {
        if constexpr (requires { Schema::default_value(); }) 
            return Schema::default_value();
        else 
            return Value{};
    }();
    std::optional<Value> high;

    [[nodiscard]] static BasicSearchQuery exact(Field field, Value value) {
        return {field, SearchKind::exact, std::move(value), std::nullopt};
    }
    [[nodiscard]] static BasicSearchQuery range(Field field, Value low, Value high) {
        return {field, SearchKind::range, std::move(low), std::move(high)};
    }
    [[nodiscard]] std::optional<CatalogError> validate_common() const {
        if (kind != SearchKind::exact && kind != SearchKind::range) 
            return CatalogErrors::invalid_query;

        if ((kind == SearchKind::range) != high.has_value()) 
            return CatalogErrors::invalid_query;

        if (low.valueless_by_exception() || (high && high->index() != low.index())) 
            return CatalogErrors::invalid_query;

        if constexpr (requires { Schema::validate(*this); }) 
            return Schema::validate(*this);
            
        return std::nullopt;
    }
    [[nodiscard]] std::optional<CatalogError> validate() const { return validate_common(); }
};

struct SearchResult {
    DynamicArray<std::size_t> positions;
};

[[nodiscard]] inline bool same_positions(const SearchResult& a, const SearchResult& b) {
    auto left = a.positions;
    auto right = b.positions;
    if (left.size() != right.size()) return false;
    if (left.size() > 1) {
        heap_sort(left);
        heap_sort(right);
    }
    for (std::size_t i = 0; i < left.size(); ++i) if (left[i] != right[i]) return false;
    return true;
}
