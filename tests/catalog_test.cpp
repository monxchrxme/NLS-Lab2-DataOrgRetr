#include <lab2/heap_sort.hpp>
#include "lab2/experiments.hpp"
#include "lab2/gui_integer.hpp"
#include <gtest/gtest.h>

#include <algorithm>
#include <limits>
#include <random>
#include <vector>

void expect_all(const ProductCatalog& catalog, const SearchQuery& query,
                       const std::vector<std::size_t>& expected) {
    for (const auto& configuration : search_configurations({SplitMode::custom, 2, 3})) {
        auto result = catalog.search(query, configuration.algorithm, configuration.policy);
        ASSERT_TRUE(result) << result.error().message;
        std::vector<std::size_t> actual;
        for (auto position : result->positions) actual.push_back(position);
        EXPECT_TRUE(std::is_permutation(actual.begin(), actual.end(), expected.begin(), expected.end())) << configuration_name(configuration);
        heap_sort(actual);
        EXPECT_EQ(actual, expected) << configuration_name(configuration);
    }
}

Product make_product(int id, std::string name, int price, int quantity) {
    return Product::create(id, std::move(name), price, quantity).value();
}

TEST(GuiInteger, RejectsPartialNegativeAndOverflowingInput) {
    GuiInteger field{"0"};
    EXPECT_EQ(field.value(), 0);
    for (const auto* text : {"", "-", "-1", "1.5", "12abc", "1+2", "2147483648", "4294967296", "4294967297"}) {
        field.text = text;
        EXPECT_FALSE(field.value()) << text;
        EXPECT_FALSE(field.step(1));
        EXPECT_EQ(field.text, text);
    }
    field.text.assign(1000, '9');
    EXPECT_FALSE(field.value());
    field.text = std::to_string(INT_MAX - 1);
    EXPECT_TRUE(field.step(100));
    EXPECT_EQ(field.value(), INT_MAX);
    EXPECT_FALSE(field.step(1));
}

TEST(GuiInteger, RespectsFieldBoundsAndAllowsCorrection) {
    GuiInteger count{"5001", 0, 5000};
    EXPECT_FALSE(count.value());
    count.text = "5000";
    EXPECT_EQ(count.value(), 5000);
    EXPECT_FALSE(count.step(1));
    GuiInteger ratio{"0", 1, 1000};
    EXPECT_FALSE(ratio.value());
    ratio.text = "2";
    EXPECT_TRUE(ratio.step(-100));
    EXPECT_EQ(ratio.value(), 1);
    EXPECT_FALSE(ratio.step(-1));
    ratio.text = "1001";
    EXPECT_FALSE(ratio.value());
    ratio.text = "1000";
    EXPECT_EQ(ratio.value(), 1000);
}

TEST(Product, FactoryValidationAndGetters) {
    const auto product = Product::create(7, "Кабель", 0, 0);
    ASSERT_TRUE(product);
    EXPECT_EQ(product->id(), 7);
    EXPECT_EQ(product->name(), "Кабель");
    EXPECT_EQ(product->price(), 0);
    EXPECT_EQ(product->quantity(), 0);
    EXPECT_EQ(*product, make_product(7, "Кабель", 0, 0));
    EXPECT_FALSE(product->validate());
    EXPECT_EQ(Product::create(0, "x", 0, 0).error().code, ProductErrors::invalid_id.code);
    EXPECT_EQ(Product::create(-1, "x", 0, 0).error().code, ProductErrors::invalid_id.code);
    EXPECT_EQ(Product::create(1, "", 0, 0).error().code, ProductErrors::empty_name.code);
    EXPECT_EQ(Product::create(1, "x", -1, 0).error().code, ProductErrors::invalid_price.code);
    EXPECT_EQ(Product::create(1, "x", 0, -1).error().code, ProductErrors::invalid_quantity.code);
    EXPECT_TRUE(Product{}.validate());
}

TEST(ProductCatalog, ValidationAndInsertionOrder) {
    ProductCatalog catalog;
    EXPECT_EQ(catalog.add(Product{}).error().code, CatalogErrors::invalid_product.code);
    ASSERT_TRUE(catalog.add(make_product(3, "Кабель", 0, 0)));
    ASSERT_TRUE(catalog.add(make_product(1, "Кабель", 0, 0)));
    EXPECT_EQ(catalog.add(make_product(3, "Иное", 4, 1)).error().code, CatalogErrors::duplicate_id.code);
    EXPECT_EQ(catalog.products()[0].id(), 3);
    EXPECT_EQ(catalog.products()[1].id(), 1);
    EXPECT_EQ(catalog.size(), 2u);
}

