#pragma once

#include "product_catalog.hpp"

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

struct ExperimentError {
    int code;
    std::string_view message;
};
struct ExperimentErrors {
    static constexpr ExperimentError invalid_options{1, "Invalid sizes, query count or repetition count"};
    static constexpr ExperimentError invalid_split{2, "Expected a custom split ratio with components between 1 and 1000"};
    static constexpr ExperimentError invalid_query{3, "Invalid comparison query"};
    static constexpr ExperimentError indexes_unavailable{4, "Comparison requires up-to-date indexes"};
    static constexpr ExperimentError mismatch{5, "Search result does not match the linear reference"};
    static constexpr ExperimentError export_error{6, "Cannot write CSV"};
};
template <typename T>
using ExperimentResult = std::expected<T, ExperimentError>;

struct SearchConfiguration {
    SearchAlgorithm algorithm{SearchAlgorithm::linear};
    SplitPolicy policy;
};
[[nodiscard]] DynamicArray<SearchConfiguration> search_configurations(const SplitPolicy& custom);
const char* configuration_name(const SearchConfiguration& configuration);

struct Measurement {
    std::size_t size = 0;
    std::optional<std::size_t> unique_keys;
    std::optional<std::size_t> tree_height;
    std::optional<std::uint32_t> seed;
    std::string order;
    std::string keys;
    std::string field;
    std::string kind;
    std::string scenario;
    std::string algorithm;
    std::optional<SplitMode> split_mode;
    std::optional<int> split_left;
    std::optional<int> split_right;
    std::string metric;
    double median_ns = 0;
    std::size_t queries = 0;
    int repetitions = 0;
    std::optional<double> matches_mean;
    bool verified = false;
    std::string run_id;
    std::string build_mode;
};

struct BenchmarkOptions {
    DynamicArray<std::size_t> sizes{100, 1000, 3000};
    std::size_t query_count = 64;
    int repetitions = 5;
    std::uint32_t seed = 42;
    SplitPolicy custom_split{SplitMode::custom, 2, 3};
};

[[nodiscard]] ExperimentResult<DynamicArray<Measurement>> run_benchmarks(const BenchmarkOptions& options);
[[nodiscard]] ExperimentResult<DynamicArray<Measurement>> compare_catalog(const ProductCatalog& catalog,
    const SearchQuery& query, std::size_t batch = 32, int repetitions = 5,
    const SplitPolicy& custom = {SplitMode::custom, 2, 3});
[[nodiscard]] ExperimentResult<void> export_csv(const std::filesystem::path& path,
                                              const DynamicArray<Measurement>& measurements);
