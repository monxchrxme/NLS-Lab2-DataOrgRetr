#include "lab2/catalog.hpp"
#include <gtest/gtest.h>

#include <compare>
#include <concepts>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>

struct Student {
    int id{};
    std::string surname;
    int group{};
    double average_grade{};
};

struct GroupGrade {
    int group{};
    double grade{};
    auto operator<=>(const GroupGrade&) const = default;
};

struct StudentSchema {
    using Record = Student;
    enum class Field { id, surname, group, average_grade, group_grade };
    using Value = std::variant<int, std::string, double, GroupGrade>;
};

using Students = Catalog<StudentSchema>;
using StudentField = StudentSchema::Field;
using StudentQuery = BasicSearchQuery<StudentSchema>;
using StudentIndex = IIndex<StudentSchema>;

static_assert(std::is_abstract_v<StudentIndex> && std::has_virtual_destructor_v<StudentIndex>);
static_assert(std::movable<Students> && !std::copyable<Students>);
static_assert(!CatalogKey<float, StudentSchema::Value>);
static_assert(std::same_as<decltype(std::declval<Students&>().records()), const DynamicArray<Student>&>);

template <typename GetKey>
concept GroupExtractor = requires(Students& students, GetKey get_key) {
    students.register_field<int>(StudentField::group, get_key);
};
static_assert(GroupExtractor<decltype(&Student::group)>);
static_assert(!GroupExtractor<decltype(&Student::surname)>);
static_assert(!GroupExtractor<int (*)(int)>);

DynamicArray<Student> student_records() {
    return {{1, "Ли", 2, 4.5}, {2, "Ким", 1, 3.0}, {3, "Ли", 2, 4.5}, {4, "Юн", 2, 5.0}};
}

void expect_students(const Students& students, const StudentQuery& query, Positions expected) {
    for (const auto algorithm : {SearchAlgorithm::linear, SearchAlgorithm::tree, SearchAlgorithm::binary}) {
        const auto result = students.search(query, algorithm, {SplitMode::custom, 3, 7});
        ASSERT_TRUE(result) << result.error().message;
        ASSERT_EQ(result->positions.size(), expected.size());
        EXPECT_TRUE(same_positions(*result, {expected}));
    }
}

TEST(GenericCatalog, StudentFieldsAndCompositeQueries) {
    Students students;
    ASSERT_TRUE(students.register_field<int>(StudentField::group, &Student::group));
    ASSERT_TRUE(students.register_field<double>(StudentField::average_grade, &Student::average_grade));
    ASSERT_TRUE(students.register_field<std::string>(StudentField::surname, &Student::surname));
    ASSERT_TRUE(students.register_field<GroupGrade>(StudentField::group_grade, [](const Student& s) {
        return GroupGrade{s.group, s.average_grade};
    }));
    students.replace_records(student_records());
    students.rebuild_indexes();
    expect_students(students, StudentQuery::exact(StudentField::group, 2), {0, 2, 3});
    expect_students(students, StudentQuery::range(StudentField::average_grade, 3.0, 4.5), {0, 1, 2});
    expect_students(students, StudentQuery::exact(StudentField::surname, "Ли"), {0, 2});
    expect_students(students, StudentQuery::exact(StudentField::group_grade, GroupGrade{2, 4.5}), {0, 2});
    expect_students(students, StudentQuery::range(StudentField::group_grade, GroupGrade{2, 4.5}, GroupGrade{2, 5}), {0, 2, 3});
    expect_students(students, StudentQuery::exact(StudentField::group, 10), {});
}