TEST(ProductCatalog, IndexLifecycle) {
    ProductCatalog catalog;
    const auto query = SearchQuery::exact(SearchField::id, 1);
    EXPECT_EQ(catalog.index_state(), IndexState::not_built);
    EXPECT_TRUE(catalog.search(query, SearchAlgorithm::linear)->positions.empty());
    EXPECT_EQ(catalog.search(query, SearchAlgorithm::tree).error().code, CatalogErrors::indexes_not_built.code);
    catalog.rebuild_indexes();
    expect_all(catalog, query, {});
    ASSERT_TRUE(catalog.add(make_product(1, "Мышь", 100, 0)));
    EXPECT_EQ(catalog.index_state(), IndexState::stale);
    EXPECT_EQ(catalog.search(query, SearchAlgorithm::linear)->positions.size(), 1u);
    EXPECT_EQ(catalog.search(query, SearchAlgorithm::binary).error().code, CatalogErrors::indexes_stale.code);
    catalog.rebuild_indexes();
    expect_all(catalog, query, {0});
    catalog.rebuild_indexes();
    expect_all(catalog, query, {0});
    ASSERT_TRUE(catalog.generate({3, 0, 10, 0, 5, 42}));
    EXPECT_EQ(catalog.index_state(), IndexState::not_built);
    catalog.clear();
    EXPECT_EQ(catalog.size(), 0u);
    EXPECT_EQ(catalog.index_state(), IndexState::not_built);
}

TEST(ProductCatalog, ViewAllIndexesInKeyAndPositionOrder) {
    ProductCatalog catalog;
    ASSERT_TRUE(catalog.replace_products({make_product(40, "B", 100, 0), make_product(10, "A", 200, 2),
                                          make_product(30, "A", 100, 5), make_product(20, "A", 100, 3)}));
    const auto original = catalog.products();
    catalog.rebuild_indexes();
    const auto check = [&](SearchField field, const std::vector<std::size_t>& positions, const std::vector<QueryValue>& keys) {
        for (const auto kind : {IndexKind::tree, IndexKind::sorted}) {
            const auto rows = catalog.index_entries(field, kind);
            ASSERT_TRUE(rows);
            ASSERT_EQ(rows->size(), positions.size());
            for (std::size_t i = 0; i < rows->size(); ++i) {
                const auto& row = (*rows)[i];
                EXPECT_EQ(row.position, positions[i]);
                EXPECT_EQ(row.key, keys[i]);
                const auto count = static_cast<std::size_t>(std::count(keys.begin(), keys.end(), keys[i]));
                EXPECT_EQ(row.group_size, kind == IndexKind::tree ? count : 1u);
            }
        }
    };
    check(SearchField::id, {1, 3, 2, 0}, {10, 20, 30, 40});
    check(SearchField::name, {1, 2, 3, 0}, {"A", "A", "A", "B"});
    check(SearchField::price, {0, 2, 3, 1}, {100, 100, 100, 200});
    check(SearchField::quantity, {0, 1, 3, 2}, {0, 2, 3, 5});
    check(SearchField::name_price, {2, 3, 1, 0}, {NamePrice{"A", 100}, NamePrice{"A", 100},
                                                  NamePrice{"A", 200}, NamePrice{"B", 100}});
    for (std::size_t i = 0; i < original.size(); ++i) EXPECT_EQ(catalog.products()[i], original[i]);
}

TEST(ProductCatalog, IndexViewRequiresCurrentIndexesAndOwnsItsRows) {
    ProductCatalog catalog;
    for (const auto kind : {IndexKind::tree, IndexKind::sorted}) {
        catalog.clear();
        const auto view = [&] { return catalog.index_entries(SearchField::price, kind); };
        EXPECT_EQ(view().error().code, CatalogErrors::indexes_not_built.code);
        catalog.rebuild_indexes();
        ASSERT_TRUE(view().value().empty());
        ASSERT_TRUE(catalog.add(make_product(1, "A", 30, 1)));
        EXPECT_EQ(view().error().code, CatalogErrors::indexes_stale.code);
        catalog.rebuild_indexes();
        const auto rows = view().value();
        ASSERT_EQ(rows.size(), 1u);
        ASSERT_TRUE(catalog.add(make_product(2, "B", 20, 2)));
        EXPECT_EQ(view().error().code, CatalogErrors::indexes_stale.code);
        catalog.rebuild_indexes();
        EXPECT_EQ(view().value()[0].position, 1u);
        EXPECT_EQ(std::get<int>(rows[0].key), 30);
        EXPECT_FALSE(catalog.index_entries(static_cast<SearchField>(99), kind));
        EXPECT_FALSE(catalog.index_entries(SearchField::price, static_cast<IndexKind>(99)));
    }
}

