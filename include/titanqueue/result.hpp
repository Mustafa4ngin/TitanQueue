#pragma once
#include "common.hpp"
#include <variant>
#include <string>
#include <functional>
#include <type_traits>

namespace titanqueue {

template <typename T>
class Result {
public:
    static Result ok(T value) {
        Result r;
        r.data_ = std::move(value);
        return r;
    }

    static Result err(std::string msg) {
        Result r;
        r.data_ = Error{std::move(msg)};
        return r;
    }

    bool is_ok() const { return std::holds_alternative<T>(data_); }
    bool is_err() const { return std::holds_alternative<Error>(data_); }

    const T& value() const {
        if (is_err()) throw TitanError("Result::value() called on error: " + error_msg());
        return std::get<T>(data_);
    }

    T& value() {
        if (is_err()) throw TitanError("Result::value() called on error: " + error_msg());
        return std::get<T>(data_);
    }

    T value_or(T fallback) const {
        return is_ok() ? std::get<T>(data_) : std::move(fallback);
    }

    const std::string& error_msg() const {
        if (is_ok()) throw TitanError("Result::error_msg() called on ok value");
        return std::get<Error>(data_).message;
    }

    template <typename F>
    auto map(F&& f) const -> Result<decltype(f(std::declval<T>()))> {
        using U = decltype(f(std::declval<T>()));
        if (is_err()) return Result<U>::err(error_msg());
        return Result<U>::ok(f(value()));
    }

    template <typename F>
    auto and_then(F&& f) const -> decltype(f(std::declval<T>())) {
        using RetType = decltype(f(std::declval<T>()));
        if (is_err()) return RetType::err(error_msg());
        return f(value());
    }

    template <typename F>
    Result or_else(F&& f) const {
        if (is_ok()) return *this;
        return f(error_msg());
    }

    explicit operator bool() const { return is_ok(); }

    template <typename F>
    Result map_err(F&& f) const {
        if (is_ok()) return *this;
        return Result::err(f(error_msg()));
    }

private:
    struct Error { std::string message; };
    std::variant<T, Error> data_;
};

template <>
class Result<void> {
public:
    static Result ok() {
        Result r;
        r.ok_ = true;
        return r;
    }

    static Result err(std::string msg) {
        Result r;
        r.ok_ = false;
        r.msg_ = std::move(msg);
        return r;
    }

    bool is_ok() const { return ok_; }
    bool is_err() const { return !ok_; }

    void value() const {
        if (is_err()) throw TitanError("Result<void>::value() on error: " + msg_);
    }

    const std::string& error_msg() const {
        if (is_ok()) throw TitanError("Result<void>::error_msg() on ok");
        return msg_;
    }

    template <typename F>
    Result or_else(F&& f) const {
        if (is_ok()) return *this;
        return f(msg_);
    }

private:
    bool ok_ = false;
    std::string msg_;
};

} // namespace titanqueue
