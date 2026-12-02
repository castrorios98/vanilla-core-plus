#include "vcp/host_executable.hpp"
#include "host_file_reader.hpp"

#include <Windows.h>

#include <cstddef>
#include <memory>
#include <new>

namespace vcp {
namespace {

constexpr DWORD kMaximumPathCharacters = 1024;

class Handle final {
public:
    explicit Handle(HANDLE value) noexcept : value_(value) {}
    ~Handle() {
        if (value_ != INVALID_HANDLE_VALUE && value_ != nullptr) {
            CloseHandle(value_);
        }
    }

    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;

    HANDLE get() const noexcept {
        return value_;
    }

private:
    HANDLE value_;
};

class Win32Reader final {
public:
    explicit Win32Reader(HANDLE file) noexcept : file_(file) {}

    bool size(std::uint64_t& bytes) const noexcept {
        LARGE_INTEGER value{};
        if (!GetFileSizeEx(file_, &value) || value.QuadPart < 0) {
            return false;
        }
        bytes = static_cast<std::uint64_t>(value.QuadPart);
        return true;
    }

    std::unique_ptr<char[]> allocate(std::size_t bytes) const noexcept {
        return std::unique_ptr<char[]>(new (std::nothrow) char[bytes]);
    }

    bool read(char* buffer, std::uint32_t requested,
              std::uint32_t& received) const noexcept {
        DWORD count = 0;
        const auto ok = ReadFile(file_, buffer, requested, &count, nullptr);
        received = count;
        return ok != FALSE;
    }

private:
    HANDLE file_;
};

} // namespace

HostInspection inspectHostExecutable() noexcept {
    wchar_t path[kMaximumPathCharacters]{};
    const auto path_length =
        GetModuleFileNameW(nullptr, path, kMaximumPathCharacters);
    if (path_length == 0 || path_length >= kMaximumPathCharacters) {
        return detail::hostReadFailure(HostReadError::PathUnavailable);
    }

    return inspectExecutableFile(path);
}

HostInspection inspectExecutableFile(const wchar_t* path) noexcept {
    if (path == nullptr || *path == L'\0') {
        return detail::hostReadFailure(HostReadError::PathUnavailable);
    }
    Handle file(CreateFileW(path, GENERIC_READ,
                            FILE_SHARE_READ,
                            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (file.get() == INVALID_HANDLE_VALUE) {
        return detail::hostReadFailure(HostReadError::FileOpenFailed);
    }

    // Use owned memory so ordinary disk I/O faults are returned by ReadFile.
    Win32Reader reader(file.get());
    return detail::readExecutable(reader);
}

} // namespace vcp
