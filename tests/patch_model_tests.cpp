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
    // All possible partial-apply/compensation failure positions in a 4-byte batch.
    Site left{};left.offset=20;left.length=2;left.replacement[0]=1;left.replacement[1]=2;
    Site right=left;right.offset=30;right.replacement[0]=3;right.replacement[1]=4;
    for(std::size_t fail=0;fail<4;++fail){
        for(std::size_t undo=0;undo<=fail;++undo){
            PatchModel tx(image);std::array<PatchModel::Token,PatchModel::capacity> batch{};
            CHECK(tx.reserve(left,batch[0])==PatchResult::Ok);
            CHECK(tx.reserve(right,batch[1])==PatchResult::Ok);
            auto result=tx.applyBatch(batch,2,{fail,undo,PatchModel::noFault,0});
            if(undo<fail){
                CHECK(result==PatchResult::Indeterminate && tx.blocked());
                const auto stopped=tx.image();
                CHECK(tx.apply(batch[0])==PatchResult::Blocked);
                CHECK(tx.revert(batch[0])==PatchResult::Blocked);
                CHECK(tx.release(batch[1])==PatchResult::Blocked);
                CHECK(tx.reserve(site,b)==PatchResult::Blocked);
                CHECK(tx.applyBatch(batch,2,{})==PatchResult::Blocked);
                CHECK(tx.image()==stopped);
            }else{
                CHECK(result==PatchResult::RecoveredFailure && !tx.blocked());
                CHECK(tx.image()==image);
                CHECK(tx.applyBatch(batch,2,{})==PatchResult::Ok);
                CHECK(tx.revert(batch[1])==PatchResult::Ok);
                CHECK(tx.revert(batch[0])==PatchResult::Ok && tx.image()==image);
            }
        }
    }
    PatchModel tx(image);std::array<PatchModel::Token,PatchModel::capacity> batch{};
    CHECK(tx.reserve(left,batch[0])==PatchResult::Ok);
    CHECK(tx.reserve(right,batch[1])==PatchResult::Ok);
    CHECK(tx.externalChange(30,99));
    auto original=tx.image();
    CHECK(tx.applyBatch(batch,2,{})==PatchResult::Mismatch && tx.image()==original);
    CHECK(tx.externalChange(30,0));
    auto duplicate=batch;duplicate[1]=duplicate[0];
    CHECK(tx.applyBatch(duplicate,2,{})==PatchResult::Invalid && tx.image()==image);
    CHECK(tx.applyBatch(batch,2,{3,PatchModel::noFault,20,99})==PatchResult::Indeterminate);
    CHECK(tx.blocked() && tx.image()[20]==99 && tx.image()[21]==2 && tx.image()[30]==3);
    // Untouched external/canary bytes are preserved.
    CHECK(tx.image()[19]==image[19] && tx.image()[22]==image[22] && tx.image()[31]==image[31]);
    std::cout<<"synthetic patch safety checks passed\n";
}
