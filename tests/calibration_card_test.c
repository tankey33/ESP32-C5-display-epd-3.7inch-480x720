#include <stdio.h>
#include <assert.h>
#include "../source/main/screen_driver/calibration_card.h"
int main(void){
    static const unsigned valid[]={1,1,1,1,0,1,1};
    for(unsigned card=0;card<3;card++){
        unsigned counts[7]={0};uint32_t hash=2166136261u;
        for(size_t i=0;i<172800;i++){
            unsigned v=calibration_byte(card,i);assert((v>>4)<7 && (v&15)<7 && valid[v>>4] && valid[v&15]);
            counts[v>>4]++;counts[v&15]++;hash=(hash^v)*16777619u;
        }
        if(card==0||card==2)for(unsigned i=0;i<7;i++)assert(counts[i]==(valid[i]?57600:0));
        printf("card%u bytes=172800 fnv=%08x counts:",card,hash);for(unsigned i=0;i<7;i++)printf(" %u",counts[i]);puts("");
    }
    return 0;
}