TEST(GenericCatalog, HeterogeneousOwnershipAndVirtualOperations) {
    DynamicArray<std::unique_ptr<StudentIndex>> indexes(1);
    indexes.push_back(std::make_unique<TreeCatalogIndex<StudentSchema, int>>(
        IndexField<StudentSchema, int>{StudentField::group, &Student::group}));
    const auto* first = indexes[0].get();
    indexes.push_back(std::make_unique<SortedCatalogIndex<StudentSchema, std::string>>(
        IndexField<StudentSchema, std::string>{StudentField::surname, &Student::surname}));
    indexes.reserve(12);
    EXPECT_EQ(indexes[0].get(), first);
    EXPECT_EQ(first->field(), StudentField::group);
    EXPECT_EQ(first->kind(), IndexKind::tree);
    EXPECT_EQ(first->key_type(), typeid(int));
    EXPECT_EQ(indexes[1]->field(), StudentField::surname);
    EXPECT_EQ(indexes[1]->kind(), IndexKind::sorted);
    EXPECT_EQ(indexes[1]->key_type(), typeid(std::string));
    const auto records = student_records();
    for (auto& index : indexes) {
        index->build(records);
        EXPECT_EQ(index->entries().size(), 4u);
        EXPECT_FALSE(index->search(StudentQuery::exact(index->field(), 4.5)));
        EXPECT_FALSE(index->search(StudentQuery::exact(StudentField::id, 1)));
    }
    EXPECT_EQ(first->statistics().unique_keys, 2u);
    EXPECT_EQ(first->statistics().tree_height, 1u);
    EXPECT_EQ(indexes[1]->statistics().unique_keys, 3u);
    EXPECT_FALSE(indexes[1]->statistics().tree_height);
    const auto query = StudentQuery::exact(StudentField::surname, "Ли");
    EXPECT_FALSE(indexes[1]->search(query, {SplitMode::custom, 0, 3}));
    EXPECT_TRUE(same_positions(indexes[1]->search(query).value(), {{0, 2}}));
    for (auto& index : indexes) {
        index->clear();
        EXPECT_TRUE(index->entries().empty());
        EXPECT_EQ(index->statistics().unique_keys, 0u);
    }
}

TEST(GenericCatalog, CustomOrderEquivalenceBoundsAndSnapshots) {
    Students students;
    ASSERT_TRUE(students.register_field<int>(StudentField::group, &Student::group, std::greater<int>{}));
    ASSERT_TRUE(students.register_field<double>(StudentField::average_grade, &Student::average_grade,
        [](double a, double b) { return static_cast<int>(a) < static_cast<int>(b); }));
    students.replace_records(student_records());
    students.rebuild_indexes();
    expect_students(students, StudentQuery::range(StudentField::group, 2, 1), {0, 1, 2, 3});
    expect_students(students, StudentQuery::exact(StudentField::average_grade, 4.1), {0, 2});
    const auto reversed = StudentQuery::range(StudentField::group, 1, 2);
    for (auto algorithm : {SearchAlgorithm::linear, SearchAlgorithm::tree, SearchAlgorithm::binary})
        EXPECT_EQ(students.search(reversed, algorithm).error().code, CatalogErrors::invalid_range.code);
    const auto tree = students.index_entries(StudentField::group, IndexKind::tree).value();
    const auto sorted = students.index_entries(StudentField::group, IndexKind::sorted).value();
    EXPECT_EQ(students.index_statistics(StudentField::group)->unique_keys, 2u);
    EXPECT_FALSE(students.index_statistics(StudentField::group, IndexKind::sorted)->tree_height);
    students.clear();
    ASSERT_EQ(tree.size(), 4u);
    ASSERT_EQ(sorted.size(), 4u);
    const Positions order{0, 2, 3, 1};
    for (std::size_t i = 0; i < order.size(); ++i) {
        EXPECT_EQ(tree[i].position, order[i]);
        EXPECT_EQ(sorted[i].position, order[i]);
        EXPECT_EQ(tree[i].group_size, i < 3 ? 3u : 1u);
        EXPECT_EQ(sorted[i].group_size, 1u);
        EXPECT_EQ(std::get<int>(sorted[i].key), i < 3 ? 2 : 1);
    }
}

TEST(GenericCatalog, RegistrationAndQueryErrors) {
    Students students;
    const auto field = StudentField::group;
    EXPECT_FALSE(students.register_field<int>(field, {}));
    EXPECT_FALSE(students.register_field<int>(field, &Student::group, {}));
    ASSERT_TRUE(students.register_field<int>(field, &Student::group, std::less<int>{}, false));
    students.rebuild_indexes();
    EXPECT_EQ(students.register_field<double>(field, &Student::average_grade).error().code, CatalogErrors::duplicate_field.code);
    EXPECT_EQ(students.index_state(), IndexState::current);
    const StudentQuery invalid[] = {
        StudentQuery::exact(StudentField::id, 1), StudentQuery::exact(field, "2"),
        StudentQuery::range(field, 1, 2), StudentQuery::range(field, 1, 2.0),
        {field, SearchKind::range, 1, std::nullopt}, {field, SearchKind::exact, 1, 1},
        {field, static_cast<SearchKind>(42), 1, std::nullopt}
    };
    for (const auto& query : invalid)
        for (auto algorithm : {SearchAlgorithm::linear, SearchAlgorithm::tree, SearchAlgorithm::binary})
            EXPECT_EQ(students.search(query, algorithm).error().code, CatalogErrors::invalid_query.code);
    EXPECT_FALSE(students.index_statistics(StudentField::id));
    EXPECT_FALSE(students.index_entries(StudentField::id, IndexKind::sorted));
}

