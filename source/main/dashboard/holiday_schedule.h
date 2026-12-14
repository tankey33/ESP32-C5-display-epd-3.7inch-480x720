#pragma once
#include "countdown_date.h"
#include "holiday_estimates.h"
#include "cJSON.h"
#include <stdint.h>
#define CD_HOLIDAY_COUNT 7
#define CD_HOLIDAY_WORK_MAX 15
#define CD_HOLIDAY_CACHE_BYTES 4096
#define CD_HOLIDAY_SOURCE_MAX 192
static const char *const cd_holiday_names[]={"元旦","春节","清明节","劳动节","端午节","中秋节","国庆节"};
static const char *const cd_holiday_urls[]={"https://raw.githubusercontent.com/NateScarlet/holiday-cn/master/{YEAR}.json","https://cdn.jsdelivr.net/gh/NateScarlet/holiday-cn@master/{YEAR}.json"};
typedef struct {int start,end;unsigned work_count;int work[CD_HOLIDAY_WORK_MAX];} cd_holiday_t;
typedef struct {int year;uint32_t fetched;char source[CD_HOLIDAY_SOURCE_MAX+1];cd_holiday_t groups[7];} cd_holiday_year_t;
static inline bool cd_holiday_int(const cJSON *v,int lo,int hi){return cJSON_IsNumber(v)&&v->valuedouble==v->valueint&&v->valueint>=lo&&v->valueint<=hi;}
static inline cd_date_t cd_from_serial(int serial){int lo=1899,hi=2101;while(lo+1<hi){int mid=(lo+hi)/2;if(cd_serial((cd_date_t){mid,1,1})<=serial)lo=mid;else hi=mid;}int month=1,d=serial-cd_serial((cd_date_t){lo,1,1})+1;while(month<12&&d>cd_month_days(lo,month)){d-=cd_month_days(lo,month);month++;}return (cd_date_t){lo,month,d};}
static inline void cd_iso(int serial,char out[11]){cd_date_t d=cd_from_serial(serial);unsigned y=(unsigned)d.y%10000,m=(unsigned)d.m%100,day=(unsigned)d.d%100;snprintf(out,11,"%04u-%02u-%02u",y,m,day);}
/* Allow @ in paths (not authority), reject userinfo and non-HTTPS URLs. */
static inline bool cd_holiday_template(const char *s){if(!s||strlen(s)>CD_HOLIDAY_SOURCE_MAX||strncmp(s,"https://",8)||strpbrk(s,"\r\n\t \"\\"))return false;for(const unsigned char *p=(const unsigned char*)s;*p;p++)if(*p<33||*p>126)return false;const char *slash=strchr(s+8,'/'),*year=strstr(s,"{YEAR}");return slash&&slash>s+8&&year&&year>slash&&year==strrchr(s,'{')&&(!strchr(s+8,'@')||strchr(s+8,'@')>slash);}
static inline int cd_holiday_kind(const char *name){if(!strcmp(name,"国庆节、中秋节")||!strcmp(name,"中秋节、国庆节"))return 7;for(int i=0;i<7;i++)if(!strcmp(name,cd_holiday_names[i]))return i;return -1;}
static inline bool cd_holiday_day_valid(cd_date_t d,int y,int kind){return d.y==y||(kind==0&&((d.y==y-1&&d.m==12&&d.d>=25)||(d.y==y+1&&d.m==1&&d.d<=7)));}
static inline void cd_sort_int(int *a,unsigned n){for(unsigned i=1;i<n;i++){int v=a[i];unsigned j=i;while(j&&a[j-1]>v){a[j]=a[j-1];--j;}a[j]=v;}}
/* Reject deeply nested/unbalanced inputs before cJSON recursion. Strings and escapes
 * are handled here only for depth counting; the actual parser checks JSON syntax. */
