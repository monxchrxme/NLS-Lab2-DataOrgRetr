#include <tree_lab/ordered_set.hpp>
#include "student.hpp"

#include <algorithm>
#include <complex>
#include <cstdint>
#include <iostream>
#include <limits>
#include <optional>
#include <random>
#include <sstream>
#include <string_view>
#include <tuple>

void print_heading(const char* title) {
    std::cout << '\n' << title << "\n------------------------------\n";
}

void print_error(std::string_view message) {
    std::cout << "Ошибка: " << message << '\n';
}

std::optional<std::string> read_line(const char* prompt) {
    std::cout << prompt;
    std::string line;
    if (!std::getline(std::cin, line)) return std::nullopt;
    return line;
}

std::optional<int> read_int(const char* prompt) {
    auto text = read_line(prompt);
    if (!text) return std::nullopt;
    const auto value = ValueCodec<int>::decode(*text);
    if (!value) {
        print_error("Введите целое число без посторонних символов");
        return std::nullopt;
    }
    return *value;
}

template <typename Container>
std::optional<Container> read_container() {
    auto line = read_line("Целые числа через пробел (пустая строка — пустой контейнер): ");
    if (!line) return std::nullopt;
    std::istringstream in(*line);
    Container result;
    std::string token;
    std::size_t count = 0;
    while (in >> token) {
        if (++count > 20000) {
            print_error("Для демонстрации допустимо не более 20000 чисел");
            return std::nullopt;
        }
        const auto value = ValueCodec<int>::decode(token);
        if (!value) {
            print_error("Ожидается список целых чисел через пробел");
            return std::nullopt;
        }
        result.insert(*value);
    }
    return result;
}

template <typename Container>
std::optional<Container> read_serialized(const char* prompt) {
    auto text = read_line(prompt);
    if (!text) return std::nullopt;
    auto restored = Container::from_string(*text);
    if (!restored) {
        print_error(restored.error().message);
        return std::nullopt;
    }
    return std::move(*restored);
}

template <typename Container>
void print_serialized(const Container& container) {
    print_heading("СЕРИАЛИЗАЦИЯ — строка для копирования");
    auto text = container.to_string();
    if (text) {
        std::cout << *text << '\n';
    } else {
        print_error(text.error().message);
    }
}

template <typename T>
std::string format_value(const T& value) {
    std::ostringstream out;
    if constexpr (requires { out << value; }) {
        out << value;
        return out.str();
    } else {
        auto text = ValueCodec<T>::encode(value);
        return text ? std::move(*text) : std::string(text.error().message);
    }
}

std::string format_value(const std::string& value) {
    std::string result = "«";
    for (char character : value) {
        switch (character) {
        case '\n': result += "\\n"; break;
        case '\r': result += "\\r"; break;
        case '\t': result += "\\t"; break;
        default:
            result += static_cast<unsigned char>(character) < 32 || character == 127 ? '?' : character;
        }
    }
    return result + "»";
}

std::string format_value(const Student& student) {
    return "ID: " + std::to_string(student.id()) + "; имя: " + format_value(student.name()) +
           "; дата рождения: " + format_value(student.birth_date());
}

template <typename Real>
std::string format_value(const std::complex<Real>& value) {
    if (value.imag() == 0) { return format_value(value.real()); }
    if (value.real() == 0) { return format_value(value.imag()) + "i"; }
    return format_value(value.real()) + (value.imag() < 0 ? " - " : " + ") +
           format_value(std::abs(value.imag())) + "i";
}

template <typename K, typename V>
std::string format_value(const Entry<K, V>& entry) {
    return format_value(entry.key) + " → " + format_value(entry.value);
}

