#include <lab2/heap_sort.hpp>
#include "lab2/experiments.hpp"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iomanip>
#include <cassert>
#include <locale>
#include <system_error>
#include <random>
#include <stdexcept>

static volatile std::uint64_t benchmark_sink = 0;

void consume(const SearchResult& result) {
    std::uint64_t checksum = result.positions.size();
    for (auto position : result.positions) checksum = checksum * 131 + position;
    benchmark_sink = benchmark_sink ^ checksum;
}

double median(DynamicArray<double> samples) {
    heap_sort(samples);
    const auto middle = samples.size() / 2;
    return samples.size() % 2 ? samples[middle] : (samples[middle - 1] + samples[middle]) / 2;
}

bool valid_measurement_options(std::size_t batch, int repetitions) {
    return batch >= 1 && batch <= 10000 && repetitions >= 3 && repetitions <= 31;
}

DynamicArray<SearchConfiguration> search_configurations(const SplitPolicy& custom) {
    assert(custom.mode == SplitMode::custom && custom.valid());
    return {{SearchAlgorithm::linear, {}}, {SearchAlgorithm::tree, {}},
            {SearchAlgorithm::binary, {}}, {SearchAlgorithm::binary, {SplitMode::golden_section}},
            {SearchAlgorithm::binary, custom}};
}

const char* configuration_name(const SearchConfiguration& configuration) {
    switch (configuration.algorithm) {
    case SearchAlgorithm::linear: return "Linear";
    case SearchAlgorithm::tree: return "Tree";
    case SearchAlgorithm::binary:
        switch (configuration.policy.mode) {
        case SplitMode::half: return "Binary Half";
        case SplitMode::golden_section: return "Binary Golden Section";
        case SplitMode::custom: return "Binary Custom";
        }
    }
    throw std::logic_error("Invalid internal search configuration");
}

void set_configuration(Measurement& row, const SearchConfiguration& configuration) {
    row.algorithm = configuration_name(configuration);
    if (configuration.algorithm == SearchAlgorithm::binary) {
        row.split_mode = configuration.policy.mode;
        if (configuration.policy.mode == SplitMode::custom) {
            row.split_left = configuration.policy.left;
            row.split_right = configuration.policy.right;
        }
    }
}

Measurement measurement_base() {
    Measurement row;
    row.run_id = std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
#ifdef LAB2_WITH_SANITIZERS
    row.build_mode = "sanitized";
#elif defined(NDEBUG)
    row.build_mode = "release";
#else
    row.build_mode = "debug";
#endif
    return row;
}

template <typename Search>
double measure_queries(Search search, std::size_t batch, int repetitions) {
    for (std::size_t i = 0; i < batch; ++i) consume(search(i)); // Warm-up, not timed.
    DynamicArray<double> samples;
    DynamicArray<SearchResult> outputs;
    outputs.resize(batch);
    for (int repeat = 0; repeat < repetitions; ++repeat) {
        // Destroy previous outputs outside the timed section.
        for (auto& output : outputs) output = {};
        const auto start = std::chrono::steady_clock::now();
        for (std::size_t i = 0; i < batch; ++i) outputs[i] = search(i);
        const auto finish = std::chrono::steady_clock::now();
        samples.push_back(std::chrono::duration<double, std::nano>(finish - start).count() /
                          static_cast<double>(batch));
        for (const auto& output : outputs) consume(output);
    }
    return median(std::move(samples));
}

std::string field_name(SearchField field) {
    switch (field) {
    case SearchField::id: return "id";
    case SearchField::name: return "name";
    case SearchField::price: return "price";
    case SearchField::quantity: return "quantity";
    case SearchField::name_price: return "name_price";
    }
    throw std::logic_error("Invalid validated field");
}