TEST(GenericCatalog, EmptyLateRegistrationAndMove) {
    Students students;
    ASSERT_TRUE(students.register_field<int>(StudentField::group, &Student::group));
    const auto query = StudentQuery::exact(StudentField::group, 2);
    students.add({1, "Ли", 2, 4.5});
    EXPECT_EQ(students.search(query, SearchAlgorithm::linear)->positions.size(), 1u);
    EXPECT_EQ(students.search(query, SearchAlgorithm::tree).error().code, CatalogErrors::indexes_not_built.code);
    students.clear();
    students.rebuild_indexes();
    expect_students(students, query, {});
    EXPECT_FALSE(students.index_statistics(StudentField::group)->tree_height);
    students.add({1, "Ли", 2, 4.5});
    EXPECT_EQ(students.index_state(), IndexState::stale);
    EXPECT_EQ(students.search(query, SearchAlgorithm::linear)->positions.size(), 1u);
    EXPECT_EQ(students.search(query, SearchAlgorithm::binary).error().code, CatalogErrors::indexes_stale.code);
    students.rebuild_indexes();
    ASSERT_TRUE(students.register_field<int>(StudentField::id, &Student::id));
    EXPECT_EQ(students.index_state(), IndexState::stale);
    EXPECT_FALSE(students.index_statistics(StudentField::group));
    EXPECT_EQ(students.search(StudentQuery::exact(StudentField::id, 1), SearchAlgorithm::linear)->positions.size(), 1u);
    students.rebuild_indexes();
    Students moved(std::move(students));
    EXPECT_EQ(students.index_state(), IndexState::not_built);
    EXPECT_EQ(students.size(), 0u);
    expect_students(moved, query, {0});
    students = std::move(moved);
    students.add({2, "Ким", 2, 3.0});
    students.rebuild_indexes();
    expect_students(students, query, {0, 1});
}

TEST(GenericCatalog, FailedRebuildKeepsCompleteSetAndTimes) {
    int remaining = -1;
    Students students;
    ASSERT_TRUE(students.register_field<int>(StudentField::group, [&](const Student& s) {
        if (remaining == 0) throw std::runtime_error("Extractor failed");
        if (remaining > 0) --remaining;
        return s.group;
    }));
    students.replace_records(student_records());
    const auto times = students.rebuild_indexes();
    remaining = static_cast<int>(students.size()); // Tree finished, sorted build fails.
    EXPECT_THROW(students.rebuild_indexes(), std::runtime_error);
    EXPECT_EQ(students.index_state(), IndexState::current);
    EXPECT_EQ(students.build_times().tree_ms, times.tree_ms);
    EXPECT_EQ(students.build_times().sorted_ms, times.sorted_ms);
    const auto query = StudentQuery::exact(StudentField::group, 2);
    for (auto algorithm : {SearchAlgorithm::tree, SearchAlgorithm::binary})
        EXPECT_TRUE(same_positions(students.search(query, algorithm).value(), {{0, 2, 3}}));
    students.add({5, "Хан", 2, 3.5});
    EXPECT_THROW(students.rebuild_indexes(), std::runtime_error);
    EXPECT_EQ(students.index_state(), IndexState::stale);
    EXPECT_FALSE(students.index_entries(StudentField::group, IndexKind::tree));
    remaining = -1;
    students.rebuild_indexes();
    expect_students(students, query, {0, 2, 3, 4});
}

struct NonDefaultKey {
    NonDefaultKey() = delete;
    explicit NonDefaultKey(int);
};

struct NonAssignableKey {
    NonAssignableKey& operator=(NonAssignableKey&&) = delete;
};

template <typename Keys>
struct NumericSchema {
    using Record = int;
    using Field = std::string;
    using Value = Keys;
};