template <typename K, typename V>
void print_structure(const SearchTree<K, V>& tree) {
    if (tree.empty() || tree.size() > 20) { return; }
    struct DisplayNode {
        std::string label;
        std::size_t depth;
        TreeBranch branch;
    };
    DynamicArray<DisplayNode> nodes;
    tree.for_each_node([&](const auto& value, std::size_t depth, TreeBranch branch) {
        nodes.push_back({format_value(value), depth, branch});
    });
    std::cout << "Структура (L — левый, R — правый потомок):\n";
    DynamicArray<bool> continues;
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        const auto& node = nodes[i];
        auto next = i + 1;
        while (next < nodes.size() && nodes[next].depth > node.depth) { ++next; }
        const bool has_sibling = next < nodes.size() && nodes[next].depth == node.depth;
        continues.resize(node.depth + 1);
        continues[node.depth] = has_sibling;
        std::cout << "  ";
        for (std::size_t depth = 1; depth < node.depth; ++depth) {
            std::cout << (continues[depth] ? "│   " : "    ");
        }
        if (node.depth != 0) {
            std::cout << (has_sibling ? "├── " : "└── ")
                      << (node.branch == TreeBranch::left ? "L: " : "R: ");
        }
        std::cout << node.label << '\n';
    }
}

template <typename T>
void print_structure(const OrderedSet<T>&) {} // Sets expose their contents, not a tree shape.

template <typename Container>
void print_container(const Container& container) {
    std::cout << "Элементов: " << container.size() << '\n';
    if (container.empty()) {
        std::cout << "Контейнер пуст.\n";
        return;
    }
    std::cout << "Значения (ЛКП):\n  ";
    std::size_t printed = 0;
    container.for_each([&](const auto& value) {
        if (printed++ >= 100) { return; }
        if constexpr (std::is_arithmetic_v<std::remove_cvref_t<decltype(value)>>) {
            std::cout << format_value(value) << ' ';
        } else {
            if (printed > 1) { std::cout << "\n  "; }
            std::cout << format_value(value);
        }
    });
    if (container.size() > 100) { std::cout << "\n  ... (показаны первые 100)"; }
    std::cout << '\n';
    print_structure(container);
}

template <typename Container>
void print_result(const Container& source, const Container& result) {
    std::cout << "Исходный контейнер:\n";
    print_container(source);
    std::cout << "\nРезультат:\n";
    print_container(result);
    std::cout << "Исходный контейнер не изменён.\n";
}

template <typename Container>
std::optional<Container> generate_container() {
    const auto count = read_int("Количество попыток вставки (0..20000): ");
    if (!count) return std::nullopt;
    const auto lower = read_int("Минимальное значение: ");
    if (!lower) return std::nullopt;
    const auto upper = read_int("Максимальное значение: ");
    if (!upper) return std::nullopt;
    const auto seed = read_int("Seed (целое число): ");
    if (!seed) return std::nullopt;
    const auto order = read_int("Порядок: 0 — случайный, 1 — по возрастанию, 2 — по убыванию: ");
    if (!order) return std::nullopt;
    if (*count < 0 || *count > 20000 || *lower > *upper || *order < 0 || *order > 2) {
        print_error("Некорректные параметры генерации");
        return std::nullopt;
    }
    std::mt19937 generator(static_cast<std::uint32_t>(*seed));
    std::uniform_int_distribution<int> distribution(*lower, *upper);
    DynamicArray<int> values;
    values.reserve(static_cast<std::size_t>(*count));
    for (int i = 0; i < *count; ++i) { values.push_back(distribution(generator)); }
    if (*order != 0) { std::sort(values.begin(), values.end()); }
    if (*order == 2) { std::reverse(values.begin(), values.end()); }
    std::cout << "Сгенерированные данные: ";
    for (std::size_t i = 0; i < std::min<std::size_t>(values.size(), 100); ++i) {
        std::cout << values[i] << ' ';
    }
    if (values.size() > 100) { std::cout << "..."; }
    std::cout << '\n';
    Container result;
    for (int value : values) { result.insert(value); }
    std::cout << "Попыток вставки: " << *count
              << "\nУникальных значений: " << result.size()
              << "\nПовторов: " << values.size() - result.size() << '\n';
    return result;
}

