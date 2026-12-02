#include "quote_picker.h"
#include <string.h>
#include <stdbool.h>
static bool has(const uint32_t *ids,size_t n,uint32_t id){for(size_t i=0;i<n;++i)if(ids[i]==id)return true;return false;}
static uint32_t rng(uint32_t *s){uint32_t x=*s?*s:0x9e3779b9u;x^=x<<13;x^=x>>17;x^=x<<5;return *s=x;}
static void swap(uint32_t *a,uint32_t *b){uint32_t t=*a;*a=*b;*b=t;}
static uint32_t signature(const uint32_t *ids,size_t n){uint32_t h=2166136261u;for(size_t i=0;i<n;++i)h=(h^ids[i])*16777619u;return h;}
uint32_t quote_pick(quote_picker_t *s,const uint32_t *ids,size_t n,uint32_t day,uint32_t random)
{
    if(!s||!ids||!n||n>QUOTE_PICK_MAX)return 0;
    if(s->count>QUOTE_PICK_MAX||s->pos>s->count||s->mode>1)return 0;
    /* 日期无效、同日和回拨绝不推进，即使今日条目已删除。上层保留今日快照。 */
    if(!day||(s->day&&day<=s->day))return s->last?s->last:ids[0];
    if(s->day && day-s->day>6) memset(s->recent,0,sizeof(s->recent));
    const uint32_t sig=signature(ids,n);
    if(s->signature!=sig||!s->count){
        size_t write=0,used=0;
        for(size_t i=0;i<s->count;++i)if(has(ids,n,s->order[i])){
            s->order[write++]=s->order[i];if(i<s->pos)++used;
        }
        s->count=write;s->pos=used;
        /* 新条目插入剩余部分，不改变已用前缀。 */
        for(size_t i=0;i<n;++i)if(ids[i]&&!has(s->order,s->count,ids[i])){
            size_t at=s->count++;
            s->order[at]=ids[i];
            if(s->mode){size_t target=s->pos+rng(&random)%(s->count-s->pos);swap(&s->order[at],&s->order[target]);}
        }
        s->signature=sig;
    }
    if(s->pos>=s->count){
        s->count=s->pos=0;
        for(size_t i=0;i<n;++i)if(ids[i]&&!has(s->order,s->count,ids[i]))s->order[s->count++]=ids[i];
        if(s->mode)for(size_t i=s->count;i>1;--i)swap(&s->order[i-1],&s->order[rng(&random)%i]);
    }
    if(!s->count)return 0;
    size_t at=s->pos;
    if(s->mode){
        /* N>=7 时严格滚动排除最近六条；静态句库的每一轮均存在合法候选。
         * 动态删改可能使两个约束不可同时满足，返回 0 而不是悄悄重复。 */
        size_t recent=n>=7?6:(n>=2?1:0);
        while(at<s->count&&has(s->recent,recent,s->order[at]))++at;
        if(at==s->count){
            if(n>=7)return 0;
            at=s->pos; /* 少于七条时整轮优先；N=2 静态库正常交替。 */
        }
        swap(&s->order[s->pos],&s->order[at]);
    }
    uint32_t chosen=s->order[s->pos++];
    memmove(s->recent+1,s->recent,5*sizeof(uint32_t));s->recent[0]=s->last=chosen;s->day=day;
    s->magic=QUOTE_PICK_MAGIC;return chosen;
}
