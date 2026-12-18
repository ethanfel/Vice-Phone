#include "../src/whatup.hpp"
#include <cassert>
#include <cstdio>
using namespace whatup;
static Diff diff;
static Slots before, after;
static Batch next(const Slots &s) {
    auto first = diff.observe(s);
    assert(!first.size);
    auto second = diff.observe(s);
    assert(!diff.observe(s).size);
    return second;
}
int main(){
    size_t pairs=0, events=0;
    while (std::fread(after.data(),1,sizeof(after),stdin)==sizeof(after)){
        // A load invalidates the owner and resets Diff. With the same owner,
        // up to four arrivals are normal gameplay, even between two saves.
        if (pairs) {
            unsigned adds=0;
            for(size_t i=0;i<Count;i++) adds+=!before[i].id&&after[i].id;
            const auto group=next(after);
            assert(group.size==(adds<=4?adds:0));
        }
        diff.reset();
        assert(next(after).size==0);
        if(pairs){
            assert(!next(before).size);
            assert(diff.ready());
            Slots temp=before;
            for(size_t i=0;i<Count;i++){
                if(temp[i].id==after[i].id)continue;
                assert(!temp[i].id && after[i].id);
                temp[i]=after[i];
                auto batch=next(temp);
                assert(batch.size==1&&batch.ids[0]==temp[i].id);
                events++;
            }
            assert(next(after).size==0);
        }
        before=after;
        pairs++;
    }
    assert(pairs>1&&events);
    std::printf("Replayed %zu states and %zu separate additions, no replay on load or status-only changes.\n",pairs,events);
    // A transient slot, replacement, reconnect and large burst must not notify.
    Slots s=after;
    std::array<size_t,8> free{};
    size_t nfree=0;
    for (size_t j=0;j<s.size() && nfree<free.size();++j)
        if (!s[j].id) free[nfree++]=j;
    assert(nfree==free.size());
    s[free[0]].id=1;
    assert(!diff.observe(s).size);
    assert(!next(after).size);
    assert(next(s).size==1);
    s[free[0]].id=2;
    assert(!next(s).size);
    diff.reset();
    assert(!next(s).size);
    for(size_t i=1;i<8;i++)s[free[i]].id=unsigned(i+2);
    assert(!next(s).size);
}
