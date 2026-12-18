#pragma once

#include "indexes.hpp"  // IWYU pragma: keep
#include "product.hpp"
#include "search_query.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>       // IWYU pragma: keep
#include <utility>      // IWYU pragma: keep
#include <variant>      // IWYU pragma: keep

struct GenerationOptions {
    std::size_t count = 1000;
    int min_price = 0;
    int max_price = 100000;
    int min_quantity = 0;
    int max_quantity = 100;
    std::uint32_t seed = 42;
};

struct IndexBuildTimes {
    double tree_ms = 0;
    double sorted_ms = 0;
};

struct IndexStatistics {
    std::size_t unique_keys{};
    std::optional<std::size_t> tree_height;
};

enum class IndexKind { tree, sorted };

struct IndexEntry {
    QueryValue key;
    std::size_t position{};
    std::size_t group_size = 1;
};

class ProductCatalog {
    struct Indexes;
    DynamicArray<Product> products_;
    std::unique_ptr<Indexes> indexes_;
    bool stale_ = false;
    IndexBuildTimes build_times_;

public:
    ProductCatalog();
    ~ProductCatalog();
    ProductCatalog(const ProductCatalog&) = delete;
    ProductCatalog& operator=(const ProductCatalog&) = delete;
    ProductCatalog(ProductCatalog&&) noexcept;
    ProductCatalog& operator=(ProductCatalog&&) noexcept;

    [[nodiscard]] CatalogResult<void> add(Product product);
    [[nodiscard]] CatalogResult<void> replace_products(DynamicArray<Product> products);
    [[nodiscard]] CatalogResult<void> generate(const GenerationOptions& options);
    void clear();
    IndexBuildTimes rebuild_indexes();
    [[nodiscard]] CatalogResult<SearchResult> search(const SearchQuery& query, SearchAlgorithm algorithm,
                                                    const SplitPolicy& policy = {}) const;
    [[nodiscard]] CatalogResult<IndexStatistics> index_statistics(SearchField field) const;
    [[nodiscard]] CatalogResult<DynamicArray<IndexEntry>> index_entries(SearchField field, IndexKind kind) const;
    IndexState index_state() const noexcept;
    const IndexBuildTimes& build_times() const noexcept { return build_times_; }
    const DynamicArray<Product>& products() const noexcept { return products_; }
    std::size_t size() const noexcept { return products_.size(); }
};
