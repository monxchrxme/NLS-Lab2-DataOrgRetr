#include "lab2/product_catalog.hpp"
#include "lab2/product_storage.hpp"
#include <gtest/gtest.h>

#include <fstream>
#include <random>
#include <sstream>
#include <string>

struct StorageTestDirectory {
    std::filesystem::path path;
    StorageTestDirectory() {
        for (int attempt = 0; attempt < 16; ++attempt) {
            auto candidate = std::filesystem::temp_directory_path() / ("lab2-storage-" + std::to_string(std::random_device{}()));
            if (std::filesystem::create_directory(candidate)) { path.swap(candidate); return; }
        }
        throw std::runtime_error("Cannot create a unique test directory");
    }
    ~StorageTestDirectory() {
        std::error_code error;
        std::filesystem::remove_all(path, error);
    }
};

DynamicArray<Product> storage_sample() {
    return {Product::create(7, "Кабель \\\"USB\\\" C:\\box", 99, 0).value(),
            Product::create(2, "Мышь с пробелами", 0, 3).value()};
}

std::string read_test_file(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

TEST(ProductStorage, FileAndStreamRoundTripPreserveEveryFieldAndOrder) {
    const auto sample = storage_sample();
    StorageTestDirectory directory;
    const auto path = directory.path / "каталог.products";
    ASSERT_TRUE(save_products(path, sample));
    auto loaded = load_products(path);
    ASSERT_TRUE(loaded);
    ASSERT_EQ(loaded->size(), sample.size());
    for (std::size_t i = 0; i < sample.size(); ++i) EXPECT_EQ((*loaded)[i], sample[i]);
    std::ostringstream encoded;
    ASSERT_TRUE(write_products(encoded, sample));
    EXPECT_EQ(encoded.str(), read_test_file(path));
    std::istringstream input(encoded.str());
    const auto restored = read_products(input);
    ASSERT_TRUE(restored);
    EXPECT_EQ((*restored)[0], sample[0]);
    ASSERT_TRUE(save_products(path, {})); // Replace an existing file without deleting it first.
    const auto empty = load_products(path);
    ASSERT_TRUE(empty);
    EXPECT_TRUE(empty->empty());
}

TEST(ProductStorage, RejectsMalformedCountsRecordsAndTrailingData) {
    const char* invalid[] = {
        "", "BAD 0", "PRODUCTS1", "PRODUCTS1 -1", "PRODUCTS1 100001", "PRODUCTS1 99999999999999999999999999999",
        "PRODUCTS1 2", "PRODUCTS1 1 #", "PRODUCTS1 0 extra", "PRODUCTS1 1 \"1\"",
        "PRODUCTS1 1 \"1 \\\"name\\\" 0\"", "PRODUCTS1 1 \"x \\\"name\\\" 0 0\"",
        "PRODUCTS1 1 \"0 \\\"name\\\" 0 0\"", "PRODUCTS1 1 \"1 \\\"\\\" 0 0\"",
        "PRODUCTS1 1 \"1 \\\"name\\\" -1 0\"", "PRODUCTS1 1 \"1 \\\"name\\\" 0 -1\"",
        "PRODUCTS1 1 \"1 \\\"name\\\" 99999999999999999 0\"", "PRODUCTS1 1 \"unterminated",
        "PRODUCTS1 1 \"1 \\\"name\\\" 0 0\" junk", "PRODUCTS1 1\"1 \\\"name\\\" 0 0\""
    };
    for (const char* text : invalid) {
        std::istringstream input(text);
        EXPECT_FALSE(read_products(input)) << text;
    }
    EXPECT_FALSE(ValueCodec<Product>::encode(Product{}));
    EXPECT_FALSE(ValueCodec<Product>::decode("1 name 0 0"));
    EXPECT_FALSE(ValueCodec<Product>::decode("1 # 0 0"));
    std::istringstream bad("PRODUCTS1 0");
    bad.setstate(std::ios::badbit);
    EXPECT_EQ(read_products(bad).error().code, SerializationErrors::stream_error.code);
    std::ostream broken(nullptr);
    EXPECT_FALSE(write_products(broken, storage_sample()));
}

TEST(ProductStorage, FailurePreservesDestinationAndCleansOnlyOwnTemporaryFile) {
    StorageTestDirectory directory;
    const auto path = directory.path / "target.products";
    { std::ofstream output(path); output << "original contents"; }
    const auto original = read_test_file(path);
    EXPECT_FALSE(save_products(path, {Product{}}));
    EXPECT_EQ(read_test_file(path), original);
    EXPECT_FALSE(load_products(directory.path / "missing"));
    EXPECT_FALSE(load_products(directory.path));
    EXPECT_FALSE(save_products(path / "child", storage_sample()));
    EXPECT_EQ(read_test_file(path), original);
    const auto blocked = directory.path / "directory";
    std::filesystem::create_directory(blocked);
    { std::ofstream output(blocked / "keep"); output << "user data"; }
    EXPECT_FALSE(save_products(blocked, storage_sample()));
    EXPECT_EQ(read_test_file(blocked / "keep"), "user data");
    for (const auto& entry : std::filesystem::directory_iterator(directory.path))
        EXPECT_EQ(entry.path().filename().string().find(".tmp-"), std::string::npos);
}

TEST(ProductStorage, FailedLoadAndDuplicateIdsPreserveCatalogAndIndexes) {
    StorageTestDirectory directory;
    ProductCatalog catalog;
    ASSERT_TRUE(catalog.replace_products(storage_sample()));
    catalog.rebuild_indexes();
    const auto before = catalog.products();
    const auto times = catalog.build_times();
    const auto path = directory.path / "duplicate.products";
    auto duplicates = storage_sample();
    duplicates.push_back(duplicates[0]);
    ASSERT_TRUE(save_products(path, duplicates));
    auto loaded = load_products(path);
    ASSERT_TRUE(loaded); // Format validation and catalog ID validation are separate stages.
    EXPECT_EQ(catalog.replace_products(std::move(*loaded)).error().code, CatalogErrors::duplicate_id.code);
    EXPECT_EQ(catalog.index_state(), IndexState::current);
    EXPECT_EQ(catalog.build_times().tree_ms, times.tree_ms);
    ASSERT_EQ(catalog.size(), before.size());
    for (std::size_t i = 0; i < before.size(); ++i) EXPECT_EQ(catalog.products()[i], before[i]);
    { std::ofstream output(path); output << "corrupt"; }
    EXPECT_FALSE(load_products(path));
    EXPECT_EQ(catalog.index_state(), IndexState::current);
    ASSERT_TRUE(save_products(path, storage_sample()));
    auto valid = load_products(path);
    ASSERT_TRUE(valid);
    ASSERT_TRUE(catalog.replace_products(std::move(*valid)));
    EXPECT_EQ(catalog.index_state(), IndexState::not_built);
}
