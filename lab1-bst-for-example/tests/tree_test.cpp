#include <tree_lab/search_tree.hpp>
#include "../examples/student.hpp"

#include <gtest/gtest.h>

#include <complex>
#include <limits>
#include <random>
#include <set>
#include <tuple>
#include <type_traits>
#include <vector> // Independent expected traversal sequences

template <typename K, typename V>
std::vector<typename SearchTree<K, V>::value_type>
tree_values(const SearchTree<K, V>& tree, TraversalOrder order = TraversalOrder::left_root_right) {
    std::vector<typename SearchTree<K, V>::value_type> result;
    tree.for_each([&](const auto& value) { result.push_back(value); }, order);
    return result;
}

TEST(Tree, EmptyAndUniqueKeys) {
    SearchTree<int> tree;
    EXPECT_TRUE(tree.empty());
    EXPECT_EQ(tree.size(), 0U);
    EXPECT_FALSE(tree.find(1));
    EXPECT_FALSE(tree.erase(1));
    EXPECT_TRUE(tree.insert(8));
    EXPECT_FALSE(tree.insert(8));
    EXPECT_EQ(tree.size(), 1U);
    ASSERT_TRUE(tree.find(8));
    EXPECT_EQ(tree.find(8).value().get(), 8);
    tree.clear();
    tree.clear();
    EXPECT_TRUE(tree.empty());
}

TEST(Tree, AllSixDepthFirstTraversals) {
    const SearchTree<int> tree{4, 2, 6, 1, 3, 5, 7};
    EXPECT_EQ(tree_values(tree, TraversalOrder::root_left_right), (std::vector{4, 2, 1, 3, 6, 5, 7}));
    EXPECT_EQ(tree_values(tree, TraversalOrder::root_right_left), (std::vector{4, 6, 7, 5, 2, 3, 1}));
    EXPECT_EQ(tree_values(tree, TraversalOrder::left_root_right), (std::vector{1, 2, 3, 4, 5, 6, 7}));
    EXPECT_EQ(tree_values(tree, TraversalOrder::left_right_root), (std::vector{1, 3, 2, 5, 7, 6, 4}));
    EXPECT_EQ(tree_values(tree, TraversalOrder::right_root_left), (std::vector{7, 6, 5, 4, 3, 2, 1}));
    EXPECT_EQ(tree_values(tree, TraversalOrder::right_left_root), (std::vector{7, 5, 6, 3, 1, 2, 4}));
    EXPECT_THROW(tree.for_each([](int) {}, static_cast<TraversalOrder>(99)), std::invalid_argument);
}

TEST(Tree, BreadthFirstTraversalVisitsEachLevelFromLeftToRight) {
    constexpr auto order = TraversalOrder::breadth_first;
    EXPECT_TRUE(tree_values(SearchTree<int>{}, order).empty());
    EXPECT_EQ(tree_values(SearchTree<int>{8}, order), (std::vector{8}));

    const SearchTree<int> tree{8, 3, 10, 1, 6, 14, 4, 7, 13};
    EXPECT_EQ(tree_values(tree, order), (std::vector{8, 3, 10, 1, 6, 14, 4, 7, 13}));
}

TEST(Tree, BeginAndEndVisitInComparatorOrder) {
    const SearchTree<int> empty;
    EXPECT_EQ(empty.begin(), empty.end());

    const SearchTree<int> tree({4, 2, 6, 1, 3}, std::greater<int>{});
    std::vector<int> visited;
    for (const auto& value : tree) {
        static_assert(std::is_same_v<decltype(value), const int&>);
        EXPECT_EQ(&value, &tree.find(value).value().get());
        visited.push_back(value);
    }
    EXPECT_EQ(visited, (std::vector{6, 4, 3, 2, 1}));
}

TEST(Tree, ValuesSupportsAllTraversalOrders) {
    const SearchTree<int> tree{4, 2, 6, 1, 3, 5, 7};
    struct Example {
        TraversalOrder order;
        std::vector<int> expected;
    };
    const Example examples[]{
        {TraversalOrder::root_left_right, {4, 2, 1, 3, 6, 5, 7}},
        {TraversalOrder::root_right_left, {4, 6, 7, 5, 2, 3, 1}},
        {TraversalOrder::left_root_right, {1, 2, 3, 4, 5, 6, 7}},
        {TraversalOrder::left_right_root, {1, 3, 2, 5, 7, 6, 4}},
        {TraversalOrder::right_root_left, {7, 6, 5, 4, 3, 2, 1}},
        {TraversalOrder::right_left_root, {7, 5, 6, 3, 1, 2, 4}},
        {TraversalOrder::breadth_first, {4, 2, 6, 1, 3, 5, 7}}
    };
    const SearchTree<int> empty;
    const SearchTree<int> singleton{4};
    for (const auto& [order, expected] : examples) {
        SCOPED_TRACE(static_cast<int>(order));
        const auto range = tree.values(order);
        EXPECT_EQ(std::vector<int>(range.begin(), range.end()), expected);
        const auto empty_range = empty.values(order);
        EXPECT_EQ(empty_range.begin(), empty_range.end());
        const auto single_range = singleton.values(order);
        EXPECT_EQ(std::vector<int>(single_range.begin(), single_range.end()), (std::vector{4}));
    }
    EXPECT_THROW(tree.values(static_cast<TraversalOrder>(99)), std::invalid_argument);
}

TEST(Tree, TraversalIteratorCopiesAdvanceIndependently) {
    const SearchTree<int> tree{4, 2, 6, 1, 3, 5, 7};
    for (auto order : {TraversalOrder::root_left_right, TraversalOrder::breadth_first}) {
        const auto range = tree.values(order);
        auto iterator = range.begin();
        ++iterator;
        auto copy = iterator;
        ASSERT_EQ(*iterator, 2);
        EXPECT_EQ(*iterator++, 2);
        EXPECT_EQ(*copy, 2);
        EXPECT_NE(copy, iterator);
        EXPECT_EQ(++copy, iterator);
        EXPECT_EQ(*copy, order == TraversalOrder::breadth_first ? 6 : 1);
        while (iterator != range.end()) ++iterator;
        EXPECT_NE(copy, range.end());
    }
}

TEST(Tree, StructuralTraversalEmptyAndSingleton) {
    SearchTree<int> tree;
    int calls = 0;
    tree.for_each_node([&](const int&, std::size_t, TreeBranch) { ++calls; });
    EXPECT_EQ(calls, 0);
    tree.insert(8);
    std::as_const(tree).for_each_node([&](const auto& value, std::size_t depth, TreeBranch branch) {
        static_assert(std::is_same_v<decltype(value), const int&>);
        ++calls;
        EXPECT_EQ(&value, &tree.find(8).value().get());
        EXPECT_EQ(depth, 0U);
        EXPECT_EQ(branch, TreeBranch::root);
    });
    EXPECT_EQ(calls, 1);
}