void print_traversals(const SearchTree<int>& tree) {
    print_heading("ОБХОДЫ ДЕРЕВА");
    if (tree.empty()) { std::cout << "Дерево пусто.\n"; return; }
    const char* const names[]{"КЛП", "КПЛ", "ЛКП", "ЛПК", "ПКЛ", "ПЛК", "BFS (в ширину)"};
    for (std::size_t i = 0; i < std::size(names); ++i) {
        std::cout << names[i] << ": ";
        std::size_t count = 0;
        tree.for_each([&](int value) { if (count++ < 100) { std::cout << value << ' '; } },
                      static_cast<TraversalOrder>(i));
        if (count > 100) { std::cout << "..."; }
        std::cout << '\n';
    }
}

void print_container_menu(bool is_tree) {
    print_heading(is_tree ? "БИНАРНОЕ ДЕРЕВО ПОИСКА — BST<int>" : "МНОЖЕСТВА — OrderedSet<int>");
    std::cout << "Работа с данными\n"
                 "  1. Ручной ввод   2. Генерация   3. Просмотр   12. Очистка\n"
                 "Базовые операции\n"
                 "  4. Вставка       5. Удаление    6. Поиск";
    if (is_tree) { std::cout << "   13. Все обходы"; }
    std::cout << "\nФункциональные операции\n"
                 "  7. map           8. where       9. reduce (сумма)\n";
    if (is_tree) {
        std::cout << "Поддеревья\n"
                     "  14. Извлечь      15. Проверить вхождение\n";
    } else {
        std::cout << "Операции над множествами\n"
                     "  13. Объединение, пересечение, разность, включение и равенство\n";
    }
    std::cout << "Сериализация\n"
                 "  10. Сохранить в строку   11. Прочитать строку\n";
    std::cout << "\n99. Показать меню    0. Назад\n";
}

