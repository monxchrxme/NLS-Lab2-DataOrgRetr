#pragma once

#include <expected>
#include <string_view>

struct SerializationError {
    int code;
    std::string_view message;
};

struct SerializationErrors {
    static constexpr SerializationError invalid_format{1, "Invalid format identifier"};
    static constexpr SerializationError unexpected_eof{2, "Unexpected end of input"};
    static constexpr SerializationError invalid_token{3, "Expected quoted value or #"};
    static constexpr SerializationError unterminated_value{4, "Unterminated quoted value"};
    static constexpr SerializationError missing_separator{5, "Expected whitespace between tokens"};
    static constexpr SerializationError invalid_value{6, "Invalid value"};
    static constexpr SerializationError non_finite_value{7, "Non-finite floating-point value"};
    static constexpr SerializationError missing_field{8, "Missing required field"};
    static constexpr SerializationError invalid_bst_ordering{9, "Invalid BST ordering or duplicate key"};
    static constexpr SerializationError trailing_data{10, "Unexpected trailing data"};
    static constexpr SerializationError stream_error{11, "Stream read or write error"};
    static constexpr SerializationError cannot_encode_value{12, "Cannot encode value"};
};

template <typename T>
using SerializationResult = std::expected<T, SerializationError>;
