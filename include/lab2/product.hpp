#pragma once

#include <tree_lab/value_codec.hpp>

#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

struct ProductError {
    int code;
    std::string_view message;
};

struct ProductErrors {
    static constexpr ProductError invalid_id{1, "Product id must be positive"};
    static constexpr ProductError empty_name{2, "Product name cannot be empty"};
    static constexpr ProductError invalid_price{3, "Product price cannot be negative"};
    static constexpr ProductError invalid_quantity{4, "Product quantity cannot be negative"};
};

class Product {
    friend struct ValueCodec<Product>;
    int id_{0};
    std::string name_;
    int price_{0};
    int quantity_{0};

    Product(int id, std::string name, int price, int quantity)
        : id_(id), name_(std::move(name)), price_(price), quantity_(quantity) {}
    static std::optional<ProductError> validate(int id, std::string_view name, int price, int quantity) {
        if (id <= 0) return ProductErrors::invalid_id;
        if (name.empty()) return ProductErrors::empty_name;
        if (price < 0) return ProductErrors::invalid_price;
        if (quantity < 0) return ProductErrors::invalid_quantity;
        return std::nullopt;
    }
public:
    Product() = default; // Technical empty state for DynamicArray slots, not a valid catalog entry.
    [[nodiscard]] static std::expected<Product, ProductError> create(int id, std::string name, int price, int quantity) {
        if (auto error = validate(id, name, price, quantity)) return std::unexpected(*error);
        return Product(id, std::move(name), price, quantity);
    }
    [[nodiscard]] std::optional<ProductError> validate() const { return validate(id_, name_, price_, quantity_); }
    int id() const noexcept { return id_; }
    const std::string& name() const noexcept { return name_; }
    int price() const noexcept { return price_; }
    int quantity() const noexcept { return quantity_; }
    bool operator==(const Product&) const = default;
};

template <>
struct ValueCodec<Product> {
    static SerializationResult<std::string> encode(const Product& product) {
        if (product.validate()) return std::unexpected(SerializationErrors::invalid_value);
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out << product.id() << ' ' << std::quoted(product.name()) << ' ' << product.price() << ' ' << product.quantity();
        if (!out) return std::unexpected(SerializationErrors::cannot_encode_value);
        return out.str();
    }
    static SerializationResult<Product> decode(const std::string& text) {
        std::istringstream in(text);
        in.imbue(std::locale::classic());
        int id = 0;
        int price = 0;
        int quantity = 0;
        if (!(in >> id)) return std::unexpected(SerializationErrors::invalid_value);
        if (auto end = require_token_end(in); !end) return std::unexpected(end.error());
        auto name = read_value<std::string>(in);
        if (!name) return std::unexpected(name.error());
        if (!*name) return std::unexpected(SerializationErrors::missing_field);
        if (!(in >> price)) return std::unexpected(SerializationErrors::invalid_value);
        if (auto end = require_token_end(in); !end) return std::unexpected(end.error());
        if (!(in >> quantity)) return std::unexpected(SerializationErrors::invalid_value);
        if (auto end = require_text_end(in); !end) return std::unexpected(end.error());
        auto product = Product::create(id, std::move(**name), price, quantity);
        if (!product) return std::unexpected(SerializationErrors::invalid_value);
        return std::move(*product);
    }
};