template <typename Container>
void run_container() {
    Container container;
    constexpr bool is_tree = std::is_same_v<Container, SearchTree<int>>;
    print_container_menu(is_tree);
    while (std::cin) {
        try {
            const auto command = read_int(is_tree ? "\nBST [99 — меню, 0 — назад] > "
                                                  : "\nМножество [99 — меню, 0 — назад] > ");
            if (!command) continue;
            if (*command == 0) { return; }
            switch (*command) {
            case 99: print_container_menu(is_tree); break;
            case 1:
                print_heading("РУЧНОЙ ВВОД");
                if (auto result = read_container<Container>()) {
                    container.swap(*result);
                    print_container(container);
                }
                break;
            case 2:
                print_heading("ГЕНЕРАЦИЯ");
                if (auto result = generate_container<Container>()) {
                    container.swap(*result);
                    print_container(container);
                }
                break;
            case 3: print_heading("СОДЕРЖИМОЕ"); print_container(container); break;
            case 4: {
                const auto value = read_int("Добавить: ");
                if (!value) break;
                std::cout << (container.insert(*value) ? "Добавлено.\n" : "Уже существует.\n");
                break;
            }
            case 5: {
                const auto value = read_int("Удалить: ");
                if (!value) break;
                std::cout << (container.erase(*value) ? "Удалено.\n" : "Не найдено.\n");
                break;
            }
            case 6: {
                const auto value = read_int("Найти: ");
                if (!value) break;
                std::cout << (container.find(*value) ? "Найдено\n" : "Не найдено\n");
                break;
            }
            case 7: {
                print_heading("MAP — a*x+b");
                const auto multiplier = read_int("map: множитель a для a*x+b: ");
                if (!multiplier) break;
                const auto offset = read_int("map: слагаемое b: ");
                if (!offset) break;
                const auto transform = [&](int x) {
                    return static_cast<long long>(*multiplier) * x + *offset;
                };
                bool fits = true;
                container.for_each([&](int x) {
                    const auto value = transform(x);
                    fits = fits && value >= std::numeric_limits<int>::min() &&
                                   value <= std::numeric_limits<int>::max();
                });
                if (!fits) {
                    print_error("Результат не помещается в int");
                    break;
                }
                print_result(container, container.map([&](int x) {
                    return static_cast<int>(transform(x));
                }));
                break;
            }
            case 8: {
                print_heading("WHERE — отбор по интервалу");
                const auto lower = read_int("where: нижняя граница (включительно): ");
                if (!lower) break;
                const auto upper = read_int("where: верхняя граница (включительно): ");
                if (!upper) break;
                if (*lower > *upper) { print_error("Границы перепутаны"); break; }
                auto result = container.where([&](int x) { return x >= *lower && x <= *upper; });
                print_result(container, result);
                break;
            }
            case 9: {
                print_heading("REDUCE — сумма элементов");
                print_container(container);
                auto sum = container.reduce([](int x, std::optional<long long> acc) {
                    if (!acc || (x > 0 && *acc > std::numeric_limits<long long>::max() - x) ||
                                (x < 0 && *acc < std::numeric_limits<long long>::min() - x)) {
                        return std::optional<long long>{};
                    }
                    return std::optional<long long>{*acc + x};
                }, std::optional<long long>{0});
                if (sum) {
                    std::cout << "reduce: сумма = " << *sum << '\n';
                } else {
                    print_error("Переполнение суммы");
                }
                break;
            }
            case 10: print_serialized(container); break;
            case 11: {
                print_heading("ЧТЕНИЕ ИЗ СТРОКИ");
                if (auto result = read_serialized<Container>("Строка сериализации: ")) {
                    container.swap(*result);
                    print_container(container);
                }
                break;
            }
            case 12: container.clear(); std::cout << "Контейнер очищен.\n"; break;
            default:
                if constexpr (is_tree) {
                    if (*command == 13) {
                        print_traversals(container);
                    } else if (*command == 14) {
                        print_heading("ИЗВЛЕЧЕНИЕ ПОДДЕРЕВА");
                        const auto root = read_int("Корень поддерева: ");
                        if (!root) break;
                        if (auto result = container.subtree(*root)) {
                            print_result(container, *result);
                        } else {
                            print_error("Корень поддерева не найден");
                        }
                    } else if (*command == 15) {
                        print_heading("ВХОЖДЕНИЕ ПОДДЕРЕВА");
                        auto candidate = read_serialized<Container>("Поддерево в формате TREE1: ");
                        if (!candidate) break;
                        std::cout << "Исходное дерево:\n"; print_container(container);
                        std::cout << "\nКандидат:\n"; print_container(*candidate);
                        std::cout << (container.contains_subtree(*candidate) ? "Входит\n" : "Не входит\n");
                    } else { print_error("Неизвестная команда"); }
                } else {
                    if (*command != 13) { print_error("Неизвестная команда"); break; }
                    print_heading("ОПЕРАЦИИ НАД МНОЖЕСТВАМИ");
                    std::cout << "Введите второе множество B.\n";
                    auto input = read_container<Container>();
                    if (!input) break;
                    const auto& other = *input;
                    std::cout << "\nA:\n"; print_container(container);
                    std::cout << "\nB:\n"; print_container(other);
                    std::cout << "\nA | B — объединение:\n"; print_container(container | other);
                    std::cout << "\nA & B — пересечение:\n"; print_container(container & other);
                    std::cout << "\nA - B — разность:\n"; print_container(container - other);
                    std::cout << "\nB - A — разность:\n"; print_container(other - container);
                    std::cout << "\nA <= B: " << (container <= other ? "да" : "нет")
                              << "; A >= B: " << (container >= other ? "да" : "нет")
                              << "; A == B: " << (container == other ? "да" : "нет") << '\n'
                              << "Исходные множества не изменены.\n";
                }
            }
        } catch (const std::exception& error) {
            if (std::cin.eof()) { return; }
            std::cout << "Ошибка: " << error.what() << '\n';
        }
    }
}

struct ComplexCompare {
    bool operator()(const std::complex<double>& a, const std::complex<double>& b) const {
        return std::tuple(a.real(), a.imag()) < std::tuple(b.real(), b.imag());
    }
};

