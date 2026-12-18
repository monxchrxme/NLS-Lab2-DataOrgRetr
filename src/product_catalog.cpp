#include <lab2/heap_sort.hpp>
#include "lab2/product_catalog.hpp"
#include "lab2/indexes.hpp"

#include <algorithm>
#include <chrono>
#include <limits>
#include <random>
#include <string>
#include <utility>
#include <variant>

std::optional<CatalogError> SearchQuery::validate() const {
    if (kind != SearchKind::exact && kind != SearchKind::range) return CatalogErrors::invalid_query;
    if ((kind == SearchKind::range) != high.has_value()) return CatalogErrors::invalid_query;
    if (high && high->index() != low.index()) return CatalogErrors::invalid_query;
    switch (field) {
    case SearchField::id:
    case SearchField::price:
    case SearchField::quantity:
        if (!std::holds_alternative<int>(low)) return CatalogErrors::invalid_query;
        if (std::get<int>(low) < (field == SearchField::id ? 1 : 0) ||
            (high && std::get<int>(*high) < 0)) return CatalogErrors::invalid_query;
        if (field == SearchField::id && high) return CatalogErrors::invalid_query;
        break;
    case SearchField::name:
        if (!std::holds_alternative<std::string>(low) || std::get<std::string>(low).empty() || high)
            return CatalogErrors::invalid_query;
        break;
    case SearchField::name_price:
        if (!std::holds_alternative<NamePrice>(low)) return CatalogErrors::invalid_query;
        if (std::get<NamePrice>(low).name.empty() || std::get<NamePrice>(low).price < 0)
            return CatalogErrors::invalid_query;
        if (high && (std::get<NamePrice>(*high).name != std::get<NamePrice>(low).name ||
                     std::get<NamePrice>(*high).price < 0)) return CatalogErrors::invalid_range;
        break;
    default: return CatalogErrors::invalid_query;
    }
    if (high && *high < low) return CatalogErrors::invalid_range;
    return std::nullopt;
}

