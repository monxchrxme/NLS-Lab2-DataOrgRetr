#pragma once

#include "catalog_indexes.hpp"

#include <chrono>
#include <memory>
#include <utility>

struct IndexBuildTimes {
    double tree_ms = 0;
    double sorted_ms = 0;
};

template <typename Schema>
class Catalog {
public:
    using Record = typename Schema::Record;
    using Field = typename Schema::Field;
    using Query = BasicSearchQuery<Schema>;
    using Index = IIndex<Schema>;
    using Rows = typename Index::Rows;

private:
    struct Registration {
        Field field;
        std::function<std::unique_ptr<Index>(IndexKind)> make_index;
        std::function<std::optional<CatalogError>(const Query&)> validate;
        std::function<SearchResult(const DynamicArray<Record>&, const Query&)> linear;
    };

    DynamicArray<Record> records_;
    DynamicArray<Registration> fields_;
    DynamicArray<std::unique_ptr<Index>> indexes_;
    IndexState state_ = IndexState::not_built;
    IndexBuildTimes build_times_;

    const Registration* find_field(const Field& field) const {
        for (const auto& entry : fields_)
            if (entry.field == field) 
                return &entry;

        return nullptr;
    }
    CatalogResult<const Index*> find_index(const Field& field, IndexKind kind) const {
        if (state_ == IndexState::not_built) 
            return std::unexpected(CatalogErrors::indexes_not_built);

        if (state_ == IndexState::stale) 
            return std::unexpected(CatalogErrors::indexes_stale);

        for (const auto& index : indexes_)
            if (index->field() == field && index->kind() == kind) 
                return index.get();
        
        return std::unexpected(CatalogErrors::invalid_query);
    }
    void invalidate_indexes() noexcept {
        if (state_ == IndexState::current) 
            state_ = IndexState::stale;
    }
    void reset_indexes() {
        indexes_.clear();
        state_ = IndexState::not_built;
        build_times_ = {};
    }

public:
    Catalog() = default;
    Catalog(const Catalog&) = delete;
    Catalog& operator=(const Catalog&) = delete;
    Catalog(Catalog&& other) noexcept { *this = std::move(other); }
    Catalog& operator=(Catalog&& other) noexcept {
        if (this != &other) {
            records_ = std::move(other.records_);
            fields_ = std::move(other.fields_);
            indexes_ = std::move(other.indexes_);
            state_ = std::exchange(other.state_, IndexState::not_built);
            build_times_ = std::exchange(other.build_times_, {});
        }
        return *this;
    }

    template <typename Key>
    requires CatalogKey<Key, typename Schema::Value>
    [[nodiscard]] CatalogResult<void> register_field(IndexField<Schema, Key> definition) {
        if (find_field(definition.field)) 
            return std::unexpected(CatalogErrors::duplicate_field);

        if (!definition.get_key || !definition.compare) 
            return std::unexpected(CatalogErrors::invalid_field);

        const auto field = std::make_shared<const IndexField<Schema, Key>>(std::move(definition));

        auto make_index = [field](IndexKind kind) -> std::unique_ptr<Index> {
            if (kind == IndexKind::tree) 
                return std::make_unique<TreeCatalogIndex<Schema, Key>>(field);

            return std::make_unique<SortedCatalogIndex<Schema, Key>>(field);
        };
        auto validate = [field](const Query& query) { return field->validate(query); };
        auto linear = [field](const DynamicArray<Record>& records, const Query& query) {
            const auto& low = std::get<Key>(query.low);
            const auto& high = query.high ? std::get<Key>(*query.high) : low;
            SearchResult result;
            for (std::size_t i = 0; i < records.size(); ++i) {
                const auto key = field->get_key(records[i]);
                if (!field->compare(key, low) && !field->compare(high, key))
                    result.positions.push_back(i);
            }
            return result;
        };
        fields_.push_back({field->field, std::move(make_index), std::move(validate), std::move(linear)});
        invalidate_indexes();
        return {};
    }

    template <typename Key>
    requires CatalogKey<Key, typename Schema::Value>
    [[nodiscard]] CatalogResult<void> register_field(Field field, typename IndexField<Schema, Key>::Getter get_key,
            typename IndexField<Schema, Key>::Compare compare = std::less<Key>{}, bool allow_range = true,
            typename IndexField<Schema, Key>::Validator validator = {}) {
        return register_field<Key>({field, std::move(get_key), std::move(compare), allow_range, std::move(validator)});
    }

    void add(Record record) {
        // A throwing relocation can leave some of the original records moved from
        invalidate_indexes();
        records_.push_back(std::move(record));
    }
    void replace_records(DynamicArray<Record> records) {
        records_.swap(records);
        reset_indexes();
    }
    void clear() {
        invalidate_indexes();
        records_.clear();
        reset_indexes();
    }
    IndexBuildTimes rebuild_indexes() {
        DynamicArray<std::unique_ptr<Index>> next;
        for (const auto& field : fields_) {
            next.push_back(field.make_index(IndexKind::tree));
            next.push_back(field.make_index(IndexKind::sorted));
        }
        const auto build = [&](IndexKind kind) {
            const auto start = std::chrono::steady_clock::now();
            for (auto& index : next)
                if (index->kind() == kind) 
                    index->build(records_);

            return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        };
        const IndexBuildTimes times{build(IndexKind::tree), build(IndexKind::sorted)};
        indexes_.swap(next);
        state_ = IndexState::current;
        build_times_ = times;
        return times;
    }

    [[nodiscard]] CatalogResult<SearchResult> search(const Query& query, SearchAlgorithm algorithm,
                                                     const SplitPolicy& policy = {}) const {
        const auto* field = find_field(query.field);

        if (!field) 
            return std::unexpected(CatalogErrors::invalid_query);

        if (auto error = field->validate(query)) 
            return std::unexpected(*error);

        if (algorithm == SearchAlgorithm::linear) 
            return field->linear(records_, query);

        if (algorithm != SearchAlgorithm::tree && algorithm != SearchAlgorithm::binary)
            return std::unexpected(CatalogErrors::unknown_algorithm);

        if (algorithm == SearchAlgorithm::binary && !policy.valid()) 
            return std::unexpected(CatalogErrors::invalid_split);

        const auto index = find_index(query.field, algorithm == SearchAlgorithm::tree ? IndexKind::tree : IndexKind::sorted);

        if (!index) 
            return std::unexpected(index.error()); 

        return (*index)->search_validated(query, policy);
    }
    [[nodiscard]] CatalogResult<IndexStatistics> index_statistics(Field field, IndexKind kind = IndexKind::tree) const {
        const auto index = find_index(field, kind);

        if (!index) 
            return std::unexpected(index.error());

        return (*index)->statistics();
    }
    [[nodiscard]] CatalogResult<Rows> index_entries(Field field, IndexKind kind) const {
        const auto index = find_index(field, kind);
        
        if (!index) 
            return std::unexpected(index.error());

        return (*index)->entries();
    }
    IndexState index_state() const noexcept { return state_; }
    std::size_t field_count() const noexcept { return fields_.size(); }
    const IndexBuildTimes& build_times() const noexcept { return build_times_; }
    const DynamicArray<Record>& records() const noexcept { return records_; }
    std::size_t size() const noexcept { return records_.size(); }
};
