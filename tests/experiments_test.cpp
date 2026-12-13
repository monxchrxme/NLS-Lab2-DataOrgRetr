#include "lab2/experiments.hpp"
#include <gtest/gtest.h>

#include <cmath>
#include <fstream>
#include <random>
#include <string>

TEST(Experiments, FullSmallSweepAndCsv) {
    const auto rows = run_benchmarks({{1, 2, 16}, 4, 3, 42, {SplitMode::custom, 9, 1}});
    ASSERT_TRUE(rows);
    std::size_t builds = 0;
    bool half = false;
    bool golden = false;
    bool custom = false;
    for (const auto& row : *rows) {
        EXPECT_TRUE(row.verified);
        EXPECT_TRUE(std::isfinite(row.median_ns));
        EXPECT_GE(row.median_ns, 0);
        ASSERT_TRUE(row.unique_keys);
        EXPECT_GT(*row.unique_keys, 0u);
        EXPECT_LE(*row.unique_keys, row.size);
        EXPECT_EQ(row.seed, 42u);
        EXPECT_EQ(row.field, "synthetic_price");
        EXPECT_FALSE(row.run_id.empty());
        if (row.algorithm == "Tree") {
            ASSERT_TRUE(row.tree_height);
            EXPECT_LT(*row.tree_height, *row.unique_keys);
        } else EXPECT_FALSE(row.tree_height);
        if (row.metric == "build") {
            ++builds;
            EXPECT_FALSE(row.split_mode);
            EXPECT_FALSE(row.matches_mean);
        } else {
            ASSERT_TRUE(row.matches_mean);
            if (row.scenario == "miss") EXPECT_EQ(*row.matches_mean, 0);
            else EXPECT_GT(*row.matches_mean, 0);
        }
        if (row.split_mode == SplitMode::custom) {
            custom = true;
            EXPECT_EQ(row.split_left, 9);
            EXPECT_EQ(row.split_right, 1);
        } else {
            EXPECT_FALSE(row.split_left);
            EXPECT_FALSE(row.split_right);
        }
        half |= row.split_mode == SplitMode::half;
        golden |= row.split_mode == SplitMode::golden_section;
    }
    EXPECT_TRUE(half && golden && custom);
    EXPECT_EQ(builds, 3u * 2 * 3 * 2); // One build per physical structure, independent of split modes.
    auto quoted = *rows;
    quoted[0].scenario = "quoted,\"value\"";
    const auto path = std::filesystem::temp_directory_path() / ("lab2-csv-" + std::to_string(std::random_device{}()) + ".csv");
    ASSERT_TRUE(export_csv(path, quoted));
    std::ifstream input(path);
    std::string line;
    std::getline(input, line);
    EXPECT_NE(line.find("tree_height"), std::string::npos);
    EXPECT_NE(line.find("split_left,split_right"), std::string::npos);
    EXPECT_NE(line.find("matches_mean"), std::string::npos);
    std::getline(input, line);
    EXPECT_NE(line.find("\"quoted,\"\"value\"\"\""), std::string::npos);
    std::size_t count = 1;
    while (std::getline(input, line)) ++count;
    EXPECT_EQ(count, rows->size());
    input.close();
    std::filesystem::remove(path);
}

TEST(Experiments, CatalogComparisonAndInvalidOptions) {
    ProductCatalog catalog;
    ASSERT_TRUE(catalog.generate({30, 0, 10, 0, 4, 42}));
    const auto query = SearchQuery::range(SearchField::quantity, 0, 1);
    EXPECT_EQ(compare_catalog(catalog, query, 4, 3).error().code, ExperimentErrors::indexes_unavailable.code);
    catalog.rebuild_indexes();
    const auto rows = compare_catalog(catalog, query, 4, 3, {SplitMode::custom, 1, 9});
    ASSERT_TRUE(rows);
    EXPECT_EQ(rows->size(), 7u);
    EXPECT_EQ((*rows)[0].field, "quantity");
    EXPECT_GT(*(*rows)[0].unique_keys, 0u);
    for (const auto& row : *rows) {
        EXPECT_TRUE(row.verified);
        EXPECT_FALSE(row.seed); // The catalog API does not claim data provenance.
        if (row.metric == "build") {
            EXPECT_FALSE(row.unique_keys);
            EXPECT_FALSE(row.tree_height);
            EXPECT_FALSE(row.split_mode);
            EXPECT_EQ(row.repetitions, 1);
        }
    }
    EXPECT_FALSE(run_benchmarks({{0}, 4, 3, 42}));
    EXPECT_FALSE(run_benchmarks({{10001}, 4, 3, 42}));
    EXPECT_FALSE(run_benchmarks({{1}, 0, 3, 42}));
    EXPECT_FALSE(run_benchmarks({{1}, 4, 0, 42}));
    EXPECT_FALSE(run_benchmarks({{1, 1}, 4, 3, 42}));
    EXPECT_FALSE(run_benchmarks({{1}, 4, 3, 42, {SplitMode::custom, 1001, 1}}));
    EXPECT_FALSE(compare_catalog(catalog, SearchQuery::range(SearchField::price, 10, 0), 4, 3));
    EXPECT_FALSE(compare_catalog(catalog, query, 0, 3));
    EXPECT_FALSE(compare_catalog(catalog, query, 4, 3, {SplitMode::custom, 0, 1}));
    EXPECT_FALSE(export_csv(std::filesystem::temp_directory_path(), *rows));
}
