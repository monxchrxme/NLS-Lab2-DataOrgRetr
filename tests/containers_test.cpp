#include <lab2/heap_sort.hpp>
#include "lab2/indexes.hpp"
#include "lab2/search_query.hpp"
#include <limits>
#include <gtest/gtest.h>

#include <algorithm>
#include <concepts>
#include <memory>
#include <random>
#include <string>
#include <type_traits>
#include <vector>

struct NonCopyAssignable {
    int value{};
    NonCopyAssignable() = default;
    explicit NonCopyAssignable(int value) : value(value) {}
    NonCopyAssignable(const NonCopyAssignable&) = default;
    NonCopyAssignable(NonCopyAssignable&&) = default;
    NonCopyAssignable& operator=(const NonCopyAssignable&) = delete;
    NonCopyAssignable& operator=(NonCopyAssignable&&) = default;
    bool operator<(const NonCopyAssignable& other) const { return value < other.value; }
};

static_assert(std::default_initializable<NonCopyAssignable>);
static_assert(std::movable<NonCopyAssignable>);
static_assert(std::copy_constructible<NonCopyAssignable>);
static_assert(!std::is_copy_assignable_v<NonCopyAssignable>);
static_assert(!std::copy_constructible<SortedSequence<NonCopyAssignable>>);
static_assert(!std::is_copy_assignable_v<SortedSequence<NonCopyAssignable>>);
static_assert(std::movable<SortedSequence<NonCopyAssignable>>);
static_assert(std::copyable<SortedSequence<int>>);

template <typename Sequence>
auto as_vector(const Sequence& sequence) {
    using T = std::remove_cvref_t<decltype(*sequence.begin())>;
    std::vector<T> result;
    for (const auto& value : sequence) result.push_back(value);
    return result;
}

TEST(HeapSort, IntegerCasesAndComparators) {
    const std::vector<int> cases[] = {{}, {7}, {2, 1}, {1, 2}, {3, 1, 2}, {4, 2, 1, 3},
        {1, 2, 3, 4, 5}, {5, 4, 3, 2, 1}, {-2, -9, 4, 0, -2, 4}, {8, 8, 8, 8, 8}};
    for (const auto& input : cases) {
        DynamicArray<int> values;
        for (auto value : input) values.push_back(value);
        heap_sort(values);
        auto result = as_vector(values);
        EXPECT_EQ(result.size(), input.size());
        EXPECT_TRUE(std::is_sorted(result.begin(), result.end()));
        EXPECT_TRUE(std::is_permutation(result.begin(), result.end(), input.begin(), input.end()));
        heap_sort(values, std::greater<>{});
        result = as_vector(values);
        EXPECT_TRUE(std::is_sorted(result.begin(), result.end(), std::greater<>{}));
        EXPECT_TRUE(std::is_permutation(result.begin(), result.end(), input.begin(), input.end()));
    }
    DynamicArray<int> values{3, -1, 3, 0, -2};
    heap_sort(values);
    EXPECT_EQ(as_vector(values), (std::vector<int>{-2, -1, 0, 3, 3}));
}

TEST(HeapSort, SeededRandomizedOrderAndPermutation) {
    std::mt19937 random(223);
    for (std::size_t count = 0; count < 128; ++count) {
        std::vector<int> values(count);
        for (auto& value : values) value = static_cast<int>(random() % 63) - 31;
        const auto original = values;
        heap_sort(values);
        EXPECT_TRUE(std::is_sorted(values.begin(), values.end()));
        EXPECT_TRUE(std::is_permutation(values.begin(), values.end(), original.begin(), original.end()));
        heap_sort(values, std::greater<>{});
        EXPECT_TRUE(std::is_sorted(values.begin(), values.end(), std::greater<>{}));
        EXPECT_TRUE(std::is_permutation(values.begin(), values.end(), original.begin(), original.end()));
    }
}

