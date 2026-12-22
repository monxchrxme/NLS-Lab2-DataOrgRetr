#pragma once

#include <expected>
#include <string_view>

struct CatalogError {
    int code;
    std::string_view message;
};

struct CatalogErrors {
    static constexpr CatalogError invalid_product{1, "Invalid product"};
    static constexpr CatalogError duplicate_id{2, "Product id already exists"};
    static constexpr CatalogError invalid_range{3, "Invalid range bounds"};
    static constexpr CatalogError invalid_query{4, "Invalid query type, field or value"};
    static constexpr CatalogError unknown_algorithm{5, "Unknown search algorithm"};
    static constexpr CatalogError indexes_not_built{6, "Indexes have not been built"};
    static constexpr CatalogError indexes_stale{7, "Indexes are stale; rebuild required"};
    static constexpr CatalogError invalid_split{8, "Split ratio components must be between 1 and 1000"};
    static constexpr CatalogError invalid_generation{9, "Invalid generation parameters"};
    static constexpr CatalogError duplicate_field{10, "Field already registered"};
    static constexpr CatalogError invalid_field{11, "Invalid field extractor or comparator"};
};

template <typename T>
using CatalogResult = std::expected<T, CatalogError>;
