#define main tree_lab_entry
#include "../examples/main.cpp"
#undef main
#include <cassert>
#include <fstream>

void check(bool condition, const char* message) {
    if (!condition) { throw std::runtime_error(message); }
}

template <class Function>
std::string capture(Function function) {
    std::ostringstream output;
    auto* previous = std::cout.rdbuf(output.rdbuf());
    try { function(); }
    catch (...) { std::cout.rdbuf(previous); throw; }
    std::cout.rdbuf(previous);
    return output.str();
}

std::string run_cli(const std::string& input) {
    std::istringstream source(input);
    auto* previous = std::cin.rdbuf(source.rdbuf());
    std::cin.clear();
    const auto output = capture([] { check(tree_lab_entry() == 0, "CLI exit code"); });
    std::cin.rdbuf(previous);
    std::cin.clear();
    return output;
}

std::size_t occurrences(const std::string& text, const std::string& needle) {
    std::size_t count = 0, pos = 0;
    while ((pos = text.find(needle, pos)) != std::string::npos) { ++count; pos += needle.size(); }
    return count;
}

int main() {
    try {
        auto empty = capture([] { print_container(SearchTree<int>{}); });
        check(empty.find("Контейнер пуст.") != std::string::npos, "empty tree");
        check(empty.find("Структура") == std::string::npos, "no empty structure");
        auto single = capture([] { print_container(SearchTree<int>{8}); });
        check(single.find("  8\n") != std::string::npos && single.find("──") == std::string::npos, "singleton tree");
        const SearchTree<int> normal{8, 3, 10, 1, 6};
        auto ordinary = capture([&] { print_container(normal); });
        check(ordinary.find("  8\n  ├── L: 3\n  │   ├── L: 1\n  │   └── R: 6\n  └── R: 10\n") != std::string::npos,
              "ordinary hierarchy connectors");
        check(ordinary.find("TREE1") == std::string::npos, "ordinary view has no serialization");
        auto left = capture([] { print_container(SearchTree<int>{3, 2, 1}); });
        check(left.find("  3\n  └── L: 2\n      └── L: 1\n") != std::string::npos, "left chain");
        auto right = capture([] { print_container(SearchTree<int>{1, 2, 3}); });
        check(right.find("  1\n  └── R: 2\n      └── R: 3\n") != std::string::npos, "right chain");
        auto zigzag = capture([] { print_container(SearchTree<int>{8, 3, 6, 5, 10}); });
        check(zigzag.find("  │   └── R: 6\n  │       └── L: 5\n  └── R: 10\n") != std::string::npos,
              "ancestor connector across one-child branches");
        SearchTree<int> boundary;
        for (int i = 1; i <= 20; ++i) { boundary.insert(i); }
        auto twenty = capture([&] { print_container(boundary); });
        check(occurrences(twenty, "└── R:") == 19, "20 nodes show full structure");
        boundary.insert(21);
        auto twenty_one = capture([&] { print_container(boundary); });
        check(twenty_one.find("Структура") == std::string::npos && twenty_one.find("20 21 ") != std::string::npos,
              "21 nodes show only ordered values");
        check(format_value(std::string("a\nb\tc\"")) == "«a\\nb\\tc\"»", "string readable and one line");
        check(format_value(std::complex<double>(2, -3)) == "2 - 3i", "negative imaginary component");
        check(format_value(std::complex<double>(0, 3)) == "3i", "pure imaginary");
        check(format_value(std::complex<double>(2, 0)) == "2", "pure real");
        auto types = run_cli("3\n1\n0\n2\n0\n3\n0\n4\n0\n0\n0\n");
        for (const char* expected : {"-3 0.1 2.5", "«строка с пробелами»", "«кавычка\"»", "ID: 2; имя: «Иван Иванов»",
                                     "дата рождения: «2005-04-12»", "2 + 1i", "2 - 1i", "Компаратор:"}) {
            check(types.find(expected) != std::string::npos, expected);
        }
        check(types.find("TREE1") == std::string::npos && types.find("SET1") == std::string::npos, "types separate serialization");
        check(occurrences(types, "Структура") == 3, "types: three BST hierarchies, no set hierarchy");
        auto serialized_types = run_cli("3\n1\n1\n0\n2\n1\n0\n3\n1\n0\n4\n1\n0\n0\n0\n");
        check(occurrences(serialized_types, "TREE1") == 4 && occurrences(serialized_types, "SET1") == 1,
              "each type serialization available on demand");
        const auto full = run_cli(R"INPUT(1
3
1
8 3 10 1 6
4
7
4
7
5
7
5
99
6
6
7
-1
0
8
3
8
9
13
14
3
15
TREE1 "3" "1" # # "6" # #
10
11
TREE1 "8" "9" # # #
10
11
TREE1 "8" "3" "1" # # "6" # # "10" # #
16
PARENTS1
"6" "3"
"10" "8"
"3" "8"
"1" "3"
"8" #
.
10
2
5
7
7
42
0
12
3
99
77
abc
14
123
0
2
1
1 2 3
4
4
5
4
6
2
7
-1
0
8
2
3
9
13
2 3 4
10
11
SET1 TREE1 "8" # #
10
2
0
0
1
42
0
12
3
99
0
3
9
abc
4
9
abc
0
0
0
)INPUT");
        check(occurrences(full, normal.to_string()) == 3, "tree unchanged by independent operations or invalid input; pairs round trip");
        for (const char* expected : {"Добавлено.", "Уже существует.", "Удалено.", "Не найдено.", "Найдено", "Входит",
                                     "Исходный контейнер не изменён.", "reduce: сумма = 28", "КЛП:", "КПЛ:", "ЛКП:", "ЛПК:", "ПКЛ:", "ПЛК:",
                                     "Попыток вставки: 5\nУникальных значений: 1\nПовторов: 4", "Контейнер очищен.",
                                     "A | B — объединение:", "A & B — пересечение:", "A - B — разность:", "B - A — разность:",
                                     "A <= B: нет; A >= B: нет; A == B: нет", "SET1 TREE1 \"8\" # #",
                                     "Некорректная строка", "Неизвестная команда", "Введите целое число", "корень поддерева не найден"}) {
            check(full.find(expected) != std::string::npos, expected);
        }
        check(occurrences(full, "БИНАРНОЕ ДЕРЕВО ПОИСКА — BST<int>") == 2, "tree menu shown only on entry and 99");
        check(occurrences(full, "МНОЖЕСТВА — OrderedSet<int>") == 2, "set menu shown only on entry and 99");
        for (const std::string input : {"", "1\n", "1\n4\n", "1\n16\nPARENTS1\n", "3\n", "3\n1\n"}) {
            run_cli(input);
        }
        std::ofstream("build/cli-example.log") << ordinary << '\n' << types;
        std::ofstream("build/cli-all-operations.log") << full;
        std::cout << "CLI checks passed: hierarchy 0/1/20/21 nodes, chains, types, all operations, menus, invalid input and EOF.\n";
    } catch (const std::exception& error) {
        std::cerr << "FAILED: " << error.what() << '\n';
        return 1;
    }
}