TEST(HeapSort, StringsCompositeKeysAndIndexEntryComparator) {
    DynamicArray<std::string> strings{"бета", "альфа", "USB", "альфа"};
    heap_sort(strings);
    EXPECT_EQ(as_vector(strings), (std::vector<std::string>{"USB", "альфа", "альфа", "бета"}));
    DynamicArray<NamePrice> keys{{"a", 20}, {"b", 1}, {"a", 20}, {"a", 10}};
    const auto original = keys;
    heap_sort(keys);
    EXPECT_TRUE(std::is_sorted(keys.begin(), keys.end()));
    EXPECT_TRUE(std::is_permutation(keys.begin(), keys.end(), original.begin(), original.end()));
    EXPECT_EQ(keys[0], (NamePrice{"a", 10}));
    EXPECT_EQ(keys[3], (NamePrice{"b", 1}));
    // SortedIndex uses its existing private EntryCompare, including the position tie-breaker.
    SortedIndex<NamePrice> index;
    index.build(original, [](const NamePrice& key) { return key; });
    EXPECT_EQ(as_vector(index.exact({"a", 20})), (std::vector<std::size_t>{0, 2}));
    EXPECT_EQ(as_vector(index.range({"a", 10}, {"b", 1})), (std::vector<std::size_t>{3, 0, 2, 1}));
    SortedIndex<NamePrice> reverse(std::greater<NamePrice>{});
    reverse.build(original, [](const NamePrice& key) { return key; });
    EXPECT_EQ(as_vector(reverse.exact({"a", 20})), (std::vector<std::size_t>{0, 2}));
    EXPECT_EQ(as_vector(reverse.range({"b", 1}, {"a", 10})), (std::vector<std::size_t>{1, 0, 2, 3}));
}

TEST(HeapSort, MoveOnlyElementsAndNoncopyableComparator) {
    struct Value {
        int key;
        std::size_t identity;
        Value(int key, std::size_t identity) : key(key), identity(identity) {}
        Value(const Value&) = delete;
        Value& operator=(const Value&) = delete;
        Value(Value&&) = default;
        Value& operator=(Value&&) = default;
    };
    struct Compare {
        Compare() = default;
        Compare(const Compare&) = delete;
        bool operator()(const Value& a, const Value& b) const { return a.key < b.key; }
    };
    static_assert(std::movable<Value> && !std::copy_constructible<Value> && !std::default_initializable<Value>);
    std::vector<Value> values;
    for (auto key : {3, 1, 3, 0}) values.emplace_back(key, values.size());
    const Compare compare;
    heap_sort(values, compare);
    EXPECT_TRUE(std::is_sorted(values.begin(), values.end(), std::cref(compare)));
    std::vector<std::size_t> identities;
    for (const auto& value : values) identities.push_back(value.identity);
    const std::vector<std::size_t> expected{0, 1, 2, 3};
    EXPECT_TRUE(std::is_permutation(identities.begin(), identities.end(), expected.begin(), expected.end()));
    DynamicArray<std::unique_ptr<int>> pointers;
    for (auto value : {3, 1, 2}) pointers.push_back(std::make_unique<int>(value));
    const int* first = pointers[0].get();
    const int* second = pointers[1].get();
    const int* third = pointers[2].get();
    heap_sort(pointers, [](const auto& a, const auto& b) { return *a < *b; });
    EXPECT_EQ(pointers[0].get(), second);
    EXPECT_EQ(pointers[1].get(), third);
    EXPECT_EQ(pointers[2].get(), first);
}

TEST(HeapSort, SiftDownPrefixAndLargeIndices) {
    DynamicArray<int> values{1, 5, 4, 0, 2, 99};
    sift_down(values, 0, 5, std::less<>{});
    EXPECT_EQ(as_vector(values), (std::vector<int>{5, 2, 4, 0, 1, 99}));
    struct LargeHeap {
        std::size_t root;
        int parent = 0;
        int left = 1;
        int right = 2;
        std::size_t size() const { return std::numeric_limits<std::size_t>::max(); }
        int& operator[](std::size_t index) {
            if (index == root) return parent;
            if (index == size() - 2) return left;
            if (index == size() - 1) return right;
            throw std::out_of_range("Unexpected heap index");
        }
    };
    const auto maximum = std::numeric_limits<std::size_t>::max();
    LargeHeap large{maximum / 2 - 1};
    sift_down(large, large.root, maximum, std::less<>{});
    EXPECT_EQ(large.parent, 2);
    EXPECT_EQ(large.left, 1);
    EXPECT_EQ(large.right, 0);
    sift_down(large, maximum - 1, maximum, std::less<>{});
}

DynamicArray<SplitPolicy> test_policies() {
    return {{}, {SplitMode::golden_section}, {SplitMode::custom, 1, 1}, {SplitMode::custom, 2, 3},
            {SplitMode::custom, 1, 9}, {SplitMode::custom, 9, 1},
            {SplitMode::custom, 1, 1000}, {SplitMode::custom, 1000, 1}};
}

