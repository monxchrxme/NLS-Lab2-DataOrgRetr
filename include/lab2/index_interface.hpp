#pragma once

#include "binary_search.hpp"
#include "basic_search_query.hpp"

#include <concepts>
#include <functional>
#include <memory>
#include <stdexcept>
#include <typeindex>
#include <type_traits>

struct IndexStatistics {
    std::size_t unique_keys{};
    std::optional<std::size_t> tree_height;
};

template <typename Schema>
struct BasicIndexEntry {
    typename Schema::Value key;
    std::size_t position{};
    std::size_t group_size = 1;
};

template <typename Key, typename Value>
concept CatalogKey = std::default_initializable<Key> && std::copyable<Key> &&
    std::default_initializable<Value> && std::is_move_assignable_v<Value> &&
    std::convertible_to<const Key&, Value> && requires(Value value) { 
        value.template emplace<Key>(); 
    };

template <typename Schema, typename Key>
struct IndexField {
    using Query = BasicSearchQuery<Schema>;
    using Getter = std::function<Key(const typename Schema::Record&)>;
    using Compare = std::function<bool(const Key&, const Key&)>;
    using Validator = std::function<std::optional<CatalogError>(const Key&, const Key*)>;

    typename Schema::Field field;
    Getter get_key;
    Compare compare = std::less<Key>{};
    bool allow_range = true;
    Validator validate_values{};

    [[nodiscard]] std::optional<CatalogError> validate(const Query& query) const {
        if (auto error = query.validate_common()) 
            return error;

        if (field != query.field || (query.high && !allow_range)) 
            return CatalogErrors::invalid_query;

        const auto* low = std::get_if<Key>(&query.low);

        if (!low) 
            return CatalogErrors::invalid_query;

        const auto* high = query.high ? std::get_if<Key>(&*query.high) : nullptr;

        if (validate_values) {
            if (auto error = validate_values(*low, high)) 
                return error;
        }
        if (high && compare(*high, *low)) 
            return CatalogErrors::invalid_range;
        
        return std::nullopt;
    }
};

template <typename Schema>
class Catalog;

template <typename Schema>
class IIndex {
public:
    using Record = typename Schema::Record;
    using Field = typename Schema::Field;
    using Query = BasicSearchQuery<Schema>;
    using Rows = DynamicArray<BasicIndexEntry<Schema>>;

private:
    friend class Catalog<Schema>;
    Field field_;
    IndexKind kind_;
    std::type_index key_type_;

    // Only the catalog and the checked public entry point can dispatch a validated query
    virtual SearchResult search_validated(const Query& query, const SplitPolicy& policy) const = 0;

protected:
    template <typename Key>
    IIndex(const std::shared_ptr<const IndexField<Schema, Key>>& field, IndexKind kind)
        : field_(field && field->get_key && field->compare ? field->field
                                                           : throw std::invalid_argument("Invalid index field")),
          kind_(kind), key_type_(typeid(Key)) {}

public:
    IIndex(const IIndex&) = delete;
    IIndex& operator=(const IIndex&) = delete;
    virtual ~IIndex() = default;
    const Field& field() const noexcept { return field_; }
    IndexKind kind() const noexcept { return kind_; }
    std::type_index key_type() const noexcept { return key_type_; }

    [[nodiscard]] virtual CatalogResult<SearchResult> search(const Query& query, const SplitPolicy& policy = {}) const = 0;
    virtual void build(const DynamicArray<Record>& records) = 0;
    [[nodiscard]] virtual IndexStatistics statistics() const = 0;
    [[nodiscard]] virtual Rows entries() const = 0;
    virtual void clear() = 0;
};
