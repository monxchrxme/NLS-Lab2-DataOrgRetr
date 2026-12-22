#pragma once

#include "index_interface.hpp"
#include "indexes.hpp"

template <typename Schema, typename Key>
requires CatalogKey<Key, typename Schema::Value>
class TreeCatalogIndex final : public IIndex<Schema> {
    using Definition = IndexField<Schema, Key>;
    std::shared_ptr<const Definition> field_;
    TreeIndex<Key> index_;

    SearchResult search_validated(const BasicSearchQuery<Schema>& query, const SplitPolicy&) const override {
        const auto& low = std::get<Key>(query.low);
        return {query.high ? index_.range(low, std::get<Key>(*query.high)) : index_.exact(low)};
    }

public:
    using typename IIndex<Schema>::Query;
    using typename IIndex<Schema>::Record;
    using typename IIndex<Schema>::Rows;

    explicit TreeCatalogIndex(Definition field)
        : TreeCatalogIndex(std::make_shared<const Definition>(std::move(field))) {}
    explicit TreeCatalogIndex(std::shared_ptr<const Definition> field)
        : IIndex<Schema>(field, IndexKind::tree), field_(std::move(field)),
          index_(typename Definition::Compare{std::cref(field_->compare)}) {}

    [[nodiscard]] CatalogResult<SearchResult> search(const Query& query, const SplitPolicy& policy = {}) const override {
        if (auto error = field_->validate(query)) 
            return std::unexpected(*error);
        
        return search_validated(query, policy);
    }
    void build(const DynamicArray<Record>& records) override { 
        index_.build(records, std::cref(field_->get_key)); 
    }
    [[nodiscard]] IndexStatistics statistics() const override { 
        return {index_.unique_keys(), index_.height()}; 
    }
    [[nodiscard]] Rows entries() const override {
        Rows rows;
        for (const auto& node : index_.entries()) {
            for (const auto position : node.value)
                rows.push_back({node.key, position, node.value.size()});
        }
        return rows;
    }
    void clear() override { index_.clear(); }
};

template <typename Schema, typename Key>
requires CatalogKey<Key, typename Schema::Value>
class SortedCatalogIndex final : public IIndex<Schema> {
    using Definition = IndexField<Schema, Key>;
    std::shared_ptr<const Definition> field_;
    SortedIndex<Key> index_;

    SearchResult search_validated(const BasicSearchQuery<Schema>& query, const SplitPolicy& policy) const override {
        const auto& low = std::get<Key>(query.low);
        return {query.high ? index_.range(low, std::get<Key>(*query.high), policy) : index_.exact(low, policy)};
    }

public:
    using typename IIndex<Schema>::Query;
    using typename IIndex<Schema>::Record;
    using typename IIndex<Schema>::Rows;

    explicit SortedCatalogIndex(Definition field)
        : SortedCatalogIndex(std::make_shared<const Definition>(std::move(field))) {}
    explicit SortedCatalogIndex(std::shared_ptr<const Definition> field)
        : IIndex<Schema>(field, IndexKind::sorted), field_(std::move(field)),
          index_(typename Definition::Compare{std::cref(field_->compare)}) {}

    [[nodiscard]] CatalogResult<SearchResult> search(const Query& query, const SplitPolicy& policy = {}) const override {
        if (auto error = field_->validate(query)) 
            return std::unexpected(*error);

        if (!policy.valid()) 
            return std::unexpected(CatalogErrors::invalid_split);

        return search_validated(query, policy);
    }
    void build(const DynamicArray<Record>& records) override { index_.build(records, std::cref(field_->get_key)); }
    [[nodiscard]] IndexStatistics statistics() const override {
        const auto& entries = index_.entries();
        std::size_t unique = entries.empty() ? 0 : 1;
        for (std::size_t i = 1; i < entries.size(); ++i)
            if (field_->compare(entries[i - 1].key, entries[i].key)) 
                ++unique;

        return {unique, std::nullopt};
    }
    [[nodiscard]] Rows entries() const override {
        Rows rows(index_.size());
        for (const auto& entry : index_.entries()) 
            rows.push_back({entry.key, entry.value});
        
        return rows;
    }
    void clear() override { index_.clear(); }
};
