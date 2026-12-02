#include "vcp/host_executable.hpp"
#include "host_file_reader.hpp"

#include <windows.h>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <new>
namespace {
struct TempFile {
    wchar_t path[MAX_PATH]{};
    ~TempFile(){if(path[0])DeleteFileW(path);}
};
struct Handle {
    HANDLE value=INVALID_HANDLE_VALUE;
    ~Handle(){if(value!=INVALID_HANDLE_VALUE)CloseHandle(value);}
};
#define CHECK(x) do { if(!(x)){std::cerr<<"FAILED line "<<__LINE__<<": "<<#x<<'\n';return EXIT_FAILURE;} }while(0)

enum class Fault { None, InitialSize, Alloc, Read, EarlyEof, Overread, FinalRead,
                   TrailingData, FinalSize, ChangedSize };

struct FixtureReader {
    Fault fault = Fault::None;
    std::uint64_t fileSize = 65537;
    std::size_t allocationSize = 0;
    unsigned sizeCalls = 0;
    unsigned readCalls = 0;

    bool size(std::uint64_t& bytes) noexcept {
        ++sizeCalls;
        if ((sizeCalls == 1 && fault == Fault::InitialSize) ||
            (sizeCalls == 2 && fault == Fault::FinalSize)) {
            return false;
        }
        bytes = sizeCalls == 2 && fault == Fault::ChangedSize ? fileSize - 1 : fileSize;
        return true;
    }

    std::unique_ptr<char[]> allocate(std::size_t bytes) noexcept {
        allocationSize = bytes;
        return std::unique_ptr<char[]>(fault == Fault::Alloc ? nullptr :
                                       new (std::nothrow) char[bytes]);
    }

    bool read(char* data, std::uint32_t requested, std::uint32_t& received) noexcept {
        ++readCalls;
        if (readCalls == 1) {
            std::memset(data, 0, requested);
            received = requested;
            return true;
        }
        if (readCalls == 2) {
            if (fault == Fault::Read) return false;
            if (fault == Fault::EarlyEof) return true;
            received = fault == Fault::Overread ? requested + 1 : requested;
            std::memset(data, 0, requested);
            return true;
        }
        if (fault == Fault::FinalRead) return false;
        if (fault == Fault::TrailingData) received = 1;
        return true;
    }
};

int testReaderFailures() {
    using namespace vcp;
    constexpr std::uint64_t maxSize = 32U * 1024U * 1024U;
    FixtureReader missingSize{Fault::InitialSize};
    CHECK(detail::readExecutable(missingSize).error == HostReadError::InvalidFileSize);
    CHECK(!missingSize.allocationSize && !missingSize.readCalls);
    for (const std::uint64_t size : {std::uint64_t{0}, maxSize + 1}) {
        FixtureReader rejected{Fault::None, size};
        CHECK(detail::readExecutable(rejected).error == HostReadError::InvalidFileSize);
        CHECK(!rejected.allocationSize && !rejected.readCalls);
    }
    FixtureReader maxSizeAllocation{Fault::Alloc, maxSize};
    CHECK(detail::readExecutable(maxSizeAllocation).error == HostReadError::AllocationFailed);
    CHECK(maxSizeAllocation.allocationSize == maxSize && !maxSizeAllocation.readCalls);

    for (const auto fault : {Fault::Read, Fault::EarlyEof, Fault::Overread}) {
        FixtureReader interrupted{fault};
        CHECK(detail::readExecutable(interrupted).error == HostReadError::FileReadFailed);
        CHECK(interrupted.readCalls == 2 && interrupted.sizeCalls == 1);
    }
    for (const auto fault : {Fault::FinalRead, Fault::TrailingData, Fault::FinalSize,
                             Fault::ChangedSize}) {
        FixtureReader incomplete{fault};
        CHECK(detail::readExecutable(incomplete).error == HostReadError::FileReadFailed);
        CHECK(incomplete.readCalls == 3);
    }
    FixtureReader consistent;
    const auto invalidPe = detail::readExecutable(consistent);
    CHECK(invalidPe.error == HostReadError::InvalidPeImage);
    CHECK(invalidPe.pe.error == PeImageError::InvalidDosSignature);
    CHECK(consistent.readCalls == 3 && consistent.sizeCalls == 2);
    return EXIT_SUCCESS;
}
}
int main(){
    using namespace vcp;
    if (const int result = testReaderFailures()) return result;
    CHECK(inspectExecutableFile(nullptr).error==HostReadError::PathUnavailable);
    CHECK(inspectExecutableFile(L"").error==HostReadError::PathUnavailable);
    wchar_t dir[MAX_PATH]{};
    const DWORD len=GetTempPathW(MAX_PATH,dir);
    CHECK(len && len<MAX_PATH);
    TempFile temp;
    CHECK(GetTempFileNameW(dir,L"vcp",0,temp.path)!=0);
    CHECK(inspectExecutableFile(temp.path).error==HostReadError::InvalidFileSize);
    {
        Handle h{CreateFileW(temp.path,GENERIC_WRITE,0,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr)};
        CHECK(h.value!=INVALID_HANDLE_VALUE);
        CHECK(inspectExecutableFile(temp.path).error==HostReadError::FileOpenFailed);
        DWORD written=0;
        CHECK(WriteFile(h.value,"MZ",2,&written,nullptr) && written==2);
    }
    CHECK(inspectExecutableFile(temp.path).error==HostReadError::InvalidPeImage);
    CHECK(DeleteFileW(temp.path));
    CHECK(inspectExecutableFile(temp.path).error==HostReadError::FileOpenFailed);
    temp.path[0]=L'\0';
    CHECK(static_cast<bool>(inspectHostExecutable()));
    std::cout<<"read-only file inspector and injected failure checks passed\n";
}