TEST(Tree, StructuralTraversalReportsPreorderDepthAndPhysicalBranches) {
    const SearchTree<int> tree{8, 3, 10, 1, 6, 9, 12, 11};
    const auto before = tree.to_string().value();
    using Visit = std::tuple<int, std::size_t, TreeBranch>;
    std::vector<Visit> visited;
    tree.for_each_node([&](const int& value, std::size_t depth, TreeBranch branch) {
        visited.emplace_back(value, depth, branch);
        EXPECT_EQ(&value, &tree.find(value).value().get());
    });
    const std::vector<Visit> expected{
        {8, 0, TreeBranch::root}, {3, 1, TreeBranch::left}, {1, 2, TreeBranch::left},
        {6, 2, TreeBranch::right}, {10, 1, TreeBranch::right}, {9, 2, TreeBranch::left},
        {12, 2, TreeBranch::right}, {11, 3, TreeBranch::left}};
    EXPECT_EQ(visited, expected);
    EXPECT_EQ(tree.to_string().value(), before);
    const SearchTree<int> descending({8, 10, 9, 3, 6}, std::greater<int>{});
    visited.clear();
    descending.for_each_node([&](const int& value, std::size_t depth, TreeBranch branch) {
        visited.emplace_back(value, depth, branch);
    });
    const std::vector<Visit> reversed{
        {8, 0, TreeBranch::root}, {10, 1, TreeBranch::left}, {9, 2, TreeBranch::right},
        {3, 1, TreeBranch::right}, {6, 2, TreeBranch::left}};
    EXPECT_EQ(visited, reversed);
}

TEST(Tree, StructuralTraversalSupportsUserTypesAndCallbackExceptions) {
    const SearchTree<Student> tree{Student::create(2, "Иван", "2005-01-01").value(), Student::create(1, "Анна", "2006-01-01").value()};
    const auto before = tree.to_string().value();
    int calls = 0;
    EXPECT_THROW(tree.for_each_node([&](const Student& value, std::size_t depth, TreeBranch branch) {
        ++calls;
        EXPECT_EQ(value.id(), calls == 1 ? 2 : 1);
        EXPECT_EQ(depth, static_cast<std::size_t>(calls - 1));
        EXPECT_EQ(branch, calls == 1 ? TreeBranch::root : TreeBranch::left);
        if (calls == 2) { throw std::runtime_error("callback failed"); }
    }), std::runtime_error);
    EXPECT_EQ(calls, 2);
    EXPECT_EQ(tree.to_string().value(), before);
}

TEST(Tree, EraseLeafOneChildAndTwoChildren) {
    SearchTree<int> tree{8, 3, 10, 1, 6, 14, 4, 7, 13};
    EXPECT_TRUE(tree.erase(1));
    EXPECT_TRUE(tree.erase(14));
    EXPECT_TRUE(tree.erase(8));
    EXPECT_EQ(tree_values(tree), (std::vector{3, 4, 6, 7, 10, 13}));
    EXPECT_FALSE(tree.erase(8));
    for (int value : {3, 4, 6, 7, 10, 13}) {
        EXPECT_TRUE(tree.erase(value));
    }
    EXPECT_TRUE(tree.empty());
}

TEST(Tree, EraseDeepSuccessorWithRightChildPreservesOtherAddresses) {
    SearchTree<int> tree{10, 5, 20, 15, 17, 30};
    const auto* address = &tree.find(15).value().get();
    EXPECT_TRUE(tree.erase(10));
    EXPECT_EQ(&tree.find(15).value().get(), address);
    EXPECT_EQ(tree.to_string().value(), "TREE1 \"15\" \"5\" # # \"20\" \"17\" # # \"30\" # #");
}

TEST(Tree, RandomOperationsMatchStandardSet) {
    std::mt19937 generator(42);
    SearchTree<int> tree;
    std::set<int> reference;
    for (int step = 0; step < 10000; ++step) {
        int value = static_cast<int>(generator() % 500);
        switch (generator() % 3) {
        case 0: EXPECT_EQ(tree.insert(value), reference.insert(value).second); break;
        case 1: EXPECT_EQ(tree.erase(value), reference.erase(value) != 0); break;
        default: EXPECT_EQ(tree.contains(value), reference.contains(value)); break;
        }
        ASSERT_EQ(tree.size(), reference.size());
    }
    EXPECT_EQ(tree_values(tree), (std::vector<int>(reference.begin(), reference.end())));
}

TEST(Tree, CopyMoveAndSelfAssignment) {
    SearchTree<int> original{8, 3, 10, 6};
    auto copy = original;
    EXPECT_EQ(copy.to_string().value(), original.to_string().value());
    original.for_each([&](const int& value) {
        EXPECT_NE(&copy.find(value).value().get(), &value);
    });
    copy.erase(3);
    EXPECT_TRUE(original.contains(3));
    copy = original;
    auto* alias = &copy;
    copy = *alias;
    EXPECT_EQ(copy.to_string().value(), original.to_string().value());
    SearchTree<int> moved(std::move(copy));
    EXPECT_TRUE(copy.empty());
    EXPECT_TRUE(copy.insert(1));
    copy = std::move(moved);
    EXPECT_TRUE(moved.empty());
    copy = std::move(*alias);
    EXPECT_EQ(copy.to_string().value(), original.to_string().value());
    const auto expected = original.to_string().value();
    original.clear();
    EXPECT_EQ(copy.to_string().value(), expected);
}

TEST(Tree, MapWhereAndReduce) {
    SearchTree<int> tree{2, 1, 3};
    auto mapped = tree.map([](int value) { return -value; });
    EXPECT_EQ(tree_values(mapped), (std::vector{-3, -2, -1}));
    EXPECT_EQ(tree.map([](int) { return 0; }).size(), 1U);
    auto filtered = tree.where([](int value) { return value % 2; });
    EXPECT_EQ(tree_values(filtered), (std::vector{1, 3}));
    EXPECT_NE(&filtered.find(1).value().get(), &tree.find(1).value().get());
    EXPECT_EQ(tree.reduce([](int element, int accumulator) { return 2 * element + 3 * accumulator; }, 4), 144);
    EXPECT_EQ(tree.reduce([](int value, std::string acc) { return acc + std::to_string(value); }, std::string{}), "123");
    auto pointer = tree.reduce([](int value, std::unique_ptr<int[]> acc) {
        acc[0] += value;
        return acc;
    }, std::make_unique<int[]>(1));
    EXPECT_EQ(pointer[0], 6);
    EXPECT_TRUE(tree.where([](int) { return false; }).empty());
    EXPECT_EQ(SearchTree<int>{}.reduce([](int x, int y) { return x + y; }, 17), 17);
}

TEST(Tree, SubtreeRequiresExactValuesAndShape) {
    const SearchTree<int> tree{8, 3, 10, 1, 6};
    auto child = tree.subtree(3).value();
    EXPECT_EQ(child.to_string().value(), "TREE1 \"3\" \"1\" # # \"6\" # #");
    EXPECT_NE(&child.find(3).value().get(), &tree.find(3).value().get());
    EXPECT_TRUE(tree.contains_subtree(child));
    EXPECT_TRUE(tree.contains_subtree(tree));
    EXPECT_TRUE(tree.contains_subtree(SearchTree<int>{}));
    EXPECT_FALSE(SearchTree<int>{}.contains_subtree(tree));
    EXPECT_FALSE(tree.contains_subtree(SearchTree<int>{1, 3, 6}));
    child.erase(6);
    EXPECT_FALSE(tree.contains_subtree(child));
    EXPECT_FALSE(tree.subtree(99));
}

