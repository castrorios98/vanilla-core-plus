#include "vcp/config.hpp"
#include "vcp/pe_image.hpp"
#include "vcp/sha256.hpp"
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
namespace {
uint32_t state=0xC0DEC003u;
uint32_t rng() noexcept {
    state^=state<<13;state^=state>>17;state^=state<<5;return state;
}
void u16(std::string& s,std::size_t p,uint16_t v){
    for(std::size_t i=0;i<2;++i)s[p+i]=static_cast<char>(v>>(i*8U));
}
void u32(std::string& s,std::size_t p,uint32_t v){
    for(std::size_t i=0;i<4;++i)s[p+i]=static_cast<char>(v>>(i*8U));
}
std::string pe(){
    std::string s(512,'\0');s[0]='M';s[1]='Z';u32(s,60,128);s[128]='P';s[129]='E';
    u16(s,132,0x14c);u16(s,134,1);u16(s,148,224);u16(s,152,0x10b);
    u32(s,152+56,4096);u32(s,152+60,512);return s;
}
std::string mutate(std::string s){
    const unsigned count=1+rng()%8;
    for(unsigned i=0;i<count;++i){
        const auto op=rng()%4;
        const auto p=static_cast<std::size_t>(rng())%(s.size()+1);
        const char byte=static_cast<char>(rng()&0xffu);
        if(op==0 && p<s.size())s[p]=byte;
        else if(op==1 && p<s.size())s.erase(p,1);
        else if(op==2)s.insert(p,1,byte);
        else if(op==3)s.resize(p);
    }
    return s;
}
#define CHECK(x) do{if(!(x)){std::cerr<<"FAILED line "<<__LINE__<<": "<<#x<<'\n';return EXIT_FAILURE;}}while(0)
}
int main(){
    const auto validPe=pe();
    CHECK(static_cast<bool>(vcp::inspectPe32(validPe)));
    const std::string validIni="[Core]\nSchemaVersion=1\n[Modules]\nStreaming=active\n[Diagnostics]\nFrameTimeWindow=30\n";
    CHECK(static_cast<bool>(vcp::parseConfig(validIni)));
    const vcp::Config safe{};
    unsigned acceptedPe=0,acceptedIni=0;
    for(unsigned i=0;i<4096;++i){
        auto p=mutate(validPe);
        auto result=vcp::inspectPe32(p);
        if(result){
            ++acceptedPe;
            CHECK(result.fingerprint.machine==vcp::kPeMachineI386);
            CHECK(result.fingerprint.image_size>0);
            vcp::Sha256Digest digest{};
            CHECK(vcp::sha256(p,digest));
            CHECK(digest==result.fingerprint.sha256);
        }
        auto ini=mutate(validIni);
        const auto parsed=vcp::parseConfig(ini);
        if(parsed){
            ++acceptedIni;
            CHECK(parsed.config.frame_time_window>=30 && parsed.config.frame_time_window<=3600);
            for(auto mode:parsed.config.modules)
                CHECK(mode==vcp::ModuleMode::Disabled || mode==vcp::ModuleMode::Diagnostic || mode==vcp::ModuleMode::Active);
        }else{
            CHECK(parsed.config.modules==safe.modules);
            CHECK(parsed.config.frame_time_window==safe.frame_time_window);
        }
    }
    for(std::size_t n=0;n<validPe.size();++n)
        CHECK(!vcp::inspectPe32(std::string_view(validPe.data(),n)));
    std::cout<<"8192 bounded mutations, 512 PE truncations; accepted PE="<<acceptedPe
             <<", accepted INI="<<acceptedIni<<"; seed C0DEC003\n";
}