TEST(SortedSequence, EmptySingletonAndInclusiveSubsequence) {
    SortedSequence<int> values;
    EXPECT_TRUE(values.empty());
    EXPECT_FALSE(values.try_first());
    EXPECT_FALSE(values.try_last());
    EXPECT_FALSE(values.try_at(0));
    EXPECT_FALSE(values.index_of(1));
    values.add(2);
    EXPECT_EQ(values.first(), 2);
    EXPECT_EQ(values.last(), 2);
    EXPECT_EQ(values.index_of(2), 0u);
    EXPECT_EQ(values.subsequence(0, 0)->size(), 1u);
    EXPECT_FALSE(values.subsequence(1, 0));
    EXPECT_FALSE(values.subsequence(0, 1));
    values.clear();
    EXPECT_TRUE(values.empty());
}

TEST(SortedSequence, InsertionBulkBuildDuplicatesAndComparator) {
    SortedSequence<int> values;
    for (int value : {4, 1, 3, 1, 5, 0}) values.add(value);
    EXPECT_EQ(as_vector(values), (std::vector<int>{0, 1, 1, 3, 4, 5}));
    EXPECT_EQ(values.index_of(1), 1u);
    EXPECT_FALSE(values.index_of(2));
    EXPECT_EQ(as_vector(*values.subsequence(1, 3)), (std::vector<int>{1, 1, 3}));
    SortedSequence<int> bulk(DynamicArray<int>{5, 1, 4, 0, 3, 1});
    EXPECT_EQ(as_vector(bulk), as_vector(values));
    SortedSequence<int> descending(DynamicArray<int>{1, 3, 2}, std::greater<int>{});
    descending.add(4);
    EXPECT_EQ(as_vector(descending), (std::vector<int>{4, 3, 2, 1}));
    EXPECT_EQ(descending.index_of(2), 2u);
}

TEST(SortedSequence, NonCopyAssignableElementsSupportInsertionMoveAndSubsequence) {
    SortedSequence<NonCopyAssignable> values;
    values.add(NonCopyAssignable{3});
    values.add(NonCopyAssignable{1});
    values.add(NonCopyAssignable{2});
    auto part = values.subsequence(0, 1);
    ASSERT_TRUE(part);
    EXPECT_EQ(part->size(), 2u);
    EXPECT_EQ(part->first().value, 1);
    EXPECT_EQ(part->last().value, 2);
    auto moved = std::move(values);
    values = std::move(moved);
    EXPECT_EQ(values.size(), 3u);
    EXPECT_EQ(values.last().value, 3);
}

TEST(BinarySearch, BoundaryCasesBothPolicies) {
    for (const auto& policy : test_policies()) {
        for (const auto& input : {std::vector<int>{}, {2}, {1, 2}, {2, 2}, {1, 2, 2, 2, 5}}) {
            DynamicArray<int> values;
            for (const int value : input) values.push_back(value);
            for (int key = -1; key <= 7; ++key) {
                const auto lower = static_cast<std::size_t>(std::lower_bound(input.begin(), input.end(), key) - input.begin());
                const auto upper = static_cast<std::size_t>(std::upper_bound(input.begin(), input.end(), key) - input.begin());
                EXPECT_EQ(search_lower_bound(values, key, policy), lower);
                EXPECT_EQ(search_upper_bound(values, key, policy), upper);
                EXPECT_EQ(search_equal_range(values, key, policy), SearchBounds({lower, upper}));
                const auto exact = search_exact(values, key, policy);
                EXPECT_EQ(exact.has_value(), lower != upper);
                if (exact) EXPECT_EQ(*exact, lower);
            }
        }
    }
    EXPECT_NE(search_split(0, 100), search_split(0, 100, {SplitMode::golden_section}));
}

TEST(BinarySearch, SeededRandomizedDifferential) {
    std::mt19937 random(74);
    for (int iteration = 0; iteration < 150; ++iteration) {
        std::vector<int> input(random() % 80);
        for (auto& value : input) value = static_cast<int>(random() % 21);
        const auto original = input;
        heap_sort(input);
        ASSERT_TRUE(std::is_sorted(input.begin(), input.end()));
        ASSERT_TRUE(std::is_permutation(input.begin(), input.end(), original.begin(), original.end()));
        DynamicArray<int> values;
        for (auto value : input) values.push_back(value);
        for (const auto& policy : test_policies()) {
            for (int key = -1; key <= 22; ++key) {
                EXPECT_EQ(search_lower_bound(values, key, policy),
                          static_cast<std::size_t>(std::lower_bound(input.begin(), input.end(), key) - input.begin()));
                EXPECT_EQ(search_upper_bound(values, key, policy),
                          static_cast<std::size_t>(std::upper_bound(input.begin(), input.end(), key) - input.begin()));
            }
        }
    }
}

