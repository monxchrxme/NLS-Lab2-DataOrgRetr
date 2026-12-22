#include <lab2/heap_sort.hpp>
#include "lab2/product_catalog.hpp"

#include <algorithm>
#include <cassert>
#include <limits>
#include <random>
#include <string>
#include <utility>

// Both standalone query validation and catalog registration use these definitions
template <typename Visit>
void product_fields(Visit visit) {
    using Number = IndexField<ProductSchema, int>;
    const auto nonnegative = [](int low, const int* high) -> std::optional<CatalogError> {
        if (low < 0 || (high && *high < 0)) 
            return CatalogErrors::invalid_query;

        return std::nullopt;
    };
    static const Number id{SearchField::id, &Product::id, std::less<int>{}, false,
        [](int value, const int*) -> std::optional<CatalogError> {
            if (value <= 0) 
                return CatalogErrors::invalid_query;

            return std::nullopt;
        }};
    static const IndexField<ProductSchema, std::string> name{
        SearchField::name, &Product::name, std::less<std::string>{}, false,
        [](const std::string& value, const std::string*) -> std::optional<CatalogError> {
            if (value.empty()) 
                return CatalogErrors::invalid_query;

            return std::nullopt;
        }};
    static const Number price{SearchField::price, &Product::price, std::less<int>{}, true, nonnegative};
    static const Number quantity{SearchField::quantity, &Product::quantity, std::less<int>{}, true, nonnegative};
    static const IndexField<ProductSchema, NamePrice> name_price{
        SearchField::name_price,
        [](const Product& p) { return NamePrice{p.name(), p.price()}; }, 
        std::less<NamePrice>{}, 
        true,
        [](const NamePrice& low, const NamePrice* high) -> std::optional<CatalogError> {
            if (low.name.empty() || low.price < 0) 
                return CatalogErrors::invalid_query;
            
            if (high && (high->name != low.name || high->price < 0)) 
                return CatalogErrors::invalid_range;

            return std::nullopt;
        }
    };
    visit(id);
    visit(name);
    visit(price);
    visit(quantity);
    visit(name_price);
}

template <>
std::optional<CatalogError> SearchQuery::validate() const {
    std::optional<CatalogError> error = CatalogErrors::invalid_query;
    product_fields([&](const auto& definition) {
        if (definition.field == field) 
            error = definition.validate(*this);
    });
    return error;
}

Catalog<ProductSchema> ProductCatalog::make_catalog() {
    Catalog<ProductSchema> catalog;
    product_fields([&](auto field) {
        [[maybe_unused]] const auto registered = catalog.register_field(std::move(field));
        assert(registered);
    });
    return catalog;
}

ProductCatalog::ProductCatalog() : catalog_(make_catalog()) {}

Catalog<ProductSchema>& ProductCatalog::writable_catalog() {
    // Moving transfers registrations too. Restore them before reusing the empty source
    if (catalog_.field_count() == 0) 
        catalog_ = make_catalog();

    return catalog_;
}

CatalogResult<void> ProductCatalog::add(Product product) {
    if (product.validate()) return std::unexpected(CatalogErrors::invalid_product);
    for (const auto& existing : products())
        if (existing.id() == product.id()) 
            return std::unexpected(CatalogErrors::duplicate_id);
    writable_catalog().add(std::move(product));

    return {};
}

CatalogResult<void> ProductCatalog::replace_products(DynamicArray<Product> products) {
    DynamicArray<int> ids(products.size());
    for (const auto& product : products) {
        if (product.validate()) 
            return std::unexpected(CatalogErrors::invalid_product);

        ids.push_back(product.id());
    }
    if (ids.size() > 1) {
        heap_sort(ids);
        for (std::size_t i = 1; i < ids.size(); ++i)
            if (ids[i] == ids[i - 1]) 
                return std::unexpected(CatalogErrors::duplicate_id);
    }
    writable_catalog().replace_records(std::move(products));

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

        if (!product) 
            return std::unexpected(CatalogErrors::invalid_product);

        next.push_back(std::move(*product));
    }
    if (next.size() > 1) 
        std::shuffle(next.begin(), next.end(), random);

    writable_catalog().replace_records(std::move(next));
    
    return {};
}
