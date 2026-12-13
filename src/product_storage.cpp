#include "lab2/product_storage.hpp"

#include <charconv>
#include <fstream>
#include <locale>
#include <random>
#include <string>
#include <system_error>

SerializationResult<DynamicArray<Product>> read_products(std::istream& input) {
    if (auto format = read_format(input, "PRODUCTS1"); !format) return std::unexpected(format.error());
    std::string count_text;
    if (!(input >> count_text))
        return std::unexpected(input.eof() && !input.bad() ? SerializationErrors::unexpected_eof : SerializationErrors::stream_error);
    std::size_t count = 0;
    const auto parsed = std::from_chars(count_text.data(), count_text.data() + count_text.size(), count);
    if (parsed.ec != std::errc{} || parsed.ptr != count_text.data() + count_text.size() || count > max_stored_products)
        return std::unexpected(SerializationErrors::invalid_value);
    DynamicArray<Product> products(count);
    for (std::size_t i = 0; i < count; ++i) {
        auto value = read_value<Product>(input);
        if (!value) return std::unexpected(value.error());
        if (!*value) return std::unexpected(SerializationErrors::missing_field);
        products.push_back(std::move(**value));
    }
    if (auto end = require_text_end(input); !end) return std::unexpected(end.error());
    return products;
}

SerializationResult<void> write_products(std::ostream& output, const DynamicArray<Product>& products) {
    if (products.size() > max_stored_products) return std::unexpected(SerializationErrors::invalid_value);
    // A local stream keeps caller locale and formatting flags untouched.
    std::ostringstream header;
    header.imbue(std::locale::classic());
    header << "PRODUCTS1\n" << products.size() << '\n';
    if (!(output << header.str())) return std::unexpected(SerializationErrors::stream_error);
    for (const auto& product : products) {
        if (auto written = write_value(output, product); !written) return written;
        if (!(output << '\n')) return std::unexpected(SerializationErrors::stream_error);
    }
    return {};
}

SerializationResult<DynamicArray<Product>> load_products(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) return std::unexpected(SerializationErrors::stream_error);
    return read_products(input);
}

struct TemporaryProductsFile {
    std::filesystem::path path;
    TemporaryProductsFile() = default;
    TemporaryProductsFile(const TemporaryProductsFile&) = delete;
    TemporaryProductsFile& operator=(const TemporaryProductsFile&) = delete;
    ~TemporaryProductsFile() {
        if (!path.empty()) {
            std::error_code error;
            std::filesystem::remove(path, error);
        }
    }
};

SerializationResult<void> save_products(const std::filesystem::path& path, const DynamicArray<Product>& products) {
    if (products.size() > max_stored_products) return std::unexpected(SerializationErrors::invalid_value);
    for (const auto& product : products)
        if (product.validate()) return std::unexpected(SerializationErrors::invalid_value);
    if (path.empty() || path.filename().empty()) return std::unexpected(SerializationErrors::stream_error);
    std::error_code error;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), error);
        if (error) return std::unexpected(SerializationErrors::stream_error);
    }
    std::mt19937_64 random(std::random_device{}());
    TemporaryProductsFile temporary;
    std::ofstream output;
    for (int attempt = 0; attempt < 16; ++attempt) {
        auto candidate = path;
        candidate += ".tmp-" + std::to_string(random());
        // C++23 exclusive creation: never truncate a preexisting file, including a symlink.
        output.open(candidate, std::ios::binary | std::ios::out | std::ios::noreplace);
        if (output) { temporary.path.swap(candidate); break; }
        if (!std::filesystem::exists(candidate, error) || error)
            return std::unexpected(SerializationErrors::stream_error);
        output.clear();
    }
    if (temporary.path.empty()) return std::unexpected(SerializationErrors::stream_error);
    if (auto written = write_products(output, products); !written) return written;
    output.flush();
    if (!output) return std::unexpected(SerializationErrors::stream_error);
    output.close();
    if (!output) return std::unexpected(SerializationErrors::stream_error);
    std::filesystem::rename(temporary.path, path, error);
    if (error) return std::unexpected(SerializationErrors::stream_error);
    temporary.path.clear();
    return {};
}
