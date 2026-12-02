#include "vcp/host_executable.hpp"

#include <Windows.h>

#include <cstddef>
#include <limits>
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

class View final {
public:
    explicit View(const void* value) noexcept : value_(value) {}
    ~View() {
        if (value_ != nullptr) {
            UnmapViewOfFile(value_);
        }
    }

    View(const View&) = delete;
    View& operator=(const View&) = delete;

    const void* get() const noexcept {
        return value_;
    }

private:
    const void* value_;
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

    Handle file(CreateFileW(path, GENERIC_READ,
                            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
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

    Handle mapping(CreateFileMappingW(file.get(), nullptr, PAGE_READONLY, 0, 0,
                                      nullptr));
    if (mapping.get() == nullptr) {
        return failure(HostReadError::MappingFailed);
    }
    View view(MapViewOfFile(mapping.get(), FILE_MAP_READ, 0, 0, 0));
    if (view.get() == nullptr) {
        return failure(HostReadError::MappingFailed);
    }

    const auto image_size = static_cast<std::size_t>(file_size.QuadPart);
    auto result = inspectPe32(std::string_view(
        static_cast<const char*>(view.get()), image_size));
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
