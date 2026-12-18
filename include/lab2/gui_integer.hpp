#pragma once

#include <algorithm>
#include <charconv>
#include <climits>
#include <optional>
#include <string>

struct GuiInteger {
    std::string text;
    int minimum = 0;
    int maximum = INT_MAX;

    [[nodiscard]] std::optional<int> value() const {
        if (text.empty() || text.front() == '-') return std::nullopt;
        int number{};
        const auto* end = text.data() + text.size();
        const auto [next, error] = std::from_chars(text.data(), end, number);
        if (error != std::errc{} || next != end || number < minimum || number > maximum)
            return std::nullopt;
        return number;
    }

    bool step(int delta) {
        const auto current = value();
        if (!current) return false;
        const auto next = std::clamp<long long>(static_cast<long long>(*current) + delta, minimum, maximum);
        if (next == *current) return false;
        text = std::to_string(next);
        return true;
    }
};
