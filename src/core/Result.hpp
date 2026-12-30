#pragma once

#include <QString>
#include <functional>
#include <optional>
#include <type_traits>
#include <variant>

namespace cove {

struct Error {
    QString message;
    int code = 0;
    QString details;

    Error() = default;
    explicit Error(QString msg, int c = 0, QString det = {})
        : message(std::move(msg)), code(c), details(std::move(det)) {}

    [[nodiscard]] bool isEmpty() const { return message.isEmpty(); }

    [[nodiscard]] QString toString() const {
        if (code != 0) {
            return QStringLiteral("[%1] %2").arg(code).arg(message);
        }
        return message;
    }
};

template<typename T>
class Result;

template<>
class Result<void>;

template<typename T>
class Result {
public:
    Result(T value) : data_(std::move(value)) {}
    Result(Error error) : data_(std::move(error)) {}

    [[nodiscard]] bool isOk() const { return std::holds_alternative<T>(data_); }
    [[nodiscard]] bool isError() const { return std::holds_alternative<Error>(data_); }

    [[nodiscard]] explicit operator bool() const { return isOk(); }

    [[nodiscard]] const T& value() const& {
        return std::get<T>(data_);
    }

    [[nodiscard]] T& value() & {
        return std::get<T>(data_);
    }

    [[nodiscard]] T&& value() && {
        return std::get<T>(std::move(data_));
    }

    [[nodiscard]] const Error& error() const& {
        return std::get<Error>(data_);
    }

    [[nodiscard]] T valueOr(T defaultValue) const {
        if (isOk()) {
            return std::get<T>(data_);
        }
        return defaultValue;
    }

    template<typename F>
    auto map(F&& func) const -> Result<std::invoke_result_t<F, const T&>> {
        using U = std::invoke_result_t<F, const T&>;
        if (isOk()) {
            if constexpr (std::is_void_v<U>) {
                std::invoke(std::forward<F>(func), std::get<T>(data_));
                return Result<U>();
            } else {
                return Result<U>(std::invoke(std::forward<F>(func), std::get<T>(data_)));
            }
        }
        return Result<U>(std::get<Error>(data_));
    }

    template<typename F>
    auto andThen(F&& func) const -> std::invoke_result_t<F, const T&> {
        using ResultType = std::invoke_result_t<F, const T&>;
        if (isOk()) {
            return std::invoke(std::forward<F>(func), std::get<T>(data_));
        }
        return ResultType(std::get<Error>(data_));
    }

    template<typename F>
    Result<T> orElse(F&& func) const {
        if (isError()) {
            return std::invoke(std::forward<F>(func), std::get<Error>(data_));
        }
        return *this;
    }

    template<typename F>
    const Result<T>& onError(F&& func) const {
        if (isError()) {
            std::invoke(std::forward<F>(func), std::get<Error>(data_));
        }
        return *this;
    }

    template<typename F>
    const Result<T>& onSuccess(F&& func) const {
        if (isOk()) {
            std::invoke(std::forward<F>(func), std::get<T>(data_));
        }
        return *this;
    }

private:
    std::variant<T, Error> data_;
};

template<>
class Result<void> {
public:
    Result() : error_(std::nullopt) {}
    Result(Error error) : error_(std::move(error)) {}

    [[nodiscard]] static Result<void> ok() { return Result<void>(); }

    [[nodiscard]] bool isOk() const { return !error_.has_value(); }
    [[nodiscard]] bool isError() const { return error_.has_value(); }

    [[nodiscard]] explicit operator bool() const { return isOk(); }

    [[nodiscard]] const Error& error() const& {
        return error_.value();
    }

    template<typename F>
    auto andThen(F&& func) const -> std::invoke_result_t<F> {
        using ResultType = std::invoke_result_t<F>;
        if (isOk()) {
            return std::invoke(std::forward<F>(func));
        }
        return ResultType(error_.value());
    }

    template<typename F>
    Result<void> orElse(F&& func) const {
        if (isError()) {
            return std::invoke(std::forward<F>(func), error_.value());
        }
        return *this;
    }

    template<typename F>
    const Result<void>& onError(F&& func) const {
        if (isError()) {
            std::invoke(std::forward<F>(func), error_.value());
        }
        return *this;
    }

    template<typename F>
    const Result<void>& onSuccess(F&& func) const {
        if (isOk()) {
            std::invoke(std::forward<F>(func));
        }
        return *this;
    }

private:
    std::optional<Error> error_;
};

template<typename T>
using ResultT = Result<T>;

[[nodiscard]] inline Result<void> Ok() {
    return Result<void>::ok();
}

template<typename T>
[[nodiscard]] Result<T> Ok(T value) {
    return Result<T>(std::move(value));
}

[[nodiscard]] inline Error Err(QString message, int code = 0, QString details = {}) {
    return Error(std::move(message), code, std::move(details));
}

} // namespace cove
