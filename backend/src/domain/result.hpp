// result.hpp - Result<T>: either a value of type T or an Error.
//
// Why our own type instead of std::expected (C++23)?  The project targets C++20
// on MSVC, GCC and Clang, and we don't want to depend on C++23 library support.
// The API follows std::expected closely so migrating later is mechanical.
//
//   Result<int> parse_level(std::string_view s) {
//       if (s == "beginner") return 1;                        // success
//       return Error{ErrorCode::InvalidArgument, "unknown level"};  // failure
//   }
//
//   auto r = parse_level(input);
//   if (!r) { log(r.error().message); return r.error(); }
//   use(*r);
#pragma once

#include <optional>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <variant>

#include "domain/error.hpp"

namespace podclass {

// Thrown only when code reads value() from a failed Result: a programming bug.
class BadResultAccess : public std::logic_error {
public:
    explicit BadResultAccess(const Error& e)
        : std::logic_error("value() called on a failed Result: " + e.message) {}
};

template <typename T>
class [[nodiscard]] Result {
    static_assert(!std::is_same_v<std::remove_cvref_t<T>, Error>,
                  "Result<Error> is ambiguous; use Result<void> or a wrapper type");
    static_assert(!std::is_reference_v<T>, "Result<T&> is not supported");

public:
    using value_type = T;

    // Implicit on purpose, so functions can simply `return value;` or `return Error{...};`.
    Result(T value) : data_(std::in_place_index<0>, std::move(value)) {}      // NOLINT
    Result(Error error) : data_(std::in_place_index<1>, std::move(error)) {}  // NOLINT

    [[nodiscard]] bool has_value() const noexcept { return data_.index() == 0; }
    explicit operator bool() const noexcept { return has_value(); }

    // Checked access: throws BadResultAccess if this Result holds an Error.
    [[nodiscard]] T& value() & {
        check();
        return std::get<0>(data_);
    }
    [[nodiscard]] const T& value() const& {
        check();
        return std::get<0>(data_);
    }
    [[nodiscard]] T&& value() && {
        check();
        return std::get<0>(std::move(data_));
    }

    // Unchecked access, like std::optional: only use after testing has_value().
    [[nodiscard]] T& operator*() & noexcept { return *std::get_if<0>(&data_); }
    [[nodiscard]] const T& operator*() const& noexcept { return *std::get_if<0>(&data_); }
    [[nodiscard]] T&& operator*() && noexcept { return std::move(*std::get_if<0>(&data_)); }
    [[nodiscard]] T* operator->() noexcept { return std::get_if<0>(&data_); }
    [[nodiscard]] const T* operator->() const noexcept { return std::get_if<0>(&data_); }

    // Precondition: !has_value().
    [[nodiscard]] const Error& error() const& noexcept { return *std::get_if<1>(&data_); }
    [[nodiscard]] Error&& error() && noexcept { return std::move(*std::get_if<1>(&data_)); }

    template <typename U>
    [[nodiscard]] T value_or(U&& fallback) const& {
        return has_value() ? std::get<0>(data_) : static_cast<T>(std::forward<U>(fallback));
    }
    template <typename U>
    [[nodiscard]] T value_or(U&& fallback) && {
        return has_value() ? std::get<0>(std::move(data_))
                           : static_cast<T>(std::forward<U>(fallback));
    }

    // map: transform the value if present; errors pass through unchanged.
    //   Result<int> -> map(int -> std::string) -> Result<std::string>
    template <typename F>
    [[nodiscard]] auto map(F&& f) const& -> Result<std::invoke_result_t<F, const T&>> {
        if (has_value()) {
            return std::forward<F>(f)(std::get<0>(data_));
        }
        return error();
    }

    // and_then: chain another step that can itself fail.
    //   Result<std::string> -> and_then(std::string -> Result<Lesson>) -> Result<Lesson>
    template <typename F>
    [[nodiscard]] auto and_then(F&& f) const& -> std::invoke_result_t<F, const T&> {
        if (has_value()) {
            return std::forward<F>(f)(std::get<0>(data_));
        }
        return error();
    }
    template <typename F>
    [[nodiscard]] auto and_then(F&& f) && -> std::invoke_result_t<F, T&&> {
        if (has_value()) {
            return std::forward<F>(f)(std::get<0>(std::move(data_)));
        }
        return std::move(*this).error();
    }

private:
    void check() const {
        if (!has_value()) {
            throw BadResultAccess(*std::get_if<1>(&data_));
        }
    }

    std::variant<T, Error> data_;
};

// Result<void>: success carries no value, only "it worked" or an Error.
template <>
class [[nodiscard]] Result<void> {
public:
    using value_type = void;

    Result() = default;                                // success
    Result(Error error) : error_(std::move(error)) {}  // NOLINT  // failure

    [[nodiscard]] bool has_value() const noexcept { return !error_.has_value(); }
    explicit operator bool() const noexcept { return has_value(); }

    void value() const {
        if (error_) {
            throw BadResultAccess(*error_);
        }
    }

    // Precondition: !has_value().
    [[nodiscard]] const Error& error() const& noexcept { return *error_; }

private:
    std::optional<Error> error_;
};

// Readable spelling for "success, nothing to return".
[[nodiscard]] inline Result<void> ok() {
    return {};
}

}  // namespace podclass
