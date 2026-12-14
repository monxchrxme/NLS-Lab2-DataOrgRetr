#pragma once

#include "catalog_error.hpp"
#include <tree_lab/dynamic_array.hpp>

#include <compare> // IWYU pragma: keep
#include <optional>
#include <string>
#include <utility>
#include <variant>

struct NamePrice {
    std::string name;
    int price{};
    auto operator<=>(const NamePrice&) const = default;
};

using QueryValue = std::variant<int, std::string, NamePrice>;
enum class SearchAlgorithm { linear, tree, binary };
enum class SearchField { id, name, price, quantity, name_price };
enum class SearchKind { exact, range };
enum class IndexState { not_built, current, stale };

struct SearchQuery {
    SearchField field = SearchField::id;
    SearchKind kind = SearchKind::exact;
    QueryValue low = 1;
    std::optional<QueryValue> high;

    [[nodiscard]] static SearchQuery exact(SearchField field, QueryValue value) {
        return {field, SearchKind::exact, std::move(value), std::nullopt};
    }
    [[nodiscard]] static SearchQuery range(SearchField field, QueryValue low, QueryValue high) {
        return {field, SearchKind::range, std::move(low), std::move(high)};
    }
    [[nodiscard]] std::optional<CatalogError> validate() const;
};

struct SearchResult {
    DynamicArray<std::size_t> positions;
};

[[nodiscard]] bool same_positions(const SearchResult& a, const SearchResult& b);