template <typename Keys>
concept RegistersNumber = requires(Catalog<NumericSchema<Keys>>& catalog) {
    catalog.template register_field<int>("number", [](int number) { return number; });
};

using Numbers = NumericSchema<std::variant<int>>;
using NumberField = IndexField<Numbers, int>;
using NumberQuery = BasicSearchQuery<Numbers>;

template <typename Field>
concept BorrowsTemporary = requires(const Field& field) {
    field.bounds(NumberQuery::exact("number", 1));
};

static_assert(!std::is_copy_assignable_v<StudentIndex>);
static_assert(!std::is_move_assignable_v<StudentIndex>);
static_assert(!std::is_copy_constructible_v<TreeCatalogIndex<StudentSchema, int>>);
static_assert(!std::is_copy_assignable_v<SortedCatalogIndex<StudentSchema, int>>);
static_assert(std::same_as<decltype(std::declval<const IIndex<Numbers>&>().field()), const std::string&>);
static_assert(!BorrowsTemporary<NumberField>);
static_assert(RegistersNumber<std::variant<int>>);
static_assert(RegistersNumber<std::variant<int, NonDefaultKey>>);
static_assert(!RegistersNumber<std::variant<NonDefaultKey, int>>);
static_assert(!RegistersNumber<std::variant<int, NonAssignableKey>>);
static_assert(!RegistersNumber<std::variant<double>>);

struct PositiveSchema : Numbers {
    static std::optional<CatalogError> validate(const BasicSearchQuery<PositiveSchema>& query) {
        if (std::get<int>(query.low) < 0) return CatalogErrors::invalid_query;
        return std::nullopt;
    }
};

TEST(GenericCatalog, SchemaValidationAgreesWithAllSearches) {
    using Query = BasicSearchQuery<PositiveSchema>;
    Catalog<PositiveSchema> numbers;
    ASSERT_TRUE(numbers.register_field<int>("number", [](int value) { return value; }));
    numbers.add(3);
    const auto invalid = Query::exact("number", -3);
    const auto valid = Query::exact("number", 3);
    ASSERT_TRUE(invalid.validate());
    EXPECT_FALSE(valid.validate());
    EXPECT_EQ(numbers.search(invalid, SearchAlgorithm::tree).error().code, invalid.validate()->code);
    numbers.rebuild_indexes();
    for (auto algorithm : {SearchAlgorithm::linear, SearchAlgorithm::tree, SearchAlgorithm::binary}) {
        EXPECT_EQ(numbers.search(invalid, algorithm).error().code, invalid.validate()->code);
        EXPECT_EQ(numbers.search(valid, algorithm).value().positions.size(), 1u);
    }
    TreeCatalogIndex<PositiveSchema, int> tree({"number", [](int x) { return x; }});
    SortedCatalogIndex<PositiveSchema, int> sorted({"number", [](int x) { return x; }});
    EXPECT_FALSE(tree.search(invalid));
    EXPECT_FALSE(sorted.search(invalid));
}

TEST(GenericCatalog, FieldRulesRunOnceAndPrecedeAlgorithmErrors) {
    int checks = 0;
    Catalog<Numbers> numbers;
    ASSERT_TRUE(numbers.register_field<int>("x", [](int x) { return x; }, std::greater<int>{}, true,
        [&](int low, const int*) -> std::optional<CatalogError> {
            ++checks;
            if (low < 0) return CatalogErrors::invalid_query;
            return std::nullopt;
        }));
    const auto invalid = NumberQuery::exact("x", -1);
    const auto range = NumberQuery::range("x", 4, 1);
    const SplitPolicy bad_split{SplitMode::custom, 0, 1};
    EXPECT_EQ(numbers.search(invalid, SearchAlgorithm::binary, bad_split).error().code, CatalogErrors::invalid_query.code);
    EXPECT_EQ(numbers.search(range, SearchAlgorithm::binary, bad_split).error().code, CatalogErrors::invalid_split.code);
    EXPECT_EQ(numbers.search(range, SearchAlgorithm::tree).error().code, CatalogErrors::indexes_not_built.code);
    EXPECT_EQ(checks, 3);
    numbers.add(2);
    numbers.rebuild_indexes();
    for (auto algorithm : {SearchAlgorithm::linear, SearchAlgorithm::tree, SearchAlgorithm::binary}) {
        checks = 0;
        EXPECT_EQ(numbers.search(range, algorithm).value().positions.size(), 1u);
        EXPECT_EQ(checks, 1);
    }
}

