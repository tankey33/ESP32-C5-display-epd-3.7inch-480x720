#include "quote_picker.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void){
    uint32_t ids[30];for(unsigned i=0;i<30;++i)ids[i]=i+1;
    for(unsigned n=1;n<=30;++n)for(unsigned seed=1;seed<=100;++seed){
        quote_picker_t s={.mode=1};uint32_t recent[6]={0},used=0,last=0;
        for(unsigned day=100;day<400;++day){
            uint32_t q=quote_pick(&s,ids,n,day,seed*917u+day*341u);assert(q&&q<=n);
            assert(!(used&(1u<<(q-1))));used|=1u<<(q-1);
            if(n>=7)for(unsigned j=0;j<6;++j)assert(q!=recent[j]);
            if(n>=2)assert(q!=last);
            memmove(recent+1,recent,5*sizeof(uint32_t));recent[0]=last=q;
            if((day-99)%n==0)used=0;
            quote_picker_t copy=s;assert(quote_pick(&s,ids,n,day,0)==q);assert(!memcmp(&copy,&s,sizeof(s)));
            assert(quote_pick(&s,ids,n,day-1,1)==q);assert(!memcmp(&copy,&s,sizeof(s)));
            assert(quote_pick(&s,ids,n,0,1)==q);assert(!memcmp(&copy,&s,sizeof(s)));
            s=copy; /* 模拟 NVS 读回 */
        }
    }
    quote_picker_t s={0};for(unsigned i=0;i<60;++i)assert(quote_pick(&s,ids,30,100+i,i)==i%30+1);
    s=(quote_picker_t){.mode=1};uint32_t a=quote_pick(&s,ids,7,1,42);uint32_t changed[8]={2,3,4,5,6,7,8,9};
    quote_picker_t copy=s;assert(quote_pick(&s,changed,8,1,43)==a);assert(!memcmp(&s,&copy,sizeof(s)));
    uint32_t b=quote_pick(&s,changed,8,2,44);assert(b&&b!=a);
    assert(s.count<=8&&s.pos<=s.count);printf("quote picker: 900000 selections, weekly window, rounds, clock and mutation passed\n");
}