ExperimentResult<DynamicArray<Measurement>> compare_catalog(const ProductCatalog& catalog, const SearchQuery& query,
        std::size_t batch, int repetitions, const SplitPolicy& custom) {
    if (!valid_measurement_options(batch, repetitions)) return std::unexpected(ExperimentErrors::invalid_options);
    if (custom.mode != SplitMode::custom || !custom.valid()) return std::unexpected(ExperimentErrors::invalid_split);
    if (query.validate()) return std::unexpected(ExperimentErrors::invalid_query);
    if (catalog.index_state() != IndexState::current) return std::unexpected(ExperimentErrors::indexes_unavailable);
    const auto reference = catalog.search(query, SearchAlgorithm::linear);
    const auto statistics = catalog.index_statistics(query.field);
    if (!reference || !statistics) return std::unexpected(ExperimentErrors::invalid_query);
    auto base = measurement_base();
    base.size = catalog.size();
    base.unique_keys = statistics->unique_keys;
    base.field = field_name(query.field);
    base.order = "catalog";
    base.keys = "catalog";
    base.kind = query.kind == SearchKind::exact ? "exact" : "range";
    base.scenario = "current_query";
    base.metric = "search";
    base.queries = batch;
    base.repetitions = repetitions;
    base.matches_mean = static_cast<double>(reference->positions.size());
    DynamicArray<Measurement> rows;
    for (const auto& configuration : search_configurations(custom)) {
        const auto result = catalog.search(query, configuration.algorithm, configuration.policy);
        if (!result || !same_positions(*reference, *result)) return std::unexpected(ExperimentErrors::mismatch);
        auto row = base;
        set_configuration(row, configuration);
        if (configuration.algorithm == SearchAlgorithm::tree) row.tree_height = statistics->tree_height;
        row.median_ns = measure_queries([&](std::size_t) {
            auto found = catalog.search(query, configuration.algorithm, configuration.policy);
            // Inputs and the immutable catalog were checked above. A failure now is an internal error.
            if (!found) throw std::logic_error("Validated catalog search failed during measurement");
            return std::move(*found);
        }, batch, repetitions);
        row.verified = true;
        rows.push_back(std::move(row));
    }
    for (const bool tree : {true, false}) {
        auto row = measurement_base();
        row.run_id = base.run_id;
        row.size = catalog.size();
        row.order = row.keys = "catalog";
        row.field = "all_five";
        row.kind = row.metric = "build";
        row.scenario = "last_rebuild_single";
        row.algorithm = tree ? "Tree" : "Sorted";
        row.repetitions = 1;
        row.verified = true;
        row.median_ns = (tree ? catalog.build_times().tree_ms : catalog.build_times().sorted_ms) * 1e6;
        rows.push_back(std::move(row));
    }
    return rows;
}

DynamicArray<int> make_keys(std::size_t count, bool duplicates, const std::string& order,
                                  std::uint32_t seed) {
    DynamicArray<int> values(count);
    for (std::size_t i = 0; i < count; ++i)
        values.push_back(static_cast<int>((duplicates ? i % 32 : i) * 2 + 2));
    heap_sort(values);
    if (order == "descending") std::reverse(values.begin(), values.end());
    else if (order == "random") {
        std::mt19937 random(seed);
        std::shuffle(values.begin(), values.end(), random);
    }
    return values;
}

template <typename Index>
double measure_build(const DynamicArray<int>& keys, int repetitions) {
    const auto identity = [](int key) { return key; };
    { Index warm; warm.build(keys, identity); }
    DynamicArray<double> samples;
    for (int repeat = 0; repeat < repetitions; ++repeat) {
        Index index;
        const auto start = std::chrono::steady_clock::now();
        index.build(keys, identity);
        const auto finish = std::chrono::steady_clock::now();
        samples.push_back(std::chrono::duration<double, std::nano>(finish - start).count());
        // The object remains alive through the end timestamp.
        consume({index.exact(keys[0])});
    }
    return median(std::move(samples));
}

struct NumericQuery {
    int low;
    int high;
    bool exact;
};

