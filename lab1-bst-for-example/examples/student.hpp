#pragma once

#include <tree_lab/value_codec.hpp>

#include <string>
#include <utility>

struct StudentError {
    int code;
    std::string_view message;
};

struct StudentErrors {
    static constexpr StudentError invalid_id{1, "Student id must be positive"};
    static constexpr StudentError empty_name{2, "Student name cannot be empty"};
    static constexpr StudentError empty_birth_date{3, "Student birth date cannot be empty"};
};

class Student {
private:
    friend struct ValueCodec<Student>;

    int id_{0};
    std::string name_;
    std::string birth_date_;

    Student(int id, std::string name, std::string birth_date)
        : id_(id), name_(std::move(name)), birth_date_(std::move(birth_date)) {}

    static std::optional<StudentError> validate(int id, std::string_view name, std::string_view birth_date) {
        if (id <= 0) return StudentErrors::invalid_id;
        if (name.empty()) return StudentErrors::empty_name;
        if (birth_date.empty()) return StudentErrors::empty_birth_date;
        return std::nullopt;
    }

public:
    Student() = default; // Empty state for containers that need default-initialized slots

    [[nodiscard]] static std::expected<Student, StudentError>
    create(int id, std::string name, std::string birth_date) {
        if (auto error = validate(id, name, birth_date)) return std::unexpected(*error);
        return Student(id, std::move(name), std::move(birth_date));
    }

    int id() const noexcept { return id_; }
    const std::string& name() const noexcept { return name_; }
    const std::string& birth_date() const noexcept { return birth_date_; }

    friend bool operator<(const Student& left, const Student& right) {
        return left.id_ < right.id_;
    }
    friend bool operator==(const Student&, const Student&) = default;
};

// Key ordering is by id; the codec preserves every field, including spaces/quotes
template <>
struct ValueCodec<Student> {
    static SerializationResult<std::string> encode(const Student& student) {
        if (Student::validate(student.id(), student.name(), student.birth_date())) {
            return std::unexpected(SerializationErrors::invalid_value);
        }
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out << student.id() << ' ' << std::quoted(student.name()) << ' '
            << std::quoted(student.birth_date());
        if (!out) return std::unexpected(SerializationErrors::cannot_encode_value);
        return out.str();
    }

    static SerializationResult<Student> decode(const std::string& text) {
        std::istringstream in(text);
        in.imbue(std::locale::classic());
        int id = 0;
        if (!(in >> id)) return std::unexpected(SerializationErrors::invalid_value);
        if (auto end = require_token_end(in); !end) return std::unexpected(end.error());

        auto name = read_value<std::string>(in);
        if (!name) return std::unexpected(name.error());
        if (!*name) return std::unexpected(SerializationErrors::missing_field);

        auto birth_date = read_value<std::string>(in);
        if (!birth_date) return std::unexpected(birth_date.error());
        if (!*birth_date) return std::unexpected(SerializationErrors::missing_field);

        if (auto end = require_text_end(in); !end) return std::unexpected(end.error());
        auto student = Student::create(id, std::move(**name), std::move(**birth_date));
        if (!student) return std::unexpected(SerializationErrors::invalid_value);
        return std::move(*student);
    }
};
