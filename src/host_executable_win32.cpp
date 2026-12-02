#include "vcp/host_executable.hpp"

#include <Windows.h>

#include <cstddef>
#include <limits>
#include <memory>
#include <new>
#include <string_view>

namespace vcp {
namespace {

constexpr std::size_t kMaximumExecutableBytes = 32U * 1024U * 1024U;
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

HostInspection failure(HostReadError error) noexcept {
    HostInspection result;
    result.error = error;
    return result;
}

} // namespace

HostInspection inspectHostExecutable() noexcept {
    wchar_t path[kMaximumPathCharacters]{};
    const auto path_length =
        GetModuleFileNameW(nullptr, path, kMaximumPathCharacters);
    if (path_length == 0 || path_length >= kMaximumPathCharacters) {
        return failure(HostReadError::PathUnavailable);
    }

    return inspectExecutableFile(path);
}

HostInspection inspectExecutableFile(const wchar_t* path) noexcept {
    if (path == nullptr || *path == L'\0') {
        return failure(HostReadError::PathUnavailable);
    }
    Handle file(CreateFileW(path, GENERIC_READ,
                            FILE_SHARE_READ,
                            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (file.get() == INVALID_HANDLE_VALUE) {
        return failure(HostReadError::FileOpenFailed);
    }

    LARGE_INTEGER file_size{};
    if (!GetFileSizeEx(file.get(), &file_size) || file_size.QuadPart <= 0 ||
        static_cast<unsigned long long>(file_size.QuadPart) >
            static_cast<unsigned long long>(kMaximumExecutableBytes) ||
        static_cast<unsigned long long>(file_size.QuadPart) >
            static_cast<unsigned long long>(
                (std::numeric_limits<std::size_t>::max)())) {
        return failure(HostReadError::InvalidFileSize);
    }

    // Read into owned bounded memory so ordinary disk I/O failures are
    // returned by ReadFile rather than faulting while touching a mapped page.
    const auto image_size = static_cast<std::size_t>(file_size.QuadPart);
    std::unique_ptr<char[]> bytes(new (std::nothrow) char[image_size]);
    if (!bytes) return failure(HostReadError::AllocationFailed);
    std::size_t offset = 0;
    while (offset < image_size) {
        const auto remaining = image_size - offset;
        const DWORD requested = static_cast<DWORD>(remaining > 65536U ? 65536U : remaining);
        DWORD received = 0;
        if (!ReadFile(file.get(), bytes.get() + offset, requested, &received, nullptr) ||
            received == 0 || received > requested) {
            return failure(HostReadError::FileReadFailed);
        }
        offset += received;
    }
    char extra{};
    DWORD received = 0;
    LARGE_INTEGER final_size{};
    if (!ReadFile(file.get(), &extra, 1, &received, nullptr) || received != 0 ||
        !GetFileSizeEx(file.get(), &final_size) || final_size.QuadPart != file_size.QuadPart) {
        return failure(HostReadError::FileReadFailed);
    }
    auto result = inspectPe32(std::string_view(bytes.get(), image_size));
    if (!result) {
        HostInspection invalid;
        invalid.error = HostReadError::InvalidPeImage;
        invalid.pe = result;
        return invalid;
    }

    HostInspection success;
    success.error = HostReadError::None;
    success.pe = result;
    return success;
}

} // namespace vcp
