#pragma once

#include "catalog.hpp"
#include "product_schema.hpp"

#include <cstdint>

using IndexEntry = BasicIndexEntry<ProductSchema>;

struct GenerationOptions {
    std::size_t count = 1000;
    int min_price = 0;
    int max_price = 100000;
    int min_quantity = 0;
    int max_quantity = 100;
    std::uint32_t seed = 42;
};

class ProductCatalog {
    Catalog<ProductSchema> catalog_;
    static Catalog<ProductSchema> make_catalog();
    Catalog<ProductSchema>& writable_catalog();

public:
    ProductCatalog();
    ProductCatalog(const ProductCatalog&) = delete;
    ProductCatalog& operator=(const ProductCatalog&) = delete;
    ProductCatalog(ProductCatalog&&) noexcept = default;
    ProductCatalog& operator=(ProductCatalog&&) noexcept = default;

    [[nodiscard]] CatalogResult<void> add(Product product);
    [[nodiscard]] CatalogResult<void> replace_products(DynamicArray<Product> products);
    [[nodiscard]] CatalogResult<void> generate(const GenerationOptions& options);
    void clear() { catalog_.clear(); }
    IndexBuildTimes rebuild_indexes() { return writable_catalog().rebuild_indexes(); }
    [[nodiscard]] CatalogResult<SearchResult> search(const SearchQuery& query, SearchAlgorithm algorithm,
                                                    const SplitPolicy& policy = {}) const {
        if (catalog_.field_count() == 0) 
            return make_catalog().search(query, algorithm, policy);
        
        return catalog_.search(query, algorithm, policy);
    }
    [[nodiscard]] CatalogResult<IndexStatistics> index_statistics(SearchField field) const {
        return catalog_.index_statistics(field);
    }
    [[nodiscard]] CatalogResult<DynamicArray<IndexEntry>> index_entries(SearchField field, IndexKind kind) const {
        return catalog_.index_entries(field, kind);
    }
    IndexState index_state() const noexcept { return catalog_.index_state(); }
    const IndexBuildTimes& build_times() const noexcept { return catalog_.build_times(); }
    const DynamicArray<Product>& products() const noexcept { return catalog_.records(); }
    std::size_t size() const noexcept { return catalog_.size(); }
};
