#include "patch_model.hpp"
#include <cstdlib>
#include <iostream>
using namespace vcp::test;
#define CHECK(x) do{if(!(x)){std::cerr<<"FAILED line "<<__LINE__<<": "<<#x<<'\n';return EXIT_FAILURE;}}while(0)
int main(){
    PatchModel::Image image{};image[12]=0xE8;image[13]=0x5A;
    PatchModel m(image);
    Site site{};site.offset=12;site.length=2;site.expected[0]=0xE8;site.expected[1]=0x5A;
    site.replacement[0]=0xE8;site.replacement[1]=0x2A;
    PatchModel::Token a=0,b=0;
    CHECK(m.reserve(site,a)==PatchResult::Ok && a);
    Site overlap=site;overlap.offset=13;
    CHECK(m.reserve(overlap,b)==PatchResult::Conflict && !b);
    Site bad=site;bad.offset=std::numeric_limits<std::size_t>::max();
    CHECK(m.reserve(bad,b)==PatchResult::Invalid);
    bad=site;bad.length=17;CHECK(m.reserve(bad,b)==PatchResult::Invalid);
    bad=site;bad.replacement=bad.expected;CHECK(m.reserve(bad,b)==PatchResult::Invalid);
    CHECK(m.externalChange(13,0x77));
    const auto occupied=m.image();
    CHECK(m.apply(a)==PatchResult::Mismatch && m.image()==occupied);
    CHECK(m.externalChange(13,0x5A));
    CHECK(m.apply(a)==PatchResult::Ok && m.image()[13]==0x2A);
    CHECK(m.apply(a)==PatchResult::AlreadyApplied);
    CHECK(m.release(a)==PatchResult::Busy);
    CHECK(m.externalChange(12,0x90));
    const auto foreign=m.image();
    CHECK(m.revert(a)==PatchResult::Mismatch && m.image()==foreign);
    CHECK(m.release(a)==PatchResult::Busy);
    CHECK(m.externalChange(12,0xE8));
    CHECK(m.revert(a)==PatchResult::Ok && m.image()==image);
    CHECK(m.revert(a)==PatchResult::NotApplied);
    CHECK(m.release(a)==PatchResult::Ok);
    CHECK(m.reserve(site,b)==PatchResult::Ok && a!=b);
    CHECK(m.apply(a)==PatchResult::Missing);
    CHECK(m.release(b)==PatchResult::Ok);
    // Adjacent sites and complete capacity, including last valid byte.
    std::array<PatchModel::Token,PatchModel::capacity> ids{};
    Site one{};one.length=1;one.replacement[0]=1;
    for(std::size_t i=0;i<ids.size();++i){one.offset=240+i;CHECK(m.reserve(one,ids[i])==PatchResult::Ok);}
    one.offset=0;CHECK(m.reserve(one,b)==PatchResult::Full);
    for(auto id:ids){CHECK(m.apply(id)==PatchResult::Ok);CHECK(m.revert(id)==PatchResult::Ok);CHECK(m.release(id)==PatchResult::Ok);}
    CHECK(m.image()==image);
    std::cout<<"synthetic patch safety checks passed\n";
}