TEST(Tree, SerializationPreservesShapeAndSupportsChainedStreams) {
    const SearchTree<int> tree{8, 3, 10};
    const std::string text = "TREE1 \"8\" \"3\" # # \"10\" # #";
    EXPECT_EQ(tree.to_string().value(), text);
    EXPECT_EQ(SearchTree<int>::from_string(text).value().to_string().value(), text);
    EXPECT_EQ(SearchTree<int>::from_string("  TREE1 # \n").value().size(), 0U);
    std::stringstream stream;
    stream << tree << '\n' << SearchTree<int>{};
    SearchTree<int> first, second{99};
    stream >> first >> second;
    EXPECT_FALSE(stream.fail());
    EXPECT_EQ(first.to_string().value(), text);
    EXPECT_TRUE(second.empty());
}

TEST(Tree, RejectsMalformedSerializationAndPreservesDestination) {
    using Errors = SerializationErrors;
    struct Example {
        const char* text;
        SerializationError error;
    };
    const Example invalid[]{
        {"", Errors::unexpected_eof},
        {"TREE2 #", Errors::invalid_format},
        {"TREE1", Errors::unexpected_eof},
        {"TREE1 8 # #", Errors::invalid_token},
        {"TREE1 \"8\" #", Errors::unexpected_eof},
        {"TREE1 \"8\" # # extra", Errors::trailing_data},
        {"TREE1 \"8\" \"8\" # # #", Errors::invalid_bst_ordering},
        {"TREE1 \"8\" \"9\" # # #", Errors::invalid_bst_ordering},
        {"TREE1 \"8\" # \"7\" # #", Errors::invalid_bst_ordering},
        {"TREE1 \"8\" \"3\" # \"9\" # # #", Errors::invalid_bst_ordering},
        {"TREE1 \"x\" # #", Errors::invalid_value},
        {"TREE1 \"8x\" # #", Errors::invalid_value},
        {"TREE1 \"999999999999999999999999\" # #", Errors::invalid_value},
        {"TREE1 \"8 # #", Errors::unterminated_value},
        {"TREE1 \"8\"##", Errors::missing_separator},
        {"TREE1 #junk", Errors::missing_separator},
    };
    for (const auto& [text, error] : invalid) {
        SCOPED_TRACE(text);
        auto result = SearchTree<int>::from_string(text);
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().code, error.code);
        EXPECT_EQ(result.error().message, error.message);
    }
    SearchTree<int> tree{5, 4, 6};
    const auto before = tree.to_string().value();
    std::istringstream in("TREE1 \"8\" \"9\" # # #");
    in >> tree;
    EXPECT_TRUE(in.fail());
    EXPECT_EQ(tree.to_string().value(), before);
    std::istringstream throwing("bad");
    throwing.exceptions(std::ios::failbit);
    EXPECT_THROW(throwing >> tree, std::ios_base::failure);
    EXPECT_EQ(tree.to_string().value(), before);
}

TEST(Tree, StringsEscapeQuotesBackslashesWhitespaceAndHash) {
    const SearchTree<std::string> tree{"", "#", "two words", "quote\"slash\\\nline", "Привет"};
    auto copy = SearchTree<std::string>::from_string(tree.to_string().value()).value();
    EXPECT_EQ(copy.to_string().value(), tree.to_string().value());
    EXPECT_EQ(tree_values(copy), tree_values(tree));
}

TEST(Tree, DoublesRoundTripExactly) {
    const SearchTree<double> tree{0.1, -1.5, 1.0 / 3, std::numeric_limits<double>::max(),
                                  std::numeric_limits<double>::min(), std::numeric_limits<double>::denorm_min()};
    auto copy = SearchTree<double>::from_string(tree.to_string().value()).value();
    EXPECT_EQ(tree_values(copy), tree_values(tree));
    auto decoded = SearchTree<double>::from_string("TREE1 \"nan\" # #");
    ASSERT_FALSE(decoded);
    EXPECT_EQ(decoded.error().code, SerializationErrors::non_finite_value.code);
    auto encoded = ValueCodec<double>::encode(std::numeric_limits<double>::infinity());
    ASSERT_FALSE(encoded);
    EXPECT_EQ(encoded.error().code, SerializationErrors::non_finite_value.code);
}

struct ComplexLess {
    bool operator()(const std::complex<double>& left, const std::complex<double>& right) const {
        return std::tuple(left.real(), left.imag()) < std::tuple(right.real(), right.imag());
    }
};

TEST(Tree, ComplexNumbersWithCustomComparator) {
    using Tree = SearchTree<std::complex<double>>;
    Tree tree({{2, 1}, {1, 5}, {2, -1}, {0.1, 1.0 / 3}}, ComplexLess{});
    EXPECT_EQ(tree.size(), 4U);
    EXPECT_TRUE(tree.contains({2, -1}));
    EXPECT_EQ(Tree::from_string(tree.to_string().value(), ComplexLess{}).value().to_string().value(), tree.to_string().value());
    EXPECT_TRUE(tree.erase({1, 5}));
    const std::complex<double> tiny(std::numeric_limits<double>::denorm_min(), -0.0);
    EXPECT_EQ(ValueCodec<std::complex<double>>::decode(ValueCodec<std::complex<double>>::encode(tiny).value()).value(), tiny);
    const auto invalid = ValueCodec<std::complex<double>>::decode("(1,2,3)");
    ASSERT_FALSE(invalid);
    EXPECT_EQ(invalid.error().code, SerializationErrors::invalid_value.code);
}

TEST(Tree, StudentCodecAndExactSubtreeComparison) {
    const auto student = Student::create(12, "Иван \"Иванов\"", "2005-04-12").value();
    SearchTree<Student> tree{student, Student::create(7, "Анна", "2006-03-01").value()};
    EXPECT_FALSE(tree.insert(Student::create(12, "Other name", "2000-01-01").value()));
    auto copy = SearchTree<Student>::from_string(tree.to_string().value()).value();
    ASSERT_TRUE(copy.find(student));
    EXPECT_EQ(copy.find(student).value().get(), student);
    EXPECT_TRUE(tree.contains_subtree(copy));
    EXPECT_FALSE(tree.contains_subtree(SearchTree<Student>{Student::create(7, "Different", "2006-03-01").value()}));
    const auto invalid = ValueCodec<Student>::decode("12 unquoted \"date\"");
    ASSERT_FALSE(invalid);
    EXPECT_EQ(invalid.error().code, SerializationErrors::invalid_token.code);
}