struct ThrowingRecord {
    int key{};
    bool fail_on_move{};
    ThrowingRecord(int value = 0) : key(value) {}
    ThrowingRecord(ThrowingRecord&&) = default;
    ThrowingRecord& operator=(ThrowingRecord&& other) {
        if (other.fail_on_move || fail_on_move) throw std::runtime_error("Relocation failed");
        key = std::exchange(other.key, -1);
        return *this;
    }
};

struct ThrowingSchema : Numbers {
    using Record = ThrowingRecord;
};

TEST(GenericCatalog, PartialRelocationInvalidatesIndexes) {
    Catalog<ThrowingSchema> records;
    ASSERT_TRUE(records.register_field<int>("key", &ThrowingRecord::key));
    DynamicArray<ThrowingRecord> initial(2);
    initial.push_back({1});
    initial.push_back({2});
    initial[1].fail_on_move = true;
    records.replace_records(std::move(initial));
    records.rebuild_indexes();
    EXPECT_THROW(records.add({3}), std::runtime_error);
    ASSERT_EQ(records.records()[0].key, -1);
    EXPECT_EQ(records.index_state(), IndexState::stale);
    const auto query = BasicSearchQuery<ThrowingSchema>::exact("key", 1);
    EXPECT_TRUE(records.search(query, SearchAlgorithm::linear).value().positions.empty());
    for (auto algorithm : {SearchAlgorithm::tree, SearchAlgorithm::binary})
        EXPECT_EQ(records.search(query, algorithm).error().code, CatalogErrors::indexes_stale.code);
    EXPECT_FALSE(records.index_statistics("key"));
    EXPECT_FALSE(records.index_entries("key", IndexKind::sorted));
}

TEST(GenericCatalog, PartialClearInvalidatesIndexes) {
    Catalog<ThrowingSchema> records;
    ASSERT_TRUE(records.register_field<int>("key", &ThrowingRecord::key));
    DynamicArray<ThrowingRecord> initial(2);
    initial.push_back({1});
    initial.push_back({2});
    initial[0].fail_on_move = true;
    records.replace_records(std::move(initial));
    records.rebuild_indexes();
    EXPECT_THROW(records.clear(), std::runtime_error);
    EXPECT_EQ(records.size(), 1u);
    EXPECT_EQ(records.index_state(), IndexState::stale);
    EXPECT_FALSE(records.index_entries("key", IndexKind::tree));
    records.replace_records({});
    EXPECT_EQ(records.index_state(), IndexState::not_built);
    EXPECT_EQ(records.size(), 0u);
}

TEST(GenericCatalog, FieldLifetimeAcrossGrowthMoveAndRebuild) {
    std::weak_ptr<int> lifetime;
    std::weak_ptr<int> comparator;
    {
        Catalog<Numbers> numbers;
        auto token = std::make_shared<int>(0);
        auto calls = std::make_shared<int>(0);
        lifetime = token;
        comparator = calls;
        ASSERT_TRUE(numbers.register_field<int>("original", [token](int x) { return x + *token; },
            [calls](int a, int b) { ++*calls; return a < b; }));
        token.reset();
        calls.reset();
        numbers.add(7);
        numbers.rebuild_indexes();
        EXPECT_EQ(lifetime.use_count(), 1);
        for (int i = 0; i < 10; ++i)
            ASSERT_TRUE(numbers.register_field<int>(std::to_string(i), [](int x) { return x; }));
        Catalog<Numbers> moved(std::move(numbers));
        moved.rebuild_indexes();
        EXPECT_EQ(lifetime.use_count(), 1);
        ASSERT_EQ(comparator.use_count(), 1);
        for (auto algorithm : {SearchAlgorithm::linear, SearchAlgorithm::tree, SearchAlgorithm::binary}) {
            const auto before = *comparator.lock();
            const auto result = moved.search(NumberQuery::exact("original", 7), algorithm);
            ASSERT_TRUE(result);
            EXPECT_GT(*comparator.lock(), before);
            ASSERT_EQ(result->positions.size(), 1u);
            EXPECT_EQ(result->positions[0], 0u);
        }
    }
    EXPECT_TRUE(lifetime.expired());
    EXPECT_TRUE(comparator.expired());
}