ExperimentResult<DynamicArray<Measurement>> run_benchmarks(const BenchmarkOptions& options) {
    if (!valid_measurement_options(options.query_count, options.repetitions) || options.sizes.empty())
        return std::unexpected(ExperimentErrors::invalid_options);
    if (options.custom_split.mode != SplitMode::custom || !options.custom_split.valid())
        return std::unexpected(ExperimentErrors::invalid_split);
    for (const auto size : options.sizes)
        if (size == 0 || size > 10000) return std::unexpected(ExperimentErrors::invalid_options);
    auto sorted_sizes = options.sizes;
    if (sorted_sizes.size() > 1) {
        heap_sort(sorted_sizes);
        for (std::size_t i = 1; i < sorted_sizes.size(); ++i)
            if (sorted_sizes[i] == sorted_sizes[i - 1]) return std::unexpected(ExperimentErrors::invalid_options);
    }
    const auto run = measurement_base();
    const auto configurations = search_configurations(options.custom_split);
    DynamicArray<Measurement> rows;
    for (const auto size : options.sizes) {
        for (const bool duplicates : {false, true}) {
            for (const std::string order : {"ascending", "descending", "random"}) {
                const auto keys = make_keys(size, duplicates, order, options.seed);
                TreeIndex<int> tree;
                SortedIndex<int> sorted;
                const auto identity = [](int key) { return key; };
                tree.build(keys, identity);
                sorted.build(keys, identity);
                auto base = run;
                base.size = size;
                base.unique_keys = tree.unique_keys();
                base.field = "synthetic_price";
                const auto tree_height = tree.height();
                base.seed = options.seed;
                base.order = order;
                base.keys = duplicates ? "duplicates" : "unique";
                base.repetitions = options.repetitions;

                const auto execute = [&](const NumericQuery& query, const SearchConfiguration& configuration) -> SearchResult {
                    const auto algorithm = configuration.algorithm;
                    if (algorithm == SearchAlgorithm::linear) {
                        SearchResult result;
                        for (std::size_t i = 0; i < keys.size(); ++i)
                            if (query.low <= keys[i] && keys[i] <= query.high) result.positions.push_back(i);
                        return result;
                    }
                    if (algorithm == SearchAlgorithm::tree)
                        return {query.exact ? tree.exact(query.low) : tree.range(query.low, query.high)};
                    const auto& policy = configuration.policy;
                    return {query.exact ? sorted.exact(query.low, policy) : sorted.range(query.low, query.high, policy)};
                };

                // Validate the built indices for every distinct key, including all duplicate groups.
                for (std::size_t i = 0; i < *base.unique_keys; ++i) {
                    const auto key = static_cast<int>(i * 2 + 2);
                    const NumericQuery query{key, key, true};
                    const auto reference = execute(query, configurations[0]);
                    for (const auto& configuration : configurations)
                        if (!same_positions(reference, execute(query, configuration))) return std::unexpected(ExperimentErrors::mismatch);
                }
                for (const bool is_tree : {true, false}) {
                    auto row = base;
                    row.algorithm = is_tree ? "Tree" : "Sorted";
                    if (is_tree) row.tree_height = tree_height;
                    row.kind = "build";
                    row.scenario = "all_keys";
                    row.metric = "build";
                    row.verified = true;
                    row.median_ns = is_tree ? measure_build<TreeIndex<int>>(keys, options.repetitions) :
                                               measure_build<SortedIndex<int>>(keys, options.repetitions);
                    rows.push_back(std::move(row));
                }

                for (const std::string scenario : {"hit", "miss", "range_01", "range_10", "range_50"}) {
                    const bool exact = scenario == "hit" || scenario == "miss";
                    DynamicArray<NumericQuery> queries;
                    std::mt19937 random(options.seed + 1);
                    std::uniform_int_distribution<std::size_t> choose(0, *base.unique_keys - 1);
                    const double fraction = scenario == "range_01" ? .01 : scenario == "range_10" ? .10 : .50;
                    const auto width = std::max<std::size_t>(1, static_cast<std::size_t>(static_cast<double>(*base.unique_keys) * fraction));
                    for (std::size_t i = 0; i < options.query_count; ++i) {
                        auto key_index = choose(random);
                        if (!exact) key_index %= *base.unique_keys - width + 1;
                        const auto low = static_cast<int>(key_index * 2 + 2) + (scenario == "miss" ? 1 : 0);
                        queries.push_back({low, exact ? low : low + static_cast<int>((width - 1) * 2), exact});
                    }
                    DynamicArray<SearchResult> references;
                    for (const auto& query : queries) references.push_back(execute(query, configurations[0]));
                    double matches_sum = 0;
                    for (const auto& reference : references) matches_sum += static_cast<double>(reference.positions.size());
                    for (const auto& configuration : configurations) {
                        for (std::size_t i = 0; i < queries.size(); ++i)
                            if (!same_positions(references[i], execute(queries[i], configuration)))
                                return std::unexpected(ExperimentErrors::mismatch);
                        auto row = base;
                        set_configuration(row, configuration);
                        if (configuration.algorithm == SearchAlgorithm::tree) row.tree_height = tree_height;
                        row.matches_mean = matches_sum / static_cast<double>(queries.size());
                        row.kind = exact ? "exact" : "range";
                        row.scenario = scenario;
                        row.metric = "search";
                        row.queries = queries.size();
                        row.verified = true;
                        row.median_ns = measure_queries([&](std::size_t i) { return execute(queries[i], configuration); },
                                                       queries.size(), options.repetitions);
                        rows.push_back(std::move(row));
                    }
                }
            }
        }
    }
    return rows;
}