bool same_positions(const SearchResult& a, const SearchResult& b) {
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

template <typename Key>
struct AttributeIndexes {
    TreeIndex<Key> tree;
    SortedIndex<Key> sorted;
};

struct ProductCatalog::Indexes {
    AttributeIndexes<int> id;
    AttributeIndexes<std::string> name;
    AttributeIndexes<int> price;
    AttributeIndexes<int> quantity;
    AttributeIndexes<NamePrice> name_price;
};

ProductCatalog::ProductCatalog() = default;
ProductCatalog::~ProductCatalog() = default;
ProductCatalog::ProductCatalog(ProductCatalog&&) noexcept = default;
ProductCatalog& ProductCatalog::operator=(ProductCatalog&&) noexcept = default;

CatalogResult<void> ProductCatalog::add(Product product) {
    if (product.validate()) return std::unexpected(CatalogErrors::invalid_product);
    for (const auto& existing : products_)
        if (existing.id() == product.id()) return std::unexpected(CatalogErrors::duplicate_id);
    products_.push_back(std::move(product));
    if (indexes_) stale_ = true;
    return {};
}

CatalogResult<void> ProductCatalog::replace_products(DynamicArray<Product> products) {
    DynamicArray<int> ids(products.size());
    for (const auto& product : products) {
        if (product.validate()) return std::unexpected(CatalogErrors::invalid_product);
        ids.push_back(product.id());
    }
    if (ids.size() > 1) {
        heap_sort(ids);
        for (std::size_t i = 1; i < ids.size(); ++i)
            if (ids[i] == ids[i - 1]) return std::unexpected(CatalogErrors::duplicate_id);
    }
    products_.swap(products);
    indexes_.reset();
    stale_ = false;
    build_times_ = {};
    return {};
}

CatalogResult<void> ProductCatalog::generate(const GenerationOptions& options) {
    if (options.count > static_cast<std::size_t>(std::numeric_limits<int>::max()) ||
        options.min_price < 0 || options.min_price > options.max_price ||
        options.min_quantity < 0 || options.min_quantity > options.max_quantity)
        return std::unexpected(CatalogErrors::invalid_generation);
    const char* names[] = {"Ноутбук", "Мышь", "Клавиатура", "Монитор", "Кабель", "Наушники", "Камера", "Колонки"};
    std::mt19937 random(options.seed);
    std::uniform_int_distribution<int> price(options.min_price, options.max_price);
    std::uniform_int_distribution<int> quantity(options.min_quantity, options.max_quantity);
    std::uniform_int_distribution<std::size_t> name(0, std::size(names) - 1);
    DynamicArray<Product> next(options.count);
    for (std::size_t i = 0; i < options.count; ++i) {
        auto product = Product::create(static_cast<int>(i + 1), names[name(random)], price(random), quantity(random));
        if (!product) return std::unexpected(CatalogErrors::invalid_product);
        next.push_back(std::move(*product));
    }
    if (next.size() > 1) std::shuffle(next.begin(), next.end(), random);
    products_.swap(next);
    indexes_.reset();
    stale_ = false;
    build_times_ = {};
    return {};
}

void ProductCatalog::clear() {
    products_.clear();
    indexes_.reset();
    stale_ = false;
    build_times_ = {};
}

IndexState ProductCatalog::index_state() const noexcept {
    if (!indexes_) return IndexState::not_built;
    return stale_ ? IndexState::stale : IndexState::current;
}

IndexBuildTimes ProductCatalog::rebuild_indexes() {
    auto next = std::make_unique<Indexes>();
    const auto id = [](const Product& p) { return p.id(); };
    const auto name = [](const Product& p) -> const std::string& { return p.name(); };
    const auto price = [](const Product& p) { return p.price(); };
    const auto quantity = [](const Product& p) { return p.quantity(); };
    const auto name_price = [](const Product& p) { return NamePrice{p.name(), p.price()}; };
    const auto start = std::chrono::steady_clock::now();
    next->id.tree.build(products_, id);
    next->name.tree.build(products_, name);
    next->price.tree.build(products_, price);
    next->quantity.tree.build(products_, quantity);
    next->name_price.tree.build(products_, name_price);
    const auto middle = std::chrono::steady_clock::now();
    next->id.sorted.build(products_, id);
    next->name.sorted.build(products_, name);
    next->price.sorted.build(products_, price);
    next->quantity.sorted.build(products_, quantity);
    next->name_price.sorted.build(products_, name_price);
    const auto finish = std::chrono::steady_clock::now();
    IndexBuildTimes times{std::chrono::duration<double, std::milli>(middle - start).count(),
                          std::chrono::duration<double, std::milli>(finish - middle).count()};
    indexes_.swap(next); // Commit only after all ten builds succeed
    stale_ = false;
    build_times_ = times;
    return times;
}

template <typename Key, typename GetKey>
SearchResult search_attribute(const DynamicArray<Product>& products,
        const AttributeIndexes<Key>* indexes, const SearchQuery& query,
        SearchAlgorithm algorithm, const SplitPolicy& policy, GetKey get_key) {
    const auto& low = std::get<Key>(query.low);
    const auto& high = query.high ? std::get<Key>(*query.high) : low;
    if (algorithm == SearchAlgorithm::linear) {
        SearchResult result;
        for (std::size_t i = 0; i < products.size(); ++i) {
            const auto& key = get_key(products[i]);
            if (!(key < low) && !(high < key)) result.positions.push_back(i);
        }
        return result;
    }
    if (algorithm == SearchAlgorithm::tree)
        return {query.kind == SearchKind::exact ? indexes->tree.exact(low) : indexes->tree.range(low, high)};
    return {query.kind == SearchKind::exact ? indexes->sorted.exact(low, policy) : indexes->sorted.range(low, high, policy)};
}

CatalogResult<SearchResult> ProductCatalog::search(const SearchQuery& query, SearchAlgorithm algorithm,
                                                  const SplitPolicy& policy) const {
    if (auto error = query.validate()) return std::unexpected(*error);
    if (algorithm != SearchAlgorithm::linear && algorithm != SearchAlgorithm::tree && algorithm != SearchAlgorithm::binary)
        return std::unexpected(CatalogErrors::unknown_algorithm);
    if (algorithm == SearchAlgorithm::binary && !policy.valid()) return std::unexpected(CatalogErrors::invalid_split);
    if (algorithm != SearchAlgorithm::linear) {
        if (index_state() == IndexState::not_built) return std::unexpected(CatalogErrors::indexes_not_built);
        if (index_state() == IndexState::stale) return std::unexpected(CatalogErrors::indexes_stale);
    }
    switch (query.field) {
    case SearchField::id:
        return search_attribute(products_, indexes_ ? &indexes_->id : nullptr, query, algorithm, policy,
                                [](const Product& p) { return p.id(); });
    case SearchField::name:
        return search_attribute(products_, indexes_ ? &indexes_->name : nullptr, query, algorithm, policy,
                                [](const Product& p) -> const std::string& { return p.name(); });
    case SearchField::price:
        return search_attribute(products_, indexes_ ? &indexes_->price : nullptr, query, algorithm, policy,
                                [](const Product& p) { return p.price(); });
    case SearchField::quantity:
        return search_attribute(products_, indexes_ ? &indexes_->quantity : nullptr, query, algorithm, policy,
                                [](const Product& p) { return p.quantity(); });
    case SearchField::name_price:
        return search_attribute(products_, indexes_ ? &indexes_->name_price : nullptr, query, algorithm, policy,
                                [](const Product& p) { return NamePrice{p.name(), p.price()}; });
    }
    return std::unexpected(CatalogErrors::invalid_query);
}

CatalogResult<IndexStatistics> ProductCatalog::index_statistics(SearchField field) const {
    if (index_state() == IndexState::not_built) return std::unexpected(CatalogErrors::indexes_not_built);
    if (index_state() == IndexState::stale) return std::unexpected(CatalogErrors::indexes_stale);
    const auto statistics = [](const auto& index) { return IndexStatistics{index.unique_keys(), index.height()}; };
    switch (field) {
    case SearchField::id: return statistics(indexes_->id.tree);
    case SearchField::name: return statistics(indexes_->name.tree);
    case SearchField::price: return statistics(indexes_->price.tree);
    case SearchField::quantity: return statistics(indexes_->quantity.tree);
    case SearchField::name_price: return statistics(indexes_->name_price.tree);
    }
    return std::unexpected(CatalogErrors::invalid_query);
}

CatalogResult<DynamicArray<IndexEntry>> ProductCatalog::index_entries(SearchField field, IndexKind kind) const {
    if (index_state() == IndexState::not_built) return std::unexpected(CatalogErrors::indexes_not_built);
    if (index_state() == IndexState::stale) return std::unexpected(CatalogErrors::indexes_stale);
    if (kind != IndexKind::tree && kind != IndexKind::sorted) return std::unexpected(CatalogErrors::invalid_query);

    const auto collect = [&](const auto& indexes) {
        DynamicArray<IndexEntry> rows(products_.size());
        if (kind == IndexKind::tree) {
            for (const auto& node : indexes.tree.entries()) {
                for (const auto position : node.value)
                    rows.push_back({node.key, position, node.value.size()});
            }
        } else {
            for (const auto& entry : indexes.sorted.entries())
                rows.push_back({entry.key, entry.value});
        }
        return rows;
    };
    switch (field) {
    case SearchField::id: return collect(indexes_->id);
    case SearchField::name: return collect(indexes_->name);
    case SearchField::price: return collect(indexes_->price);
    case SearchField::quantity: return collect(indexes_->quantity);
    case SearchField::name_price: return collect(indexes_->name_price);
    }
    return std::unexpected(CatalogErrors::invalid_query);
}
