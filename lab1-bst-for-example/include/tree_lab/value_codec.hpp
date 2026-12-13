#pragma once

#include "serialization_error.hpp"

#include <charconv>
#include <cmath>
#include <complex>
#include <iomanip>
#include <istream>
#include <limits>
#include <locale>
#include <optional>
#include <ostream>
#include <sstream>
#include <string>
#include <type_traits>
#include <utility>

// Specialize encode/decode for a type with its own text representation
template <typename T>
struct ValueCodec {
    static SerializationResult<std::string> encode(const T& value) {
        if constexpr (std::is_floating_point_v<T>) {
            if (!std::isfinite(value)) {
                return std::unexpected(SerializationErrors::non_finite_value);
            }
        }
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out << std::setprecision(std::numeric_limits<long double>::max_digits10) << value;
        if (!out) return std::unexpected(SerializationErrors::cannot_encode_value);
        return out.str();
    }

    static SerializationResult<T> decode(const std::string& text) {
        T value{};
        if constexpr (std::is_floating_point_v<T>) {
            const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
            if (error != std::errc{} || end != text.data() + text.size()) {
                return std::unexpected(SerializationErrors::invalid_value);
            }
            if (!std::isfinite(value)) {
                return std::unexpected(SerializationErrors::non_finite_value);
            }
        } else {
            std::istringstream in(text);
            in.imbue(std::locale::classic());
            if (!(in >> value)) return std::unexpected(SerializationErrors::invalid_value);
            if (!in.eof()) in >> std::ws;
            if (!in.eof()) return std::unexpected(SerializationErrors::invalid_value);
        }
        return value;
    }
};

template <>
struct ValueCodec<std::string> {
    static SerializationResult<std::string> encode(const std::string& value) { return value; }
    static SerializationResult<std::string> decode(const std::string& text) { return text; }
};

template <typename Real>
struct ValueCodec<std::complex<Real>> {
    static SerializationResult<std::string> encode(const std::complex<Real>& value) {
        auto real = ValueCodec<Real>::encode(value.real());
        if (!real) return std::unexpected(real.error());
        auto imag = ValueCodec<Real>::encode(value.imag());
        if (!imag) return std::unexpected(imag.error());
        return "(" + *real + "," + *imag + ")";
    }

    static SerializationResult<std::complex<Real>> decode(const std::string& text) {
        const auto comma = text.find(',');
        if (text.size() < 5 || text.front() != '(' || text.back() != ')' ||
            comma == std::string::npos || text.find(',', comma + 1) != std::string::npos) {
            return std::unexpected(SerializationErrors::invalid_value);
        }
        auto real = ValueCodec<Real>::decode(text.substr(1, comma - 1));
        if (!real) return std::unexpected(real.error());
        auto imag = ValueCodec<Real>::decode(text.substr(comma + 1, text.size() - comma - 2));
        if (!imag) return std::unexpected(imag.error());
        return std::complex<Real>{*real, *imag};
    }
};

inline SerializationResult<void> require_token_end(std::istream& in) {
    if (in.fail()) return std::unexpected(SerializationErrors::stream_error);
    if (in.eof()) return {};
    const auto next = in.peek();
    if (in.fail()) return std::unexpected(SerializationErrors::stream_error);
    if (next != std::char_traits<char>::eof() &&
        !std::isspace(static_cast<char>(next), std::locale::classic())) {
        return std::unexpected(SerializationErrors::missing_separator);
    }
    return {};
}

inline SerializationResult<void> read_format(std::istream& in, const char* expected) {
    if (in.fail()) return std::unexpected(SerializationErrors::stream_error);
    if (in.eof()) return std::unexpected(SerializationErrors::unexpected_eof);
    std::string actual;
    if (!(in >> actual)) {
        return std::unexpected(in.eof() && !in.bad() ? SerializationErrors::unexpected_eof
                                                     : SerializationErrors::stream_error);
    }
    if (actual != expected) return std::unexpected(SerializationErrors::invalid_format);
    return {};
}

inline SerializationResult<void> require_text_end(std::istream& in) {
    if (in.fail()) return std::unexpected(SerializationErrors::stream_error);
    if (!in.eof()) in >> std::ws;
    if (in.fail()) return std::unexpected(SerializationErrors::stream_error);
    if (!in.eof()) return std::unexpected(SerializationErrors::trailing_data);
    return {};
}

template <typename T>
SerializationResult<std::optional<T>> read_value(std::istream& in) {
    if (in.fail()) return std::unexpected(SerializationErrors::stream_error);
    if (!in.eof()) in >> std::ws;
    if (in.fail()) return std::unexpected(SerializationErrors::stream_error);
    if (in.eof()) return std::unexpected(SerializationErrors::unexpected_eof);
    const auto next = in.peek();
    if (in.fail()) return std::unexpected(SerializationErrors::stream_error);
    if (next == std::char_traits<char>::eof()) return std::unexpected(SerializationErrors::unexpected_eof);
    if (next == '#') {
        in.get();
        if (auto end = require_token_end(in); !end) return std::unexpected(end.error());
        return std::optional<T>{};
    }
    if (next != '"') return std::unexpected(SerializationErrors::invalid_token);
    std::string text;
    if (!(in >> std::quoted(text))) {
        return std::unexpected(in.eof() && !in.bad() ? SerializationErrors::unterminated_value
                                                     : SerializationErrors::stream_error);
    }
    if (auto end = require_token_end(in); !end) return std::unexpected(end.error());
    auto value = ValueCodec<T>::decode(text);
    if (!value) return std::unexpected(value.error());
    return std::optional<T>{std::move(*value)};
}

template <typename T>
SerializationResult<void> write_value(std::ostream& out, const T& value) {
    if (!out) return std::unexpected(SerializationErrors::stream_error);
    auto text = ValueCodec<T>::encode(value);
    if (!text) return std::unexpected(text.error());
    if (!(out << std::quoted(*text))) return std::unexpected(SerializationErrors::stream_error);
    return {};
}
