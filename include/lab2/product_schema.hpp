#pragma once

#include "product.hpp"
#include "basic_search_query.hpp"

#include <compare> // IWYU pragma: keep
#include <string>
#include <variant>

struct NamePrice {
    std::string name;
    int price{};
    auto operator<=>(const NamePrice&) const = default;
};

struct ProductSchema {
    using Record = Product;
    enum class Field { 
        id, 
        name, 
        price, 
        quantity, 
        name_price 
    };
    using Value = std::variant<int, std::string, NamePrice>;

    static Value default_value() { return 1; }
};

using SearchQuery = BasicSearchQuery<ProductSchema>;
using SearchField = ProductSchema::Field;
using QueryValue = ProductSchema::Value;

// Standalone product queries use the same field rules as ProductCatalog
template <>
std::optional<CatalogError> SearchQuery::validate() const;