template <typename T>
void verify_ordinary_tree_operations(const T& low, const T& middle, const T& high) {
    using Tree = SearchTree<T>;
    static_assert(std::same_as<typename Tree::value_type, T>);
    Tree tree{middle, low};
    EXPECT_FALSE(tree.find(high));
    ASSERT_TRUE(tree.insert(T(high)));
    EXPECT_FALSE(tree.insert(low));
    EXPECT_EQ(tree.size(), 3U);
    EXPECT_TRUE(tree.contains(middle));
    ASSERT_TRUE(tree.find(middle));
    EXPECT_EQ(tree.find(middle)->get(), middle);
    const std::vector<T> ascending{low, middle, high};
    EXPECT_TRUE(tree.key_comp()(low, middle));
    EXPECT_EQ(std::vector<T>(tree.begin(), tree.end()), ascending);

    std::vector<T> preorder;
    tree.for_each_node([&](const T& key, std::size_t, TreeBranch) { preorder.push_back(key); });
    EXPECT_EQ(preorder, (std::vector<T>{middle, low, high}));
    EXPECT_EQ(tree_values(tree.map([&](const T&) { return high; })), (std::vector<T>{high}));
    EXPECT_EQ(tree_values(tree.where([&](const T& key) { return key == low; })), (std::vector<T>{low}));
    EXPECT_EQ(tree.reduce([](const T& key, std::vector<T> keys) {
        keys.push_back(key);
        return keys;
    }, std::vector<T>{}), ascending);
    const auto child = tree.subtree(low);
    ASSERT_TRUE(child);
    EXPECT_TRUE(tree.contains_subtree(*child));
    EXPECT_NE(&child->find(low)->get(), &tree.find(low)->get());

    const auto text = tree.to_string();
    ASSERT_TRUE(text);
    const auto restored = Tree::from_string(*text);
    ASSERT_TRUE(restored);
    EXPECT_TRUE(restored->contains_subtree(tree));
    std::stringstream stream;
    stream << tree;
    Tree streamed;
    stream >> streamed;
    ASSERT_FALSE(stream.fail());
    EXPECT_TRUE(streamed.contains_subtree(tree));

    Tree copy = tree;
    ASSERT_TRUE(copy.erase(middle));
    EXPECT_EQ(tree_values(copy), (std::vector<T>{low, high}));
    EXPECT_EQ(tree_values(tree), ascending);
    streamed = copy;
    Tree moved = std::move(streamed);
    EXPECT_TRUE(streamed.empty());
    EXPECT_TRUE(streamed.insert(low));
    moved.swap(tree);
    EXPECT_EQ(tree_values(moved), ascending);
    EXPECT_EQ(tree_values(tree), (std::vector<T>{low, high}));
    moved.clear();
    EXPECT_TRUE(moved.empty());
}

TEST(Tree, OrdinaryTreeSupportsEveryLegacyValueType) {
    {
        SCOPED_TRACE("int");
        verify_ordinary_tree_operations(1, 2, 3);
    }
    {
        SCOPED_TRACE("double");
        verify_ordinary_tree_operations(-0.25, 0.5, 1.25);
    }
    {
        SCOPED_TRACE("std::string");
        verify_ordinary_tree_operations(std::string{"a"}, std::string{"b b"}, std::string{"c"});
    }
    {
        SCOPED_TRACE("Student");
        verify_ordinary_tree_operations(
            Student::create(1, "Alice", "2005-01-02").value(),
            Student::create(2, "Bob", "2004-03-04").value(),
            Student::create(3, "Carol", "2006-05-06").value());
    }
}

struct DirectionCompare {
    bool descending = false;
    bool operator()(int left, int right) const { return descending ? left > right : left < right; }
};

TEST(Tree, StatefulComparatorSurvivesAllFactories) {
    using Tree = SearchTree<int>;
    Tree tree({2, 1, 3}, DirectionCompare{true});
    EXPECT_EQ(tree_values(tree), (std::vector{3, 2, 1}));
    EXPECT_EQ(tree_values(Tree(tree)), tree_values(tree));
    EXPECT_EQ(tree_values(tree.map([](int x) { return x; })), tree_values(tree));
    EXPECT_EQ(tree_values(tree.where([](int) { return true; })), tree_values(tree));
    EXPECT_EQ(tree_values(tree.subtree(2).value()), tree_values(tree));
    EXPECT_EQ(Tree::from_string(tree.to_string().value(), DirectionCompare{true}).value().to_string().value(), tree.to_string().value());
    std::istringstream in(tree.to_string().value());
    Tree target(DirectionCompare{true});
    in >> target;
    EXPECT_EQ(target.to_string().value(), tree.to_string().value());
}

struct ThrowingValue {
    int value;
    static inline int copies_left = -1;
    explicit ThrowingValue(int item) : value(item) {}
    ThrowingValue(const ThrowingValue& other) : value(other.value) {
        if (copies_left == 0) {
            throw std::runtime_error("copy failed");
        }
        if (copies_left > 0) { --copies_left; }
    }
    ThrowingValue(ThrowingValue&&) noexcept = default;
    ThrowingValue& operator=(const ThrowingValue&) = delete;
    friend bool operator<(const ThrowingValue& a, const ThrowingValue& b) { return a.value < b.value; }
};

TEST(Tree, EraseTransplantsSuccessorsWithoutCopyingOrAssigningValues) {
    const std::vector<int> cases[]{
        {8, 3, 10},
        {8, 3, 10, 12},
        {20, 8, 30, 3, 10, 12},
        {1, 8, 3, 10, 12},
        {8, 3, 20, 10, 12, 30},
        {40, 8, 50, 3, 20, 10, 12, 30},
        {1, 8, 3, 20, 10, 12, 30}
    };
    for (const auto& values : cases) {
        SearchTree<ThrowingValue> tree;
        for (int value : values) tree.insert(ThrowingValue(value));
        std::vector<std::pair<int, const ThrowingValue*>> addresses;
        tree.for_each([&](const ThrowingValue& value) {
            if (value.value != 8) addresses.push_back({value.value, &value});
        });

        ThrowingValue::copies_left = 0;
        bool erased = false;
        EXPECT_NO_THROW(erased = tree.erase(ThrowingValue(8)));
        ThrowingValue::copies_left = -1;
        ASSERT_TRUE(erased);
        EXPECT_EQ(tree.size(), values.size() - 1);
        EXPECT_FALSE(tree.contains(ThrowingValue(8)));
        for (const auto& [value, address] : addresses) {
            const auto found = tree.find(ThrowingValue(value));
            ASSERT_TRUE(found);
            EXPECT_EQ(&found->get(), address);
        }
    }
}

TEST(Tree, EraseUsesPhysicalSuccessorWithDescendingComparator) {
    SearchTree<int> tree({8, 3, 10, 6, 1, 4}, std::greater<int>{});
    const auto* successor = &tree.find(6).value().get();
    EXPECT_TRUE(tree.erase(8));
    EXPECT_EQ(&tree.find(6).value().get(), successor);
    EXPECT_EQ(tree.to_string().value(),
              "TREE1 \"6\" \"10\" # # \"3\" \"4\" # # \"1\" # #");
}

