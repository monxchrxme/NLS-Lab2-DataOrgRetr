#include "lab2/experiments.hpp"

#include <charconv>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include <string_view>

std::optional<std::size_t> parse_number(std::string_view text) {
    std::size_t value = 0;
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
    if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size()) return std::nullopt;
    return value;
}

int main(int argc, char** argv) {
    try {
        BenchmarkOptions options;
        std::filesystem::path output = "results/v2/benchmark.csv";
        const auto bad_argument = [] {
            std::cerr << "Invalid arguments; use --help. Integers must be nonnegative and within the documented limits.\n";
            return 1;
        };
        for (int i = 1; i < argc; ++i) {
            const std::string option = argv[i];
            if (option == "--help") {
                std::cout << "lab2_benchmark [--output path] [--sizes 100,1000,3000] [--queries 64] [--repetitions 5] [--seed 42] [--split-left 2] [--split-right 3]\n"
                          << "Sizes: 1..10000; queries: 1..10000; repetitions: 3..31; split components: 1..1000.\n";
                return 0;
            }
            if (++i >= argc) return bad_argument();
            const std::string value = argv[i];
            if (option == "--output") { output = value; continue; }
            if (option == "--sizes") {
                options.sizes.clear();
                std::size_t start = 0;
                do {
                    const auto comma = value.find(',', start);
                    const auto number = parse_number(std::string_view(value).substr(start, comma - start));
                    if (!number) return bad_argument();
                    options.sizes.push_back(*number);
                    if (comma == std::string::npos) break;
                    start = comma + 1;
                } while (true);
                continue;
            }
            const auto number = parse_number(value);
            if (!number) return bad_argument();
            if (option == "--queries") options.query_count = *number;
            else if (option == "--repetitions") {
                if (*number > 31) return bad_argument();
                options.repetitions = static_cast<int>(*number);
            } else if (option == "--seed") {
                if (*number > std::numeric_limits<std::uint32_t>::max()) return bad_argument();
                options.seed = static_cast<std::uint32_t>(*number);
            } else if (option == "--split-left" || option == "--split-right") {
                if (*number < 1 || *number > 1000) return bad_argument();
                if (option == "--split-left") options.custom_split.left = static_cast<int>(*number);
                else options.custom_split.right = static_cast<int>(*number);
            } else return bad_argument();
        }
#ifndef NDEBUG
        std::cerr << "Warning: use a Release build for meaningful measurements.\n";
#endif
        const auto measurements = run_benchmarks(options);
        if (!measurements) { std::cerr << measurements.error().message << '\n'; return 1; }
        if (auto saved = export_csv(output, *measurements); !saved) {
            std::cerr << saved.error().message << '\n';
            return 1;
        }
        std::cout << "Verified and exported " << measurements->size() << " measurements to " << output << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Critical failure: " << error.what() << '\n';
        return 1;
    }
}