TEST(ProductCatalog, AllEightQueryForms) {
    ProductCatalog catalog;
    for (const auto& product : {make_product(9, "Кабель", 100, 0), make_product(2, "Кабель", 200, 5),
                                make_product(7, "Мышь", 100, 5), make_product(3, "Кабель", 100, 9), make_product(4, "кабель", 100, 0)})
        ASSERT_TRUE(catalog.add(product));
    catalog.rebuild_indexes();
    expect_all(catalog, SearchQuery::exact(SearchField::id, 9), {0});
    expect_all(catalog, SearchQuery::exact(SearchField::id, 4), {4});
    expect_all(catalog, SearchQuery::exact(SearchField::id, 8), {});
    expect_all(catalog, SearchQuery::exact(SearchField::name, std::string("Кабель")), {0, 1, 3});
    expect_all(catalog, SearchQuery::exact(SearchField::price, 100), {0, 2, 3, 4});
    expect_all(catalog, SearchQuery::exact(SearchField::quantity, 0), {0, 4});
    expect_all(catalog, SearchQuery::range(SearchField::price, 100, 200), {0, 1, 2, 3, 4});
    expect_all(catalog, SearchQuery::range(SearchField::quantity, 0, 5), {0, 1, 2, 4});
    expect_all(catalog, SearchQuery::range(SearchField::price, 200, 200), {1});
    expect_all(catalog, SearchQuery::range(SearchField::price, 101, 199), {});
    expect_all(catalog, SearchQuery::exact(SearchField::name_price, NamePrice{"Кабель", 100}), {0, 3});
    expect_all(catalog, SearchQuery::range(SearchField::name_price, NamePrice{"Кабель", 100}, NamePrice{"Кабель", 200}), {0, 1, 3});
    EXPECT_EQ(catalog.products()[0].id(), 9);
    EXPECT_EQ(catalog.products()[4].name(), "кабель");
}

TEST(ProductCatalog, InvalidQueryTypesBoundsAndEnums) {
    ProductCatalog catalog;
    const std::vector<SearchQuery> invalid{
        SearchQuery::exact(SearchField::id, std::string("1")),
        SearchQuery::exact(SearchField::name, 3),
        SearchQuery::exact(SearchField::name, std::string{}),
        SearchQuery::range(SearchField::name, std::string("a"), std::string("b")),
        SearchQuery::range(SearchField::id, 1, 3),
        SearchQuery::range(SearchField::price, 20, 10),
        SearchQuery::range(SearchField::quantity, 0, std::string("1")),
        SearchQuery::range(SearchField::name_price, NamePrice{"a", 0}, NamePrice{"b", 10}),
        SearchQuery::exact(SearchField::id, 0),
        SearchQuery::exact(SearchField::price, -1),
        SearchQuery::exact(SearchField::name_price, NamePrice{"", 0}),
        {SearchField::price, SearchKind::exact, 0, 1},
        {SearchField::price, SearchKind::range, 0, std::nullopt},
        {static_cast<SearchField>(99), SearchKind::exact, 0, std::nullopt},
        {SearchField::price, static_cast<SearchKind>(99), 0, std::nullopt}
    };
    for (const auto& query : invalid) EXPECT_FALSE(catalog.search(query, SearchAlgorithm::linear));
    EXPECT_EQ(catalog.search(SearchQuery::exact(SearchField::price, 1), static_cast<SearchAlgorithm>(99)).error().code, CatalogErrors::unknown_algorithm.code);
}