TEST(Tree, FailedCopiesAndCallbacksPreserveSources) {
    SearchTree<ThrowingValue> source;
    for (int value : {4, 2, 6, 1, 3}) { source.insert(ThrowingValue(value)); }
    SearchTree<ThrowingValue> target;
    target.insert(ThrowingValue(99));
    ThrowingValue::copies_left = 2;
    EXPECT_THROW(target = source, std::runtime_error);
    EXPECT_EQ(target.size(), 1U);
    EXPECT_TRUE(target.contains(ThrowingValue(99)));
    ThrowingValue::copies_left = 0;
    ThrowingValue value(10);
    EXPECT_THROW(source.insert(value), std::runtime_error);
    EXPECT_EQ(source.size(), 5U);
    ThrowingValue::copies_left = -1;
    EXPECT_TRUE(source.erase(ThrowingValue(4))); // no T assignment needed
    SearchTree<int> tree{2, 1, 3};
    EXPECT_THROW(tree.map([](int x) -> int {
        if (x == 3) { throw std::runtime_error("map failed"); }
        return x;
    }), std::runtime_error);
    EXPECT_THROW(tree.where([](int) -> bool { throw std::runtime_error("predicate failed"); }), std::runtime_error);
    EXPECT_EQ(tree_values(tree), (std::vector{1, 2, 3}));
}

struct ThrowingCompare {
    std::shared_ptr<bool> fail;
    bool operator()(int left, int right) const {
        if (*fail) { throw std::runtime_error("comparison failed"); }
        return left < right;
    }
};

TEST(Tree, ThrowingComparatorDoesNotDetachNodesOrCommitInput) {
    auto fail = std::make_shared<bool>(false);
    SearchTree<int> tree({4, 2, 6}, ThrowingCompare{fail});
    const auto before = tree.to_string().value();
    *fail = true;
    EXPECT_THROW(tree.insert(5), std::runtime_error);
    EXPECT_THROW(tree.erase(4), std::runtime_error);
    EXPECT_THROW(tree.find(2), std::runtime_error);
    std::istringstream in("TREE1 \"8\" \"3\" # # #");
    EXPECT_THROW(in >> tree, std::runtime_error);
    EXPECT_EQ(tree.to_string().value(), before);
    EXPECT_EQ(tree.size(), 3U);
    *fail = false;
    EXPECT_TRUE(tree.erase(4));
}

TEST(Tree, DeepTreesUseNoRecursiveDestructionCopyOrParsing) {
    constexpr int count = 100000;
    std::ostringstream text;
    text << "TREE1 ";
    for (int i = 0; i < count; ++i) { text << '"' << i << "\" # "; }
    text << '#';
    auto tree = SearchTree<int>::from_string(text.str()).value();
    EXPECT_EQ(tree.size(), static_cast<std::size_t>(count));
    std::size_t visits = 0;
    bool metadata_valid = true;
    tree.for_each_node([&](const int& value, std::size_t depth, TreeBranch branch) {
        metadata_valid = metadata_valid && value == static_cast<int>(visits) && depth == visits &&
            branch == (visits == 0 ? TreeBranch::root : TreeBranch::right);
        ++visits;
    });
    EXPECT_EQ(visits, static_cast<std::size_t>(count));
    EXPECT_TRUE(metadata_valid);
    auto copy = tree;
    EXPECT_TRUE(tree.contains_subtree(copy));
    EXPECT_EQ(copy.to_string().value(), text.str());
    EXPECT_EQ(copy.reduce([](int value, long long acc) { return acc + value; }, 0LL),
              static_cast<long long>(count) * (count - 1) / 2);
    auto subtree = tree.subtree(count - 10).value();
    EXPECT_EQ(subtree.size(), 10U);
    EXPECT_TRUE(tree.erase(count - 1));
    copy = tree;
    EXPECT_EQ(copy.to_string().value(), tree.to_string().value());
    copy = SearchTree<int>{-1};
    EXPECT_TRUE(copy.contains(-1));
    EXPECT_EQ(copy.size(), 1U);
    copy.clear();
    EXPECT_TRUE(copy.empty());
    // The nearly complete temporary tree must also be destroyed safely on error.
    const auto incomplete = SearchTree<int>::from_string(text.str().substr(0, text.str().size() - 1));
    ASSERT_FALSE(incomplete);
    EXPECT_EQ(incomplete.error().code, SerializationErrors::unexpected_eof.code);
    std::ostringstream left_text;
    left_text << "TREE1 ";
    for (int i = count; i > 0; --i) { left_text << '"' << i << "\" "; }
    for (int i = 0; i <= count; ++i) { left_text << "# "; }
    auto left_tree = SearchTree<int>::from_string(left_text.str()).value();
    EXPECT_EQ(left_tree.size(), static_cast<std::size_t>(count));
    visits = 0;
    metadata_valid = true;
    left_tree.for_each_node([&](const int& value, std::size_t depth, TreeBranch branch) {
        metadata_valid = metadata_valid && value == count - static_cast<int>(visits) && depth == visits &&
            branch == (visits == 0 ? TreeBranch::root : TreeBranch::left);
        ++visits;
    });
    EXPECT_EQ(visits, static_cast<std::size_t>(count));
    EXPECT_TRUE(metadata_valid);
    left_tree.clear();
}

TEST(Tree, SearchAndTraversalDoNotKeepRemovedValuesAlive) {
    using Value = std::shared_ptr<int>;
    struct ByValue {
        bool operator()(const Value& a, const Value& b) const { return *a < *b; }
    };
    SearchTree<Value> tree(ByValue{});
    auto root_value = std::make_shared<int>(8);
    std::weak_ptr<int> root_watch = root_value;
    tree.insert(std::move(root_value));
    tree.insert(std::make_shared<int>(3));
    auto successor_value = std::make_shared<int>(10);
    std::weak_ptr<int> successor_watch = successor_value;
    tree.insert(std::move(successor_value));
    const auto match = tree.find(std::make_shared<int>(8));
    static_assert(std::is_same_v<decltype(tree.find(root_value)),
                  std::optional<std::reference_wrapper<const Value>>>);
    ASSERT_TRUE(match);
    tree.for_each([](const Value&) {});
    tree.for_each_node([](const Value&, std::size_t, TreeBranch) {});
    auto independent = tree.subtree(std::make_shared<int>(3)).value();
    EXPECT_TRUE(tree.erase(match->get()));
    EXPECT_TRUE(root_watch.expired()); // the optional reference did not own the erased node
    EXPECT_FALSE(successor_watch.expired());
    tree.clear();
    EXPECT_TRUE(successor_watch.expired());
    EXPECT_TRUE(independent.contains(std::make_shared<int>(3)));
}