TEST(Indexes, DuplicateGroupsRangesAndRebuild) {
    DynamicArray<int> input{5, 1, 5, 3, 1, 8};
    TreeIndex<int> tree;
    SortedIndex<int> sorted;
    const auto key = [](int value) { return value; };
    EXPECT_TRUE(tree.exact(1).empty());
    EXPECT_TRUE(sorted.exact(1).empty());
    tree.build(input, key);
    sorted.build(input, key);
    EXPECT_EQ(tree.unique_keys(), 4u);
    EXPECT_EQ(as_vector(tree.exact(5)), (std::vector<std::size_t>{0, 2}));
    for (const auto& policy : test_policies()) {
        for (int low = 0; low <= 9; ++low) {
            for (int high = low; high <= 9; ++high) {
                std::vector<std::size_t> expected;
                for (std::size_t i = 0; i < input.size(); ++i)
                    if (input[i] >= low && input[i] <= high) expected.push_back(i);
                auto a = as_vector(tree.range(low, high));
                auto b = as_vector(sorted.range(low, high, policy));
                EXPECT_TRUE(std::is_permutation(a.begin(), a.end(), expected.begin(), expected.end()));
                EXPECT_TRUE(std::is_permutation(b.begin(), b.end(), expected.begin(), expected.end()));
                heap_sort(a);
                heap_sort(b);
                EXPECT_EQ(a, expected);
                EXPECT_EQ(b, expected);
            }
            EXPECT_EQ(as_vector(tree.exact(low)), as_vector(sorted.exact(low, policy)));
        }
    }
    tree.build(DynamicArray<int>{2}, key);
    sorted.build(DynamicArray<int>{2}, key);
    EXPECT_TRUE(tree.exact(5).empty());
    EXPECT_TRUE(sorted.exact(5).empty());
    tree.clear();
    sorted.clear();
    EXPECT_EQ(tree.unique_keys(), 0u);
    EXPECT_EQ(sorted.size(), 0u);
}

TEST(Indexes, CompositeKeysAndCustomComparator) {
    using Key = NamePrice;
    DynamicArray<Key> input{{"Кабель", 20}, {"Кабель", 10}, {"Мышь", 10}, {"Кабель", 20}};
    TreeIndex<Key> tree;
    SortedIndex<Key> sorted;
    const auto key = [](const Key& value) { return value; };
    tree.build(input, key);
    sorted.build(input, key);
    EXPECT_EQ(as_vector(tree.exact({"Кабель", 20})), (std::vector<std::size_t>{0, 3}));
    auto a = as_vector(tree.range({"Кабель", 10}, {"Кабель", 20}));
    auto b = as_vector(sorted.range({"Кабель", 10}, {"Кабель", 20}, SplitPolicy{SplitMode::golden_section}));
    const std::vector<std::size_t> expected{0, 1, 3};
    EXPECT_TRUE(std::is_permutation(a.begin(), a.end(), expected.begin(), expected.end()));
    EXPECT_TRUE(std::is_permutation(b.begin(), b.end(), expected.begin(), expected.end()));
    heap_sort(a);
    heap_sort(b);
    EXPECT_EQ(a, (std::vector<std::size_t>{0, 1, 3}));
    EXPECT_EQ(a, b);
    TreeIndex<int> reverse_tree(std::greater<int>{});
    SortedIndex<int> reverse_sorted(std::greater<int>{});
    DynamicArray<int> values{1, 3, 2};
    reverse_tree.build(values, [](int value) { return value; });
    reverse_sorted.build(values, [](int value) { return value; });
    EXPECT_EQ(as_vector(reverse_tree.range(3, 2)), as_vector(reverse_sorted.range(3, 2)));
}

TEST(SortedSequence, ComparatorSurvivesCopyMoveSwapAndSubsequence) {
    SortedSequence<int> descending(DynamicArray<int>{1, 2, 3}, std::greater<int>{});
    auto copy = descending;
    SortedSequence<int> assigned;
    assigned = descending;
    assigned.add(4);
    EXPECT_EQ(as_vector(assigned), (std::vector<int>{4, 3, 2, 1}));
    auto moved = std::move(copy);
    copy.add(10); // Moved-from containers retain a valid comparator.
    EXPECT_EQ(copy.first(), 10);
    auto part = moved.subsequence(0, 1);
    ASSERT_TRUE(part);
    part->add(4);
    EXPECT_EQ(as_vector(*part), (std::vector<int>{4, 3, 2}));
    SortedSequence<int> ascending(DynamicArray<int>{4, 5});
    ascending.swap(moved);
    ascending.add(6);
    EXPECT_EQ(as_vector(ascending), (std::vector<int>{6, 3, 2, 1}));
    moved.add(3);
    EXPECT_EQ(as_vector(moved), (std::vector<int>{3, 4, 5}));
    SortedSequence<int>::Compare empty;
    EXPECT_THROW((SortedSequence<int>{empty}), std::invalid_argument);
    static_assert(std::is_same_v<decltype(descending[0]), const int&>);
    EXPECT_EQ(descending.try_at(1)->get(), 2);
    EXPECT_FALSE(descending.try_at(3));
}