std::string csv_text(const std::string& value) {
    std::string result = "\"";
    for (const char ch : value) {
        if (ch == '"') result += '"';
        result += ch;
    }
    return result + '"';
}

template <typename T>
void csv_optional(std::ostream& output, const std::optional<T>& value) {
    if (value) output << *value;
}

ExperimentResult<void> export_csv(const std::filesystem::path& path, const DynamicArray<Measurement>& measurements) {
    std::error_code error;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), error);
        if (error) return std::unexpected(ExperimentErrors::export_error);
    }
    std::ofstream output(path);
    if (!output) return std::unexpected(ExperimentErrors::export_error);
    output.imbue(std::locale::classic());
    output << "size,unique_keys,tree_height,seed,order,keys,field,kind,scenario,algorithm,split_mode,split_left,split_right,metric,unit,median_ns,queries,repetitions,matches_mean,verified,run_id,build_mode\n";
    output << std::setprecision(12);
    for (const auto& row : measurements) {
        output << row.size << ',';
        csv_optional(output, row.unique_keys); output << ',';
        csv_optional(output, row.tree_height); output << ',';
        csv_optional(output, row.seed); output << ',';
        output << csv_text(row.order) << ',' << csv_text(row.keys) << ',' << csv_text(row.field) << ','
               << csv_text(row.kind) << ',' << csv_text(row.scenario) << ',' << csv_text(row.algorithm) << ',';
        if (row.split_mode) {
            switch (*row.split_mode) {
            case SplitMode::half: output << "half"; break;
            case SplitMode::golden_section: output << "golden_section"; break;
            case SplitMode::custom: output << "custom"; break;
            }
        }
        output << ','; csv_optional(output, row.split_left);
        output << ','; csv_optional(output, row.split_right);
        output << ',' << csv_text(row.metric) << ",ns," << row.median_ns << ',' << row.queries << ',' << row.repetitions << ',';
        csv_optional(output, row.matches_mean);
        output << ',' << (row.verified ? "true" : "false") << ',' << csv_text(row.run_id) << ',' << csv_text(row.build_mode) << '\n';
    }
    output.flush();
    if (!output) return std::unexpected(ExperimentErrors::export_error);
    output.close();
    if (!output) return std::unexpected(ExperimentErrors::export_error);
    return {};
}