TEST(Tree, MovePreservesElementIdentityAndComparatorForReuse) {
    auto failure_switch = std::make_shared<bool>(false);
    SearchTree<int> source({3, 1, 4}, ThrowingCompare{failure_switch});
    const int& original = source.find(3).value().get();
    auto moved = std::move(source);
    EXPECT_EQ(&moved.find(3).value().get(), &original);
    ASSERT_NE(source.key_comp().target<ThrowingCompare>(), nullptr);
    EXPECT_EQ(source.key_comp().target<ThrowingCompare>()->fail, failure_switch);
    EXPECT_TRUE(source.insert(7));
    EXPECT_TRUE(source.contains(7));
    source = std::move(moved);
    EXPECT_TRUE(moved.empty());
    EXPECT_EQ(&source.find(3).value().get(), &original);
    ASSERT_NE(moved.key_comp().target<ThrowingCompare>(), nullptr);
    EXPECT_EQ(moved.key_comp().target<ThrowingCompare>()->fail, failure_switch);
    EXPECT_TRUE(moved.insert(5));
    EXPECT_TRUE(moved.contains(5));
}

struct CopyFailureCompare {
    static inline bool fail_copy = false;
    bool descending = false;

    explicit CopyFailureCompare(bool reverse = false) : descending(reverse) {}
    CopyFailureCompare(const CopyFailureCompare& other) : descending(other.descending) {
        if (fail_copy) throw std::runtime_error("comparator copy");
    }
    CopyFailureCompare(CopyFailureCompare&&) noexcept = default;
    CopyFailureCompare& operator=(CopyFailureCompare&&) noexcept = default;

    bool operator()(int a, int b) const { return descending ? a > b : a < b; }
};

TEST(Tree, ExplicitAssignmentsPreserveBothTreesOnComparatorCopyFailure) {
    using Tree = SearchTree<int>;
    Tree source({4, 2, 6}, CopyFailureCompare{true});
    Tree target({1, 0}, CopyFailureCompare{false});
    const auto original_source = source.to_string().value();
    const auto original_target = target.to_string().value();
    CopyFailureCompare::fail_copy = true;
    EXPECT_THROW(target = source, std::runtime_error);
    EXPECT_THROW(target = std::move(source), std::runtime_error);
    CopyFailureCompare::fail_copy = false;
    EXPECT_EQ(source.to_string().value(), original_source);
    EXPECT_EQ(target.to_string().value(), original_target);
    EXPECT_FALSE(target.key_comp()(2, 1));

    target = source;
    EXPECT_TRUE(target.key_comp()(2, 1));
    EXPECT_NE(&target.find(4).value().get(), &source.find(4).value().get());
    const auto* original = &source.find(4).value().get();
    target = std::move(source);
    EXPECT_EQ(&target.find(4).value().get(), original);
    EXPECT_TRUE(target.key_comp()(2, 1));
    EXPECT_TRUE(source.empty());
    EXPECT_TRUE(source.key_comp()(2, 1));
    EXPECT_TRUE(source.insert(8));
}

struct FallibleCompare {
    static inline bool fail_move = false;
    static inline bool fail_assignment = false;
    bool descending = false;

    explicit FallibleCompare(bool reverse = false) : descending(reverse) {}
    FallibleCompare(const FallibleCompare&) = default;
    FallibleCompare(FallibleCompare&& other) : descending(other.descending) {
        if (fail_move) throw std::runtime_error("comparator move");
    }
    FallibleCompare& operator=(FallibleCompare&& other) {
        descending = other.descending;
        if (fail_assignment) throw std::runtime_error("comparator assignment");
        return *this;
    }
    friend void swap(FallibleCompare& left, FallibleCompare& right) noexcept {
        std::swap(left.descending, right.descending);
    }
    bool operator()(int a, int b) const { return descending ? a > b : a < b; }
};

TEST(Tree, TreeAssignmentDoesNotMoveOrAssignTheStoredComparator) {
    SearchTree<int> source({4, 2, 6}, FallibleCompare{true});
    SearchTree<int> target({1, 0}, FallibleCompare{false});
    const auto original_source = source.to_string().value();

    FallibleCompare::fail_move = true;
    FallibleCompare::fail_assignment = true;
    EXPECT_NO_THROW(target = source);
    EXPECT_EQ(target.to_string().value(), original_source);
    EXPECT_EQ(source.to_string().value(), original_source);
    const auto* address = &source.find(4).value().get();
    EXPECT_NO_THROW(target = std::move(source));
    FallibleCompare::fail_move = false;
    FallibleCompare::fail_assignment = false;

    EXPECT_EQ(&target.find(4).value().get(), address);
    EXPECT_TRUE(source.empty());
    EXPECT_TRUE(source.insert(8));
}

TEST(Tree, SwapExchangesNodesAndOrderingWithNothrowComparatorSwap) {
    using Tree = SearchTree<int>;

    Tree left({4, 2, 6}, FallibleCompare{true});
    Tree right({1, 0}, FallibleCompare{false});
    const auto* left_root = &left.find(4).value().get();
    const auto* right_root = &right.find(1).value().get();
    FallibleCompare::fail_move = true;
    FallibleCompare::fail_assignment = true;
    static_assert(noexcept(left.swap(right)));
    left.swap(right);
    left.swap(left);
    FallibleCompare::fail_move = false;
    FallibleCompare::fail_assignment = false;

    EXPECT_FALSE(left.key_comp()(2, 1));
    EXPECT_TRUE(right.key_comp()(2, 1));
    EXPECT_EQ(tree_values(left), (std::vector{0, 1}));
    EXPECT_EQ(tree_values(right), (std::vector{6, 4, 2}));
    EXPECT_EQ(&left.find(1).value().get(), right_root);
    EXPECT_EQ(&right.find(4).value().get(), left_root);
}

struct FallibleValueMove {
    static inline bool fail = false;
    int value;

    explicit FallibleValueMove(int number) : value(number) {}
    FallibleValueMove(const FallibleValueMove&) = default;
    FallibleValueMove(FallibleValueMove&& other) : value(other.value) {
        if (fail) throw std::runtime_error("value move");
    }
    bool operator<(const FallibleValueMove& other) const { return value < other.value; }
};

TEST(Tree, ByValueNodeConstructorKeepsTreeUnchangedOnMoveFailure) {
    SearchTree<FallibleValueMove> tree;
    const FallibleValueMove first(1), second(2);
    EXPECT_TRUE(tree.insert(first));
    const auto* original = &tree.find(first).value().get();
    FallibleValueMove::fail = true;
    EXPECT_NO_THROW(EXPECT_FALSE(tree.insert(first)));
    EXPECT_THROW(tree.insert(second), std::runtime_error);
    EXPECT_THROW(SearchTree<FallibleValueMove> copy(tree), std::runtime_error);
    FallibleValueMove::fail = false;
    EXPECT_EQ(tree.size(), 1U);
    EXPECT_EQ(&tree.find(first).value().get(), original);
    EXPECT_TRUE(tree.insert(second));
}

bool descending_ints(const int& a, const int& b) {
    return a > b;
}

