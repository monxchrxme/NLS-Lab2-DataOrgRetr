#include <tree_lab/ordered_set.hpp>
#include <tree_lab/search_tree.hpp>
#include <iostream>

int main() {
    const SearchTree<int> tree{12, 5, 18, 2, 9, 15};
    const auto selected = tree.where([](int value) {
        return 5 <= value && value <= 15;
    });
    const int sum = selected.reduce([](int value, int total) {
        return total + value;
    }, 0);
    std::cout << "Сумма ключей от 5 до 15: " << sum << '\n'; // 41

    const auto saved = tree.to_string();
    const auto restored = SearchTree<int>::from_string(saved);
    std::cout << "Поддерево с корнем 5 найдено: " << std::boolalpha
              << restored.contains_subtree(tree.subtree(5)) << '\n'; // true

    const OrderedSet<int> planned{101, 102, 104};
    const OrderedSet<int> completed{102, 103};
    std::cout << "Остались задачи:";
    for (int id : planned - completed) {
        std::cout << ' ' << id; // 101 104
    }
    std::cout << '\n';
}
