#pragma once

#include <Windows.h>
#include <cstring>

namespace vcp::compat {

// Test modules must explicitly detach before unloading; never unload implicitly.
class Win32Module {
public:
    Win32Module() = default;
    Win32Module(const Win32Module&) = delete;
    Win32Module& operator=(const Win32Module&) = delete;

    bool load(const wchar_t* path) {
        if (module_) return false;
        module_ = LoadLibraryExW(path, nullptr,
                                 LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        return module_ != nullptr;
    }

    HMODULE handle() const noexcept { return module_; }

    template<class Function>
    Function exported(const char* name) const noexcept {
        const auto address = GetProcAddress(module_, name);
        Function function{};
        static_assert(sizeof(function) == sizeof(address));
        std::memcpy(&function, &address, sizeof(function));
        return function;
    }

    bool unload() {
        const auto before = module_;
        if (!before || !FreeLibrary(before)) return false;
        module_ = nullptr;
        MEMORY_BASIC_INFORMATION mapping{};
        return VirtualQuery(before, &mapping, sizeof(mapping)) != 0 &&
               !(mapping.AllocationBase == before && mapping.Type == MEM_IMAGE);
    }

private:
    HMODULE module_{};
};

} // namespace vcp::compat