TEST(BinarySearch, PolicyValidationAndLargeArithmetic) {
    for (const auto& invalid : {SplitPolicy{SplitMode::custom, 0, 1}, {SplitMode::custom, -1, 2},
                               {SplitMode::custom, 1, 0}, {SplitMode::custom, 1, -1},
                               {SplitMode::custom, 1001, 1}, {SplitMode::custom, 1, 1001},
                               {static_cast<SplitMode>(99), 1, 1}})
        EXPECT_FALSE(invalid.valid());
    EXPECT_TRUE((SplitPolicy{SplitMode::half, -2, 0}.valid()));
    EXPECT_EQ(search_split(0, 100, {SplitMode::half, -2, 0}), 50u);
    EXPECT_EQ(search_split(0, 100, {SplitMode::custom, 2, 3}), 40u);
    const auto maximum = std::numeric_limits<std::size_t>::max();
    EXPECT_EQ(search_split(0, maximum, {SplitMode::custom, 1, 1}), maximum / 2);
    EXPECT_EQ(search_split(0, maximum, {SplitMode::custom, 1, 1000}), maximum / 1001);
    EXPECT_EQ(search_split(0, maximum, {SplitMode::custom, 1000, 1}), maximum - maximum / 1001 - (maximum % 1001 != 0));
    for (const auto& policy : test_policies()) {
        EXPECT_LT(search_split(17, maximum, policy), maximum);
        EXPECT_GE(search_split(17, maximum, policy), 17u);
        EXPECT_EQ(search_partition_point(maximum, [=](std::size_t i) { return i < maximum - 1; }, policy), maximum - 1);
    }
}

TEST(Indexes, HeightIndependentResultsCopiesAndFailedBuild) {
    TreeIndex<int> tree;
    SortedIndex<int> sorted;
    EXPECT_FALSE(tree.height());
    const auto identity = [](int key) { return key; };
    tree.build(DynamicArray<int>{2, 1, 3, 2}, identity);
    sorted.build(DynamicArray<int>{2, 1, 3, 2}, identity);
    EXPECT_EQ(tree.height(), 1u);
    EXPECT_EQ(tree.unique_keys(), 3u);
    auto result = tree.exact(2);
    result[0] = 99;
    EXPECT_EQ(tree.exact(2)[0], 0u);
    auto copy = sorted;
    auto moved = std::move(copy);
    copy.build(DynamicArray<int>{7}, identity);
    EXPECT_EQ(moved.exact(2).size(), 2u);
    EXPECT_EQ(copy.exact(7).size(), 1u);
    const auto fail = [](int key) { if (key == 4) throw std::runtime_error("test failure"); return key; };
    EXPECT_THROW(tree.build(DynamicArray<int>{5, 4}, fail), std::runtime_error);
    EXPECT_THROW(sorted.build(DynamicArray<int>{5, 4}, fail), std::runtime_error);
    EXPECT_EQ(tree.exact(2).size(), 2u);
    EXPECT_EQ(sorted.exact(2).size(), 2u);
    tree.build(DynamicArray<int>{1, 2, 3, 4}, identity);
    EXPECT_EQ(tree.height(), 3u);
    tree.build(DynamicArray<int>{8}, identity);
    EXPECT_EQ(tree.height(), 0u);
}

TEST(BinarySearch, DescendingComparatorAndHeterogeneousKey) {
    const DynamicArray<int> values{5, 3, 3, 1};
    for (const auto& policy : test_policies()) {
        EXPECT_EQ(search_equal_range(values, 3, policy, std::greater<>{}), (SearchBounds{1, 3}));
        EXPECT_EQ(search_exact(values, 1, policy, std::greater<>{}), 3u);
    }
    struct RecordCompare {
        bool operator()(const Entry<int, int>& value, int key) const { return value.key < key; }
        bool operator()(int key, const Entry<int, int>& value) const { return key < value.key; }
    };
    const DynamicArray<Entry<int, int>> entries{{1, 99}, {3, 5}, {3, 7}};
    for (const auto& policy : test_policies())
        EXPECT_EQ(search_equal_range(entries, 3, policy, RecordCompare{}), (SearchBounds{1, 3}));
}
