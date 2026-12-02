#include "vcp/host_executable.hpp"

#include <atomic>

namespace vcp {

HostInspection inspectHostExecutable() noexcept {
    static std::atomic<bool> attempted{false};
    HostInspection result;
    // An erroneous retry would change the terminal status to UnrecognizedBuild.
    const bool retry = attempted.exchange(true);
    result.error = retry ? HostReadError::None : HostReadError::FileReadFailed;
    return result;
}

} // namespace vcp