template <typename Container>
void show_type_example(const char* title, const char* ordering, const Container& container) {
    print_heading(title);
    std::cout << ordering << "\n\n";
    print_container(container);
    while (std::cin) {
        const auto command = read_int("\n1 — показать сериализацию, 0 — к выбору типа > ");
        if (!command) continue;
        if (*command == 0) return;
        if (*command == 1) {
            print_serialized(container);
        } else {
            print_error("Неизвестная команда");
        }
    }
}

void show_students() {
    auto first = Student::create(2, "Иван Иванов", "2005-04-12");
    auto second = Student::create(1, "Анна Петрова", "2006-01-03");
    if (!first || !second) {
        print_error(first ? second.error().message : first.error().message);
        return;
    }
    const SearchTree<Student> students{*first, *second};
    auto text = students.to_string();
    if (!text) {
        print_error(text.error().message);
        return;
    }
    const auto restored = SearchTree<Student>::from_string(*text);
    if (!restored) {
        print_error(restored.error().message);
        return;
    }
    show_type_example("BST<Student>", "Порядок: по ID студента. Пример восстановлен из строки.", *restored);
}

void show_key_value_tree() {
    SearchTree<int, std::string> names{{101, "Иван"}, {102, "Анна"}, {103, "Мария"}};
    if (auto name = names.find_value(101)) name->get() = "Пётр";
    show_type_example("BST<int, std::string>", "По ключу 101 изменено имя. Порядок задаётся числовыми ключами.",
                      names);
}

void show_types() {
    while (std::cin) {
        print_heading("ДРУГИЕ ТИПЫ ДАННЫХ");
        std::cout << "1. double          Вещественные числа\n"
                     "2. std::string     Строки\n"
                     "3. Student         Пользовательский тип\n"
                     "4. std::complex    Комплексные числа\n"
                     "5. Ключ–значение   Числовые ключи и имена\n\n"
                     "0. Назад\n";
        try {
            const auto command = read_int("> ");
            if (!command) continue;
            switch (*command) {
            case 0: return;
            case 1:
                show_type_example("BST<double>", "Порядок: по возрастанию чисел.",
                                  SearchTree<double>{0.1, 2.5, -3.0});
                break;
            case 2:
                show_type_example("OrderedSet<std::string>", "Порядок: лексикографический (std::less).",
                                  OrderedSet<std::string>{"строка с пробелами", "#", "кавычка\""});
                break;
            case 3: show_students(); break;
            case 4:
                show_type_example("BST<std::complex<double>>",
                                  "Компаратор: сначала действительная часть, затем мнимая.",
                                  SearchTree<std::complex<double>>({{2, 1}, {1, 3}, {2, -1}}, ComplexCompare{}));
                break;
            case 5: show_key_value_tree(); break;
            default: print_error("Неизвестная команда");
            }
        } catch (const std::exception& error) {
            if (std::cin.eof()) { return; }
            std::cout << "Ошибка: " << error.what() << '\n';
        }
    }
}

int main() {
    std::cout << "Лабораторная 1. BST и множество.\n"
                 "Операции map/where и извлечение поддерева показывают независимый результат.\n";
    while (std::cin) {
        try {
            print_heading("ГЛАВНОЕ МЕНЮ");
            const auto command = read_int("1. Бинарное дерево поиска (BST<int>)\n"
                                         "2. Множества (OrderedSet<int>)\n"
                                         "3. Демонстрация других типов данных\n\n0. Выход\n> ");
            if (!command) continue;
            if (*command == 0) { return 0; }
            if (*command == 1) { run_container<SearchTree<int>>(); }
            else if (*command == 2) { run_container<OrderedSet<int>>(); }
            else if (*command == 3) { show_types(); }
            else { std::cout << "Неизвестная команда\n"; }
        } catch (const std::exception& error) {
            if (std::cin.eof()) { return 0; }
            std::cout << "Ошибка: " << error.what() << '\n';
        }
    }
    return 0;
}
