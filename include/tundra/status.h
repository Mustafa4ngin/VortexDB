#pragma once
#include <string>
#include <stdexcept>

namespace tundra {

enum class StatusCode : uint8_t {
    OK = 0,
    NOT_FOUND,
    INVALID_ARGUMENT,
    IO_ERROR,
    CORRUPTION,
    NOT_SUPPORTED,
    OUT_OF_MEMORY,
    INTERNAL_ERROR,
};

class Status {
public:
    Status() : code_(StatusCode::OK) {}
    Status(StatusCode code, const std::string& msg = "")
        : code_(code), message_(msg) {}

    static Status ok() { return Status(); }
    static Status not_found(const std::string& msg = "") {
        return Status(StatusCode::NOT_FOUND, msg);
    }
    static Status invalid_arg(const std::string& msg = "") {
        return Status(StatusCode::INVALID_ARGUMENT, msg);
    }
    static Status io_error(const std::string& msg = "") {
        return Status(StatusCode::IO_ERROR, msg);
    }
    static Status corruption(const std::string& msg = "") {
        return Status(StatusCode::CORRUPTION, msg);
    }
    static Status not_supported(const std::string& msg = "") {
        return Status(StatusCode::NOT_SUPPORTED, msg);
    }
    static Status oom(const std::string& msg = "") {
        return Status(StatusCode::OUT_OF_MEMORY, msg);
    }
    static Status internal(const std::string& msg = "") {
        return Status(StatusCode::INTERNAL_ERROR, msg);
    }

    bool ok_status() const { return code_ == StatusCode::OK; }
    bool is_not_found() const { return code_ == StatusCode::NOT_FOUND; }
    StatusCode code() const { return code_; }
    const std::string& message() const { return message_; }

    std::string to_string() const {
        static const char* names[] = {
            "OK", "NOT_FOUND", "INVALID_ARGUMENT", "IO_ERROR",
            "CORRUPTION", "NOT_SUPPORTED", "OUT_OF_MEMORY", "INTERNAL_ERROR",
        };
        int idx = static_cast<int>(code_);
        std::string s = (idx < 8) ? names[idx] : "UNKNOWN";
        if (!message_.empty()) s += ": " + message_;
        return s;
    }

private:
    StatusCode code_;
    std::string message_;
};

} // namespace tundra