TEST(Tree, ComparatorIsAnInstancePropertyAndSupportsKeysWithoutOperators) {
    struct Key { int id; };
    SearchTree<Key, std::string> indexed([descending = true](const Key& a, const Key& b) {
        return descending ? a.id > b.id : a.id < b.id;
    });
    static_assert(!std::default_initializable<SearchTree<Key, std::string>>);
    ASSERT_TRUE(indexed.insert({{7}, "seven"}));
    ASSERT_TRUE(indexed.insert({{9}, "nine"}));
    EXPECT_FALSE(indexed.insert({{7}, "duplicate"}));
    EXPECT_EQ(indexed.begin()->key.id, 9);
    EXPECT_EQ(indexed.find({7})->get().value, "seven");
    EXPECT_TRUE(indexed.erase({7}));

    SearchTree<int> a({2, 1, 3}, std::less<int>{});
    SearchTree<int> b({2, 1, 3}, descending_ints);
    EXPECT_EQ(tree_values(a), (std::vector{1, 2, 3}));
    EXPECT_EQ(tree_values(b), (std::vector{3, 2, 1}));
    a = b;
    EXPECT_EQ(tree_values(a), tree_values(b));
    EXPECT_THROW(SearchTree<int>(SearchTree<int>::Compare{}), std::invalid_argument);
}

template <typename Tree>
concept HasMappedLookup = requires(Tree& tree) { tree.find_value(1); };

template <typename Tree>
concept HasSubtreeComparison = requires(const Tree& tree) { tree.contains_subtree(tree); };

TEST(Tree, KeyValueLookupOnlyAllowsEditingPayload) {
    using Tree = SearchTree<int, std::string>;
    static_assert(!HasMappedLookup<SearchTree<int>>);
    static_assert(std::same_as<Tree::key_type, int>);
    static_assert(std::same_as<Tree::mapped_type, std::string>);
    static_assert(std::same_as<Tree::value_type, Entry<int, std::string>>);
    static_assert(std::same_as<SearchTree<int>::value_type, int>);
    static_assert(std::input_iterator<Tree::const_iterator>);

    Tree tree{{2, "same"}, {1, "same"}, {3, "right"}};
    Entry<int, std::string> duplicate{2, std::string(100, 'x')};
    EXPECT_FALSE(tree.insert(std::move(duplicate)));
    EXPECT_EQ(duplicate.value, std::string(100, 'x'));
    EXPECT_EQ(tree.size(), 3U);
    EXPECT_FALSE(tree.find_value(99));
    EXPECT_FALSE(std::as_const(tree).find_value(99));

    auto mapped = tree.find_value(2);
    ASSERT_TRUE(mapped);
    mapped->get() = "updated";
    const auto match = tree.find(2);
    const auto const_mapped = std::as_const(tree).find_value(2);
    ASSERT_TRUE(match);
    ASSERT_TRUE(const_mapped);
    static_assert(std::same_as<decltype(match->get()), const Tree::value_type&>);
    static_assert(std::same_as<decltype(const_mapped->get()), const std::string&>);
    EXPECT_EQ(match->get().key, 2);
    EXPECT_EQ(match->get().value, "updated");
    EXPECT_EQ(&match->get().value, &const_mapped->get());
    EXPECT_TRUE(tree.erase(2));
    EXPECT_EQ(tree.find(3)->get().value, "right");
    EXPECT_EQ(tree.find(1)->get().value, "same");
}

TEST(Tree, KeyAndPayloadCanHaveTheSameType) {
    using Tree = SearchTree<int, int>;
    static_assert(std::same_as<Tree::value_type, Entry<int, int>>);
    Tree tree{{20, 1}, {10, 1}, {30, 0}};
    EXPECT_EQ(tree_values(tree), (std::vector<Tree::value_type>{{10, 1}, {20, 1}, {30, 0}}));
    EXPECT_FALSE(tree.insert({20, 99}));
    EXPECT_FALSE(tree.find(1));
    EXPECT_FALSE(tree.erase(99));

    auto payload = tree.find_value(20);
    ASSERT_TRUE(payload);
    payload->get() = -100;
    const auto saved = tree.to_string();
    ASSERT_TRUE(saved);
    EXPECT_EQ(*saved, R"(TREE2 "20" "-100" "10" "1" # # "30" "0" # #)");
    auto restored = Tree::from_string(*saved);
    ASSERT_TRUE(restored);
    EXPECT_TRUE(restored->contains_subtree(tree));
    EXPECT_TRUE(restored->erase(20));
    EXPECT_EQ(tree_values(*restored), (std::vector<Tree::value_type>{{10, 1}, {30, 0}}));
    EXPECT_TRUE(tree.contains(20));
}

TEST(Tree, NonComparableAndMoveOnlyPayloadsNeedOnlyKeys) {
    using Actions = SearchTree<int, std::function<void()>>;
    static_assert(!HasSubtreeComparison<Actions>);
    Actions actions;
    int calls = 0;
    ASSERT_TRUE(actions.insert({2, [&] { calls += 2; }}));
    ASSERT_TRUE(actions.insert({1, [&] { ++calls; }}));
    ASSERT_TRUE(actions.insert({3, [&] { calls += 3; }}));
    ASSERT_TRUE(actions.find_value(2));
    actions.find_value(2)->get()();
    EXPECT_EQ(calls, 2);
    ASSERT_TRUE(actions.erase(2));
    for (const auto& [key, action] : actions) {
        EXPECT_NE(key, 2);
        action();
    }
    EXPECT_EQ(calls, 6);

    using Pointers = SearchTree<int, std::unique_ptr<int>>;
    static_assert(!std::is_copy_constructible_v<Pointers>);
    Pointers pointers;
    ASSERT_TRUE(pointers.insert({4, std::make_unique<int>(40)}));
    ASSERT_TRUE(pointers.insert({2, std::make_unique<int>(20)}));
    ASSERT_TRUE(pointers.insert({6, std::make_unique<int>(60)}));
    ASSERT_TRUE(pointers.erase(4));
    EXPECT_EQ(*pointers.find_value(6)->get(), 60);
}

TEST(Tree, KeyValueTraversalsRetainEntryAndCursorSemantics) {
    using Tree = SearchTree<int, std::string>;
    const Tree tree{{4, "4"}, {2, "2"}, {6, "6"}, {1, "1"}, {3, "3"}, {5, "5"}, {7, "7"}};
    const Tree empty;
    const Tree singleton{{4, "4"}};
    const Tree chain{{1, "1"}, {2, "2"}, {3, "3"}};
    struct Example {
        TraversalOrder order;
        std::string full;
        std::string chain;
    };
    const Example examples[]{
        {TraversalOrder::root_left_right, "4213657", "123"},
        {TraversalOrder::root_right_left, "4675231", "123"},
        {TraversalOrder::left_root_right, "1234567", "123"},
        {TraversalOrder::left_right_root, "1325764", "321"},
        {TraversalOrder::right_root_left, "7654321", "321"},
        {TraversalOrder::right_left_root, "7563124", "321"},
        {TraversalOrder::breadth_first, "4261357", "123"},
    };
    for (const auto& [order, full, chain_order] : examples) {
        SCOPED_TRACE(static_cast<int>(order));
        const auto range = tree.values(order);
        const std::vector<Tree::value_type> entries(range.begin(), range.end());
        std::string seen;
        for (const auto& [key, value] : entries) {
            EXPECT_EQ(value, std::to_string(key));
            seen += value;
        }
        EXPECT_EQ(seen, full);
        EXPECT_TRUE(tree_values(empty, order).empty());
        EXPECT_EQ(tree_values(singleton, order), (std::vector<Tree::value_type>{{4, "4"}}));
        seen.clear();
        chain.for_each([&](const auto& entry) { seen += entry.value; }, order);
        EXPECT_EQ(seen, chain_order);
        auto it = range.begin();
        auto copy = it;
        EXPECT_EQ(it++->value, full.substr(0, 1));
        EXPECT_NE(it, copy);
        EXPECT_EQ(++copy, it);
    }
    std::string default_order;
    for (const auto& [key, value] : tree) {
        EXPECT_EQ(value, std::to_string(key));
        default_order += value;
    }
    EXPECT_EQ(default_order, "1234567");
}