TEST(ProductCatalog, ReproducibleGenerationAndAtomicValidation) {
    ProductCatalog a;
    ProductCatalog b;
    const GenerationOptions options{200, 10, 20, 0, 5, 37};
    ASSERT_TRUE(a.generate(options));
    ASSERT_TRUE(b.generate(options));
    std::vector<int> ids;
    for (std::size_t i = 0; i < a.size(); ++i) {
        EXPECT_EQ(a.products()[i], b.products()[i]);
        EXPECT_GE(a.products()[i].price(), 10);
        EXPECT_LE(a.products()[i].price(), 20);
        EXPECT_GE(a.products()[i].quantity(), 0);
        EXPECT_LE(a.products()[i].quantity(), 5);
        ids.push_back(a.products()[i].id());
    }
    const auto original_ids = ids;
    heap_sort(ids);
    EXPECT_TRUE(std::is_sorted(ids.begin(), ids.end()));
    EXPECT_TRUE(std::is_permutation(ids.begin(), ids.end(), original_ids.begin(), original_ids.end()));
    EXPECT_EQ(std::adjacent_find(ids.begin(), ids.end()), ids.end());
    EXPECT_FALSE(a.generate({10, 20, 10, 0, 1, 42}));
    EXPECT_FALSE(a.generate({10, 0, 10, -1, 1, 42}));
    EXPECT_FALSE(a.generate({static_cast<std::size_t>(std::numeric_limits<int>::max()) + 1, 0, 1, 0, 1, 42}));
    EXPECT_EQ(a.size(), 200u);
    ASSERT_TRUE(a.generate({0, 0, 0, 0, 0, 42}));
    a.rebuild_indexes();
    expect_all(a, SearchQuery::exact(SearchField::price, 0), {});
}

TEST(ProductCatalog, SeededRandomizedDifferentialAllFields) {
    std::mt19937 random(91);
    for (int trial = 0; trial < 15; ++trial) {
        ProductCatalog catalog;
        ASSERT_TRUE(catalog.generate({random() % 75, 0, 15, 0, 5, static_cast<std::uint32_t>(random())}));
        catalog.rebuild_indexes();
        std::vector<SearchQuery> queries;
        for (int value = 0; value < 18; ++value) {
            queries.push_back(SearchQuery::exact(SearchField::price, value));
            queries.push_back(SearchQuery::exact(SearchField::quantity, value));
            queries.push_back(SearchQuery::exact(SearchField::id, value + 1));
            queries.push_back(SearchQuery::range(SearchField::price, value, value + 3));
            queries.push_back(SearchQuery::range(SearchField::quantity, value, value + 2));
            queries.push_back(SearchQuery::exact(SearchField::name_price, NamePrice{"Кабель", value}));
            queries.push_back(SearchQuery::range(SearchField::name_price, NamePrice{"Кабель", value}, NamePrice{"Кабель", value + 3}));
        }
        queries.push_back(SearchQuery::exact(SearchField::name, std::string("Кабель")));
        queries.push_back(SearchQuery::exact(SearchField::name, std::string("Нет такого товара")));
        for (const auto& query : queries) {
            const auto reference = catalog.search(query, SearchAlgorithm::linear);
            ASSERT_TRUE(reference);
            for (const auto& configuration : search_configurations({SplitMode::custom, 9, 1})) {
                const auto result = catalog.search(query, configuration.algorithm, configuration.policy);
                ASSERT_TRUE(result);
                EXPECT_TRUE(same_positions(*reference, *result));
            }
        }
    }
}

TEST(ProductCatalog, ReplaceIsCheckedAndPreservesStateOnFailure) {
    ProductCatalog catalog;
    ASSERT_TRUE(catalog.generate({20, 0, 10, 0, 4, 42}));
    catalog.rebuild_indexes();
    const auto original = catalog.products();
    const auto times = catalog.build_times();
    auto duplicate = original;
    duplicate.push_back(original[0]);
    EXPECT_EQ(catalog.replace_products(std::move(duplicate)).error().code, CatalogErrors::duplicate_id.code);
    EXPECT_FALSE(catalog.replace_products(DynamicArray<Product>{Product{}}));
    EXPECT_EQ(catalog.index_state(), IndexState::current);
    EXPECT_EQ(catalog.build_times().tree_ms, times.tree_ms);
    ASSERT_EQ(catalog.size(), original.size());
    for (std::size_t i = 0; i < original.size(); ++i) EXPECT_EQ(catalog.products()[i], original[i]);
    ASSERT_TRUE(catalog.replace_products({make_product(9, "A", 0, 0), make_product(3, "B", 1, 1)}));
    EXPECT_EQ(catalog.products()[0].id(), 9);
    EXPECT_EQ(catalog.products()[1].id(), 3);
    EXPECT_EQ(catalog.index_state(), IndexState::not_built);
    EXPECT_EQ(catalog.build_times().tree_ms, 0);
    catalog.rebuild_indexes();
    EXPECT_EQ(catalog.index_statistics(SearchField::id)->unique_keys, 2u);
    EXPECT_EQ(catalog.index_statistics(SearchField::id)->tree_height, 1u);
}

