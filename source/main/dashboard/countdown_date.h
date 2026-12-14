#pragma once
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <stdlib.h>
typedef struct { int y,m,d; } cd_date_t;
static inline int cd_month_days(int y,int m) {
    static const int days[]={31,28,31,30,31,30,31,31,30,31,30,31};
    return days[m-1]+(m==2 && y%4==0 && (y%100!=0 || y%400==0));
}
static inline bool cd_parse(const char *s,cd_date_t *v) {
    if(!s || strlen(s)!=10 || s[4]!='-' || s[7]!='-') return false;
    for(int i=0;i<10;i++) if(i!=4&&i!=7&&!isdigit((unsigned char)s[i])) return false;
    *v=(cd_date_t){atoi(s),atoi(s+5),atoi(s+8)};
    return v->y>=1900 && v->y<=2099 && v->m>=1 && v->m<=12 && v->d>=1 && v->d<=cd_month_days(v->y,v->m);
}
static inline int cd_serial(cd_date_t v) {
    int y=v.y-1; int n=y*365+y/4-y/100+y/400;
    for(int m=1;m<v.m;m++) n+=cd_month_days(v.y,m);
    return n+v.d;
}
static inline cd_date_t cd_clamp(int y,int m,int day) {int max=cd_month_days(y,m);return (cd_date_t){y,m,day>max?max:day};}
static inline cd_date_t cd_next_month(cd_date_t v,int delta,int day) {
    int n=v.y*12+v.m-1+delta;return cd_clamp(n/12,n%12+1,day);
}
/* mode 0: one-time, 1: yearly, 2: monthly. Anchor year is metadata for yearly recurrence.
 * Feb 29 / day 31 clamp to last day. lead=0 means target day only. */
static inline int cd_max_lead(int mode) {return mode==2?31:mode==1?366:3660;}
static inline bool cd_next_target(cd_date_t today,cd_date_t anchor,int mode,int lead,cd_date_t *out,int *days,int *progress) {
    if(mode<0||mode>2||lead<0||lead>3660)return false;
    cd_date_t target=anchor; int now=cd_serial(today);
    if(mode==1){target=cd_clamp(today.y,anchor.m,anchor.d);if(cd_serial(target)<now)target=cd_clamp(today.y+1,anchor.m,anchor.d);}
    else if(mode==2){target=cd_clamp(today.y,today.m,anchor.d);if(cd_serial(target)<now)target=cd_next_month(today,1,anchor.d);}
    else if(mode!=0)return false;
    *days=cd_serial(target)-now; if(*days<0 || target.y>2099)return false;
    int span=lead;
    *progress=(*days==0)?100:span<=0||*days>=span?0:100*(span-*days)/span;
    *out=target;return true;
}

/* Historical helper kept for callers/tests requiring window-only results. */
static inline bool cd_target(cd_date_t today,cd_date_t anchor,int mode,int lead,cd_date_t *out,int *days,int *progress) { return cd_next_target(today,anchor,mode,lead,out,days,progress)&&*days<=lead; }