TEST(Tree, KeyValueTransformsAndSubtreesPreserveComparatorAndWholeEntries) {
    using Tree = SearchTree<int, std::string>;
    Tree tree({{2, "root"}, {1, "second"}, {3, "first child"}}, std::greater<int>{});
    auto mapped = tree.map([](const auto& entry) {
        return Tree::value_type{entry.key % 2, entry.value};
    });
    EXPECT_TRUE(mapped.key_comp()(2, 1));
    EXPECT_EQ(mapped.size(), 2U);
    EXPECT_EQ(mapped.find_value(1)->get(), "first child");
    auto filtered = tree.where([](const auto& entry) { return entry.key != 2; });
    EXPECT_EQ(tree_values(filtered), (std::vector<Tree::value_type>{{3, "first child"}, {1, "second"}}));
    EXPECT_EQ(tree.reduce([](const auto& entry, std::string keys) {
        return keys + std::to_string(entry.key);
    }, std::string{}), "321");

    auto child = tree.subtree(3);
    ASSERT_TRUE(child);
    ASSERT_TRUE(tree.contains_subtree(*child));
    EXPECT_NE(&child->find(3)->get(), &tree.find(3)->get());
    child->find_value(3)->get() = "different";
    EXPECT_FALSE(tree.contains_subtree(*child));
    EXPECT_FALSE(tree.subtree(99));
}

TEST(Tree, KeyValueFormatPreservesStructureAndReadsOneStreamRecord) {
    using Tree = SearchTree<int, std::string>;
    const Tree sample{{8, "Apple"}, {3, "Banana"}, {10, "Orange"}};
    EXPECT_EQ(sample.to_string().value(),
              R"(TREE2 "8" "Apple" "3" "Banana" # # "10" "Orange" # #)");
    const Tree tree({{8, ""}, {3, "#"}, {10, "quote\" slash\\ space\nline"}}, std::greater<int>{});
    const auto saved = tree.to_string();
    ASSERT_TRUE(saved);
    const auto restored = Tree::from_string(*saved, std::greater<int>{});
    ASSERT_TRUE(restored);
    EXPECT_TRUE(restored->contains_subtree(tree));
    EXPECT_EQ(restored->to_string().value(), *saved);

    std::stringstream stream;
    stream << tree << ' ' << Tree{};
    Tree first(std::greater<int>{});
    Tree second{{99, "old"}};
    stream >> first >> second;
    EXPECT_FALSE(stream.fail());
    EXPECT_EQ(first.to_string().value(), *saved);
    EXPECT_TRUE(second.empty());

    const auto missing = Tree::from_string(R"(TREE2 "8" # # #)");
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().code, SerializationErrors::missing_field.code);
    const auto legacy = Tree::from_string("TREE1 #");
    ASSERT_FALSE(legacy);
    EXPECT_EQ(legacy.error().code, SerializationErrors::invalid_format.code);
    std::istringstream malformed(R"(TREE2 "8" "root" "8" "duplicate" # # #)");
    malformed >> first;
    EXPECT_TRUE(malformed.fail());
    EXPECT_EQ(first.to_string().value(), *saved);
}

struct UnwritableValue {};

std::ostream& operator<<(std::ostream& out, const UnwritableValue&) {
    out.setstate(std::ios::failbit);
    return out;
}

TEST(Tree, SerializationReportsStreamFailureAndFailedEncoding) {
    std::istringstream bad("TREE1 #");
    bad.setstate(std::ios::badbit);
    const auto read = read_value<int>(bad);
    ASSERT_FALSE(read);
    EXPECT_EQ(read.error().code, SerializationErrors::stream_error.code);
    SearchTree<int> tree{7};
    bad >> tree;
    EXPECT_TRUE(bad.bad());
    EXPECT_TRUE(tree.contains(7));

    std::ostream broken(nullptr);
    const auto write = write_value(broken, 7);
    ASSERT_FALSE(write);
    EXPECT_EQ(write.error().code, SerializationErrors::stream_error.code);
    const auto unwritable = ValueCodec<UnwritableValue>::encode({});
    ASSERT_FALSE(unwritable);
    EXPECT_EQ(unwritable.error().code, SerializationErrors::cannot_encode_value.code);

    const SearchTree<double> non_finite{std::numeric_limits<double>::infinity()};
    const auto result = non_finite.to_string();
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, SerializationErrors::non_finite_value.code);
    std::ostringstream stream;
    stream << non_finite;
    EXPECT_TRUE(stream.fail());
    std::ostringstream throwing;
    throwing.exceptions(std::ios::failbit);
    EXPECT_THROW(throwing << non_finite, std::ios_base::failure);
}

TEST(Tree, StudentFactoryAndKeyValueCodecReportErrors) {
    const auto id = Student::create(0, "Anna", "2006-01-03");
    ASSERT_FALSE(id);
    EXPECT_EQ(id.error().code, StudentErrors::invalid_id.code);
    EXPECT_EQ(id.error().message, StudentErrors::invalid_id.message);
    const auto name = Student::create(1, "", "2006-01-03");
    ASSERT_FALSE(name);
    EXPECT_EQ(name.error().code, StudentErrors::empty_name.code);
    const auto birth_date = Student::create(1, "Anna", "");
    ASSERT_FALSE(birth_date);
    EXPECT_EQ(birth_date.error().code, StudentErrors::empty_birth_date.code);
    EXPECT_FALSE(ValueCodec<Student>::encode(Student{}));

    const auto missing = ValueCodec<Student>::decode(R"(1 # "2006-01-03")");
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().code, SerializationErrors::missing_field.code);
    const auto invalid = ValueCodec<Student>::decode(R"(0 "Anna" "2006-01-03")");
    ASSERT_FALSE(invalid);
    EXPECT_EQ(invalid.error().code, SerializationErrors::invalid_value.code);

    // The entry key and the student's ID are independent.
    auto student = Student::create(7, "Anna \"A\"", "2006-01-03");
    ASSERT_TRUE(student);
    const SearchTree<int, Student> catalog{{200, *student}, {100, *student}};
    auto restored = SearchTree<int, Student>::from_string(catalog.to_string().value());
    ASSERT_TRUE(restored);
    EXPECT_TRUE(restored->contains_subtree(catalog));
    ASSERT_TRUE(restored->find_value(200));
    EXPECT_EQ(restored->find_value(200)->get().id(), 7);
}