TEST(ProductCatalog, BinaryPolicyValidationAndEmptySuccess) {
    ProductCatalog catalog;
    catalog.rebuild_indexes();
    const auto query = SearchQuery::exact(SearchField::price, 0);
    for (const auto policy : {SplitPolicy{SplitMode::custom, 0, 1}, {SplitMode::custom, 1, 1001}, {static_cast<SplitMode>(99)}})
        EXPECT_EQ(catalog.search(query, SearchAlgorithm::binary, policy).error().code, CatalogErrors::invalid_split.code);
    const auto found = catalog.search(query, SearchAlgorithm::binary, {SplitMode::custom, 1, 1000});
    ASSERT_TRUE(found);
    EXPECT_TRUE(found->positions.empty());
    EXPECT_FALSE(catalog.index_statistics(static_cast<SearchField>(99)));
}

TEST(ProductCatalog, FailedAddPreservesCurrentIndexesAndBuildTimes) {
    ProductCatalog catalog;
    ASSERT_TRUE(catalog.add(make_product(1, "Товар", 0, 0)));
    catalog.rebuild_indexes();
    const auto times = catalog.build_times();
    EXPECT_FALSE(catalog.add(make_product(1, "Другой товар", 3, 5)));
    EXPECT_FALSE(catalog.add(Product{}));
    EXPECT_EQ(catalog.size(), 1u);
    EXPECT_EQ(catalog.index_state(), IndexState::current);
    EXPECT_EQ(catalog.build_times().tree_ms, times.tree_ms);
    expect_all(catalog, SearchQuery::exact(SearchField::id, 1), {0});
}

TEST(SearchResult, ComparisonDetectsWrongAndRepeatedPositions) {
    EXPECT_TRUE(same_positions({{0, 3, 2}}, {{2, 0, 3}}));
    EXPECT_FALSE(same_positions({{0, 3, 2}}, {{0, 0, 2}}));
    EXPECT_FALSE(same_positions({{0, 2}}, {{0, 2, 2}}));
    EXPECT_FALSE(same_positions({{0, 2}}, {{0, 3}}));
}

TEST(ProductCatalog, StandaloneValidationAndErrorPriority) {
    ProductCatalog catalog;
    EXPECT_FALSE(SearchQuery{}.validate());
    for (const auto& query : {SearchQuery::exact(SearchField::id, 0),
                              SearchQuery::exact(SearchField::name, 15),
                              SearchQuery::range(SearchField::price, 6, 2),
                              SearchQuery::range(SearchField::name_price, NamePrice{"A", 0}, NamePrice{"B", 2})}) {
        const auto error = query.validate();
        ASSERT_TRUE(error);
        EXPECT_EQ(catalog.search(query, SearchAlgorithm::tree).error().code, error->code);
        EXPECT_EQ(catalog.search(query, SearchAlgorithm::binary, {SplitMode::custom, 0, 0}).error().code, error->code);
    }
}

TEST(ProductCatalog, TransferKeepsIndexesAndAllowsReusingSource) {
    ProductCatalog source;
    ASSERT_TRUE(source.add(make_product(9, "Мышь", 20, 1)));
    source.rebuild_indexes();
    ProductCatalog destination(std::move(source));
    const auto query = SearchQuery::exact(SearchField::id, 9);
    expect_all(destination, query, {0});
    EXPECT_EQ(source.index_state(), IndexState::not_built);
    EXPECT_TRUE(source.search(query, SearchAlgorithm::linear).value().positions.empty());
    ASSERT_TRUE(source.add(make_product(9, "Кабель", 50, 0)));
    source.rebuild_indexes();
    expect_all(source, query, {0});
    destination = std::move(source);
    EXPECT_EQ(destination.products()[0].name(), "Кабель");
    ASSERT_TRUE(source.generate({5}));
    source.rebuild_indexes();
    EXPECT_EQ(source.index_statistics(SearchField::id).value().unique_keys, 5u);
}