static inline bool cd_json_shallow(const char *body){
    unsigned depth=0;bool quoted=false,escape=false;
    if(!body)return false;
    for(const unsigned char *p=(const unsigned char*)body;*p;p++){
        if(quoted){if(escape){escape=false;continue;}if(*p=='\\'){escape=true;continue;}if(*p=='"')quoted=false;continue;}
        if(*p=='"'){quoted=true;continue;}
        if(*p=='{'||*p=='['){if(++depth>8)return false;}
        else if(*p=='}'||*p==']'){if(!depth)return false;--depth;}
    }
    return !quoted&&!depth;
}
/* At most 100 daily entries. Check duplicate dates, known names and contiguous off-day groups. */
static inline bool cd_holiday_parse(const char *body,int year,cd_holiday_year_t *out){
    if(!cd_json_shallow(body))return false;
    cJSON *root=cJSON_ParseWithOpts(body,NULL,true);const cJSON *days=cJSON_GetObjectItemCaseSensitive(root,"days"),*it;
    bool ok=cd_holiday_int(cJSON_GetObjectItemCaseSensitive(root,"year"),year,year)&&cJSON_IsArray(days)&&cJSON_GetArraySize(days)>0&&cJSON_GetArraySize(days)<=100;
    bool combined=false,solo_autumn=false,solo_national=false;int seen[100],off[7][15];unsigned seen_count=0,counts[7]={0};memset(out,0,sizeof(*out));out->year=year;
    if(ok)cJSON_ArrayForEach(it,days){const cJSON *n=cJSON_GetObjectItemCaseSensitive(it,"name"),*d=cJSON_GetObjectItemCaseSensitive(it,"date"),*b=cJSON_GetObjectItemCaseSensitive(it,"isOffDay");cd_date_t v;
        int k=cJSON_IsString(n)?cd_holiday_kind(n->valuestring):-1;bool merged=k==7;if(merged)k=6;
        if(k<0||!cJSON_IsString(d)||!cd_parse(d->valuestring,&v)||!cd_holiday_day_valid(v,year,k)||!cJSON_IsBool(b)){ok=false;break;}
        if(merged)combined=true;else if(k==5)solo_autumn=true;else if(k==6)solo_national=true;
        if(combined&&(solo_autumn||solo_national)){ok=false;break;}
        int serial=cd_serial(v);for(unsigned j=0;j<seen_count;j++)if(seen[j]==serial)ok=false;if(!ok)break;seen[seen_count++]=serial;
        cd_holiday_t *g=&out->groups[k];if(cJSON_IsTrue(b)){if(counts[k]>=15){ok=false;break;}off[k][counts[k]++]=serial;}else{if(g->work_count>=CD_HOLIDAY_WORK_MAX){ok=false;break;}g->work[g->work_count++]=serial;}
    }
    if(ok&&combined){counts[5]=counts[6];memcpy(off[5],off[6],counts[6]*sizeof(int));out->groups[5]=out->groups[6];}
    for(int k=0;ok&&k<7;k++){if(!counts[k]){ok=false;break;}cd_sort_int(off[k],counts[k]);cd_holiday_t *g=&out->groups[k];g->start=off[k][0];g->end=off[k][counts[k]-1];if(g->end-g->start+1!=(int)counts[k])ok=false;cd_sort_int(g->work,g->work_count);}
    /* Festival start plausibility: keep malformed but calendar-valid data out. */
    if(ok&&year>=2025&&year<=2099){const unsigned short *e=cd_estimates[year-2025];unsigned mmdd[]={101,e[0],e[1],501,e[2],e[3],1001};for(int k=0;k<7;k++){int anchor=cd_serial((cd_date_t){year,mmdd[k]/100,mmdd[k]%100});if(abs(out->groups[k].start-anchor)>15)ok=false;}}
    cJSON_Delete(root);return ok;
}
/* Built-in dates are published schedules, NOT predictions. Other years use festival dates only. */
static inline void cd_holiday_builtin(int year,cd_holiday_year_t *out){
    memset(out,0,sizeof(*out));out->year=year;
    static const unsigned short starts[2][7]={{101,215,404,501,619,925,1001},{101,205,403,501,609,915,1001}};
    static const unsigned char lengths[2][7]={{3,9,3,5,3,3,7},{3,9,3,5,1,1,7}};
    static const unsigned short work[2][7][3]={{{104,0,0},{214,228,0},{0},{509,0,0},{0},{0},{920,1010,0}},{{0},{131,214,0},{0},{508,0,0},{0},{0},{926,1009,0}}};
    if(year==2026||year==2027){int ix=year-2026;strcpy(out->source,"builtin-announcement");for(int k=0;k<7;k++){unsigned v=starts[ix][k];cd_holiday_t *g=&out->groups[k];g->start=cd_serial((cd_date_t){year,v/100,v%100});g->end=g->start+lengths[ix][k]-1;for(int j=0;j<3&&work[ix][k][j];j++){v=work[ix][k][j];g->work[g->work_count++]=cd_serial((cd_date_t){year,v/100,v%100});}}return;}
    if(year<2025||year>2099)return;
    const unsigned short *e=cd_estimates[year-2025];unsigned values[]={101,e[0],e[1],501,e[2],e[3],1001};strcpy(out->source,"estimate");for(int k=0;k<7;k++){out->groups[k].start=cd_serial((cd_date_t){year,values[k]/100,values[k]%100});out->groups[k].end=0;}
}
/* Canonical content fingerprint (not a digital signature). */
static inline bool cd_holiday_combined(const cd_holiday_year_t *y){return y->groups[5].start&&y->groups[5].end&&y->groups[5].start==y->groups[6].start&&y->groups[5].end==y->groups[6].end&&y->groups[5].work_count==y->groups[6].work_count&&!memcmp(y->groups[5].work,y->groups[6].work,y->groups[5].work_count*sizeof(int));}
static inline uint32_t cd_holiday_hash(const cd_holiday_year_t *y){uint32_t h=2166136261u;for(int k=0;k<7;k++){const cd_holiday_t *g=&y->groups[k];const int v[]={g->start,g->end,(int)g->work_count};for(int i=0;i<3;i++){h^=(uint32_t)v[i];h*=16777619u;}for(unsigned j=0;j<g->work_count;j++){h^=(uint32_t)g->work[j];h*=16777619u;}}return h;}
