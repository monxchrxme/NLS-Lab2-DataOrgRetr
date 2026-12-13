#pragma once

#include "product.hpp"
#include <tree_lab/dynamic_array.hpp>

#include <cstddef>
#include <filesystem>
#include <istream>
#include <ostream>

inline constexpr std::size_t max_stored_products = 100000;

[[nodiscard]] SerializationResult<DynamicArray<Product>> read_products(std::istream& input);
[[nodiscard]] SerializationResult<void> write_products(std::ostream& output, const DynamicArray<Product>& products);
[[nodiscard]] SerializationResult<DynamicArray<Product>> load_products(const std::filesystem::path& path);
[[nodiscard]] SerializationResult<void> save_products(const std::filesystem::path& path,
                                                      const DynamicArray<Product>& products);
