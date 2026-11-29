#include "zoom/server/protocol/Protocol.hpp"

#include <charconv>
#include <limits>

namespace Zoom {

    const std::vector<std::string>& supportedProtocols()
    {
        static const std::vector<std::string> protocols = {"1.0"};
        return protocols;
    }

    bool parseVersion(std::string_view text, int& major, int& minor)
    {
        const size_t dot = text.find('.');
        if (dot == std::string_view::npos || dot == 0 || dot + 1 >= text.size()) return false;
        const std::string_view first = text.substr(0, dot);
        const std::string_view second = text.substr(dot + 1);
        int a = 0;
        int b = 0;
        const auto ra = std::from_chars(first.data(), first.data() + first.size(), a);
        const auto rb = std::from_chars(second.data(), second.data() + second.size(), b);
        if (ra.ec != std::errc() || ra.ptr != first.data() + first.size() || rb.ec != std::errc() || rb.ptr != second.data() + second.size() || a < 0 || b < 0) return false;
        major = a;
        minor = b;
        return true;
    }

    const char* roleName(Role role) noexcept
    {
        return role == Role::Controller ? "controller" : "observer";
    }

    bool roleFromName(std::string_view name, Role& role) noexcept
    {
        if (name == "controller") role = Role::Controller;
        else if (name == "observer") role = Role::Observer;
        else return false;
        return true;
    }

    const char* errorName(ErrorCode code) noexcept
    {
        switch (code) {
            case ErrorCode::ParseError: return "parse_error";
            case ErrorCode::InvalidRequest: return "invalid_request";
            case ErrorCode::MethodNotFound: return "method_not_found";
            case ErrorCode::BadParams: return "bad_params";
            case ErrorCode::Busy: return "busy";
            case ErrorCode::Forbidden: return "forbidden";
            case ErrorCode::Version: return "version";
            case ErrorCode::NotPaused: return "not_paused";
            case ErrorCode::BadEntity: return "bad_entity";
            case ErrorCode::Unsupported: return "unsupported";
            case ErrorCode::TooLarge: return "too_large";
            case ErrorCode::Timeout: return "timeout";
            case ErrorCode::Cancelled: return "cancelled";
            case ErrorCode::Internal: return "internal";
            case ErrorCode::AssertionFailed: return "assertion_failed";
        }
        return "internal";
    }

    const std::vector<ErrorCode>& allErrorCodes()
    {
        static const std::vector<ErrorCode> codes = {ErrorCode::ParseError, ErrorCode::InvalidRequest, ErrorCode::MethodNotFound, ErrorCode::BadParams, ErrorCode::Busy,       ErrorCode::Forbidden,
                                                     ErrorCode::Version,    ErrorCode::NotPaused,      ErrorCode::BadEntity,      ErrorCode::Unsupported, ErrorCode::TooLarge, ErrorCode::Timeout,
                                                     ErrorCode::Cancelled,  ErrorCode::Internal,   ErrorCode::AssertionFailed};
        return codes;
    }

    std::string int64Text(int64_t value)
    {
        return std::to_string(value);
    }

    std::string uint64Text(uint64_t value)
    {
        return std::to_string(value);
    }

    bool parseUint64Text(std::string_view text, uint64_t& value) noexcept
    {
        if (text.empty()) return false;
        uint64_t parsed = 0;
        const auto result = std::from_chars(text.data(), text.data() + text.size(), parsed);
        if (result.ec != std::errc() || result.ptr != text.data() + text.size()) return false;
        value = parsed;
        return true;
    }

} // Zoom
