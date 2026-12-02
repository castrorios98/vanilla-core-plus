#include "vcp/host_executable.hpp"
#include <windows.h>
#include <cstdlib>
#include <iostream>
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
}
int main(){
    using namespace vcp;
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
    std::cout<<"read-only file inspector checks passed\n";
}
