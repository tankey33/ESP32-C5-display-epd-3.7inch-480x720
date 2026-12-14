"""Compile the production countdown logic against libcjson and in-memory SD/HTTP stubs.
Requires cc and a system libcjson shared library (Linux); no ESP-IDF or device needed.
"""
from pathlib import Path
import ctypes.util
import subprocess
import tempfile
import json
import os

root=Path(__file__).resolve().parents[1]
dash=root/'source/main/dashboard'
src=(dash/'page_data.c').read_text(encoding='utf8')
logic=src[src.index('/* Countdown configuration'):src.index('\ntypedef struct {',src.index('/* Countdown configuration'))]
# ABI declarations for the cJSON public API used by the production functions.
# The implementation is the host's actual libcjson, not a simulated JSON parser.
pre=r'''
#include <assert.h>
#include <stdint.h>
#include <time.h>
#include <stdarg.h>
#include <errno.h>
#include "countdown_date.h"
#include "countdown_theme.h"
typedef struct cJSON { struct cJSON *next,*prev,*child; int type; char *valuestring; int valueint; double valuedouble; char *string; } cJSON;
extern cJSON *cJSON_ParseWithOpts(const char*, const char**, int);
extern void cJSON_Delete(cJSON*);
extern cJSON *cJSON_GetObjectItemCaseSensitive(const cJSON*,const char*);
extern cJSON *cJSON_GetArrayItem(const cJSON*,int);
extern int cJSON_GetArraySize(const cJSON*);
extern int cJSON_IsArray(const cJSON*),cJSON_IsNumber(const cJSON*),cJSON_IsString(const cJSON*),cJSON_IsBool(const cJSON*),cJSON_IsTrue(const cJSON*);
#define cJSON_ArrayForEach(element,array) for(element=(array)?(array)->child:NULL;element!=NULL;element=element->next)
typedef int esp_err_t;
enum { ESP_OK=0, ESP_ERR_NOT_FOUND=1, ESP_ERR_INVALID_STATE, ESP_ERR_INVALID_SIZE, ESP_ERR_INVALID_ARG, ESP_ERR_NO_MEM, ESP_ERR_NOT_FINISHED, ESP_ERR_TIMEOUT, ESP_FAIL };
#define COUNTDOWN_BYTES 4096
#define COUNTDOWN_MAX_ROWS 6
#define COUNTDOWN_MAX_CUSTOM 12
typedef struct { char name[49], date[11]; int days, progress, lead, milestone, holiday_days; unsigned kind, priority; bool age, estimated, highlight, grouped; } page_countdown_t;
#include "holiday_schedule.h"
static char config[4096], cache26[4096],cache27[4096];
static bool mounted=true, expired=false;
static unsigned writes, notifications;
static char *storage(const char *name){if(!strcmp(name,"COUNT.JSN"))return config;if(!strcmp(name,"J2026.JSN"))return cache26;if(!strcmp(name,"J2027.JSN"))return cache27;return NULL;}
static esp_err_t page_sd_read(const char *name,char *body,size_t size){char *s=storage(name);if(!mounted)return ESP_ERR_INVALID_STATE;if(!s||!*s)return ESP_ERR_NOT_FOUND;if(strlen(s)>=size)return ESP_ERR_INVALID_SIZE;strcpy(body,s);return ESP_OK;}
static esp_err_t page_sd_write(const char *name,const char *body){char *s=storage(name);if(!mounted)return ESP_ERR_INVALID_STATE;if(!s)return ESP_ERR_NOT_FOUND;if(strlen(body)>=(s==config?sizeof(config):sizeof(cache26)))return ESP_ERR_INVALID_SIZE;strcpy(s,body);++writes;return ESP_OK;}
static bool tf_card_is_mounted(void){return mounted;}
static bool net_sync_expired(void){return expired;}
static void app_display_countdown_data_changed(void){++notifications;}
typedef const char *esp_http_client_handle_t;
static const char *remote26,*remote27;
typedef struct {const char *url;int timeout_ms;void *crt_bundle_attach;bool disable_auto_redirect;const char *user_agent;} esp_http_client_config_t;
#define esp_crt_bundle_attach NULL
static esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t *c){return strstr(c->url,"2026.json")?(remote26?remote26:""):strstr(c->url,"2027.json")?(remote27?remote27:""):"";}
static esp_err_t esp_http_client_open(esp_http_client_handle_t c,int len){(void)len;return !strcmp(c,"TIMEOUT")?ESP_FAIL:ESP_OK;}
static int esp_http_client_fetch_headers(esp_http_client_handle_t c){return strlen(c);}
static int esp_http_client_get_status_code(esp_http_client_handle_t c){return *c?200:404;}
static void wifi_mgr_confirm_internet(void){}
static void cd_persist_check(uint32_t checked){(void)checked;}
static int esp_http_client_get_and_clear_last_tls_error(esp_http_client_handle_t c,int *tls,int *flags){(void)c;*tls=0;*flags=0;return 0;}
static int esp_http_client_get_errno(esp_http_client_handle_t c){return !strcmp(c,"TIMEOUT")?ETIMEDOUT:0;}
static int esp_http_client_read_response(esp_http_client_handle_t c,char *body,int size){int n=(int)strlen(c);if(n>size)n=size;memcpy(body,c,n);return n;}
static bool esp_http_client_is_complete_data_received(esp_http_client_handle_t c){return strlen(c)<8191;}
static void esp_http_client_cleanup(esp_http_client_handle_t c){(void)c;}
'''
# Provider-shaped fixtures reconstructed from the published 2026/2027 announcements.
# They exercise the parser without requiring live HTTP on the host.
from datetime import date,timedelta
names=['元旦','春节','清明节','劳动节','端午节','中秋节','国庆节']
def fixture(y,starts,lengths,work):
    days=[]
    for name,start,length,adjusted in zip(names,starts,lengths,work):
        d=date.fromisoformat(start)
        days.extend({'name':name,'date':(d+timedelta(days=i)).isoformat(),'isOffDay':True} for i in range(length))
        days.extend({'name':name,'date':v,'isOffDay':False} for v in adjusted)
    return json.dumps({'year':y,'days':days},ensure_ascii=False,separators=(',',':'))
def cstr(s):return json.dumps(s,ensure_ascii=False)
f26=fixture(2026,['2026-01-01','2026-02-15','2026-04-04','2026-05-01','2026-06-19','2026-09-25','2026-10-01'],[3,9,3,5,3,3,7],[['2026-01-04'],['2026-02-14','2026-02-28'],[],['2026-05-09'],[],[],['2026-09-20','2026-10-10']])
f27=fixture(2027,['2027-01-01','2027-02-05','2027-04-03','2027-05-01','2027-06-09','2027-09-15','2027-10-01'],[3,9,3,5,1,1,7],[[],['2027-01-31','2027-02-14'],[],['2027-05-08'],[],[],['2027-09-26','2027-10-09']])
# Synthetic update changes one valid leave block; malformed fixtures cover gaps and duplicate dates.
changed=json.loads(f27);changed['days'].append({'name':'端午节','date':'2027-06-10','isOffDay':True})
gap=json.loads(f27);gap['days']=[d for d in gap['days'] if d['date']!='2027-02-07']
dup=json.loads(f27);dup['days'].append(dup['days'][0])
unknown=json.loads(f27);unknown['days'][0]['name']='未知节日'
fixtures='\n'+''.join('static const char '+name+'[]='+cstr(v if isinstance(v,str) else json.dumps(v,ensure_ascii=False,separators=(',',':')))+';\n' for name,v in [('data26',f26),('data27',f27),('changed27',changed),('gap27',gap),('dup27',dup),('unknown27',unknown)])
main=r'''
static cd_date_t parse(const char *s){cd_date_t d;assert(cd_parse(s,&d));return d;}
static void date_test(const char *now,const char *anchor,int mode,int window,const char *expected,int days,int progress){cd_date_t d;int n,p;assert(cd_target(parse(now),parse(anchor),mode,window,&d,&n,&p));cd_date_t e=parse(expected);assert(d.y==e.y&&d.m==e.m&&d.d==e.d&&n==days&&p==progress);}
int main(void){
    cd_date_t d;int n,p;assert(!cd_parse("2027-02-29",&d));assert(!cd_parse("2027-04-31",&d));assert(!cd_parse("2027-13-01",&d));
    date_test("2026-12-14","2027-01-01",0,365,"2027-01-01",18,95);
    date_test("2026-12-14","2026-12-25",2,30,"2026-12-25",11,63);
    date_test("2027-02-01","2026-01-31",2,30,"2027-02-28",27,10);
    date_test("2027-02-28","2026-01-31",2,30,"2027-02-28",0,100);
    date_test("2027-03-01","2026-01-31",2,30,"2027-03-31",30,0);
    date_test("2027-02-27","2028-02-29",1,365,"2027-02-28",1,99);
    date_test("2027-03-01","2028-02-29",1,365,"2028-02-29",365,0);
    assert(!cd_target(parse("2026-12-14"),parse("2026-12-13"),0,365,&d,&n,&p));
    assert(!cd_target(parse("2026-12-14"),parse("2027-06-01"),0,30,&d,&n,&p));
    date_test("2027-02-01","1998-03-03",1,30,"2027-03-03",30,0);
    assert(!cd_target(parse("2027-01-31"),parse("1998-03-03"),1,30,&d,&n,&p));
    date_test("2027-02-24","1998-03-03",1,30,"2027-03-03",7,76);
    date_test("2027-03-03","1998-03-03",1,0,"2027-03-03",0,100);
    assert(!cd_target(parse("2027-03-04"),parse("1998-03-03"),1,30,&d,&n,&p));
    date_test("2028-02-02","1998-03-03",1,30,"2028-03-03",30,0);
    date_test("2026-12-08","2025-01-15",2,7,"2026-12-15",7,0);
    date_test("2026-12-14","2025-01-15",2,7,"2026-12-15",1,85);
    date_test("2026-12-15","2025-01-15",2,7,"2026-12-15",0,100);
    assert(!cd_target(parse("2026-12-16"),parse("2025-01-15"),2,7,&d,&n,&p));
    date_test("2027-01-08","2025-01-15",2,7,"2027-01-15",7,0);
    struct tm now={.tm_year=126,.tm_mon=11,.tm_mday=14,.tm_wday=1,.tm_hour=12};
    page_countdown_t rows[COUNTDOWN_MAX_ROWS];bool pending;
    assert(page_countdown_rows(&now,rows,&pending)==6&&!pending);
    assert(!strcmp(rows[0].name,"周末")&&rows[0].days==5&&rows[0].progress==0);
    assert(!strcmp(rows[1].name,"元旦")&&rows[1].days==18);
    assert(!strcmp(rows[2].name,"春节")&&rows[2].days==53);
    assert(!strcmp(rows[3].name,"清明节")&&rows[3].days==110);
    assert(rows[4].days==138&&rows[5].days==177&&rows[2].progress==0&&rows[5].progress==0);
    assert(page_countdown_set("{\"holidays\":true,\"weekend\":true,\"items\":[{\"name\":\"项目纪念日\",\"date\":\"2022-12-23\",\"mode\":1,\"lead\":30},{\"name\":\"生日\",\"date\":\"2001-01-05\",\"mode\":1,\"lead\":30}]}")==ESP_OK);
    assert(page_countdown_rows(&now,rows,&pending)==6);
    const int exact[]={5,9,18,22,53,110};for(int i=0;i<6;i++)assert(rows[i].days==exact[i]);
    assert(rows[1].milestone==4&&!rows[1].age&&rows[3].milestone==26&&rows[3].age);
    assert(rows[2].holiday_days==3&&rows[4].holiday_days==9&&rows[5].holiday_days==3);
    assert(page_countdown_set("{\"holidays\":true,\"weekend\":true,\"items\":[{\"name\":\"发薪日\",\"date\":\"2026-12-25\",\"mode\":2,\"window\":365}]}")==ESP_OK);
    assert(page_countdown_rows(&now,rows,&pending)==6&&!pending);
    /* Old monthly configs adopt the seven-day reminder default. */
    assert(!strcmp(rows[1].name,"元旦"));
    assert(page_countdown_set("{\"holidays\":true,\"weekend\":true,\"items\":[{\"name\":\"发薪日\",\"day\":25,\"mode\":2,\"lead\":15}]}")==ESP_OK);
    assert(page_countdown_rows(&now,rows,&pending)==6&&!pending);
    assert(!strcmp(rows[1].name,"发薪日")&&rows[1].days==11&&rows[1].progress==26);
    assert(page_countdown_set("{\"holidays\":false,\"weekend\":false,\"items\":[{\"name\":\"生日\",\"date\":\"1998-03-03\",\"mode\":1,\"lead\":30},{\"name\":\"发薪日\",\"day\":15,\"mode\":2,\"lead\":7}]}")==ESP_OK);
    assert(page_countdown_rows(&now,rows,&pending)==2&&!strcmp(rows[0].name,"发薪日")&&rows[0].days==1);
    assert(page_countdown_set("{\"holidays\":true,\"weekend\":true,\"items\":[{\"name\":\"远期提醒\",\"date\":\"2027-12-01\",\"mode\":0,\"lead\":366}]}")==ESP_OK);
    assert(page_countdown_rows(&now,rows,&pending)==6&&!strcmp(rows[5].name,"远期提醒"));
    assert(page_countdown_set("{\"holidays\":false,\"weekend\":false,\"items\":[{\"name\":\"无效\",\"day\":32,\"mode\":2,\"lead\":7}]}")==ESP_ERR_INVALID_ARG);
    assert(page_countdown_set("{\"holidays\":false,\"weekend\":false,\"items\":[{\"name\":\"无效\",\"day\":15,\"mode\":2,\"lead\":32}]}")==ESP_ERR_INVALID_ARG);
    for(unsigned i=1;i<6;i++)assert(rows[i-1].days<=rows[i].days);
    assert(page_countdown_set("{\"holidays\":true,\"weekend\":false,\"items\":[{\"name\":\"错误\",\"date\":\"2027-02-29\",\"mode\":0,\"window\":365}]}")==ESP_ERR_INVALID_ARG);
    assert(page_countdown_set("{\"holidays\":true,\"weekend\":false,\"items\":[{\"name\":\"错误\",\"date\":\"2027-02-28\",\"mode\":9,\"window\":365}]}")==ESP_ERR_INVALID_ARG);
    assert(page_countdown_set("{\"holidays\":false,\"weekend\":false,\"items\":[]}")==ESP_OK);
    assert(page_countdown_rows(&now,rows,&pending)==0&&!pending);
    assert(page_countdown_set(cd_default)==ESP_OK);
    cd_holiday_year_t y;assert(cd_holiday_parse(data27,2027,&y));assert(y.groups[1].start==cd_serial(parse("2027-02-05")));
    assert(!cd_holiday_parse(data27,2026,&y));assert(!cd_holiday_parse("{}",2027,&y));
    assert(!cd_holiday_parse(gap27,2027,&y));assert(!cd_holiday_parse(dup27,2027,&y));assert(!cd_holiday_parse(unknown27,2027,&y));
    assert(!cd_holiday_parse("[[[[[[[[[0]]]]]]]]]",2027,&y));
    assert(cd_holiday_parse(data27,2027,&y));assert(y.groups[1].end-y.groups[1].start+1==9&&y.groups[1].work_count==2);
    cd_holiday_builtin(2028,&y);assert(!y.groups[1].end&&!strcmp(y.source,"estimate"));
    remote26=data26;remote27=data27;bool verified;
    unsigned before=writes;assert(page_sync_countdown(&now,&verified)==ESP_OK&&verified);assert(writes==before+2&&notifications==0);
    before=writes;assert(page_sync_countdown(&now,&verified)==ESP_OK&&verified&&writes==before);
    remote27=changed27;assert(page_sync_countdown(&now,&verified)==ESP_OK&&verified&&writes==before+1&&notifications==1);
    assert(cd_load_year(2027,&y)&&y.groups[4].end-y.groups[4].start+1==2);
    char *h=strstr(cache27,"\"hash\":\"");assert(h);h+=8;char saved=*h;*h=saved=='0'?'1':'0';assert(cd_load_year(2027,&y)&&!strcmp(y.source,"builtin-announcement"));*h=saved;
    char previous[4096];strcpy(previous,cache27);remote27="{broken";
    assert(page_sync_countdown(&now,&verified)==ESP_ERR_NOT_FINISHED&&verified&&!strcmp(previous,cache27));
    remote26="{broken";assert(page_sync_countdown(&now,&verified)==ESP_ERR_NOT_FINISHED&&!verified);
    remote26=data26;remote27=NULL;assert(page_sync_countdown(&now,&verified)==ESP_OK&&verified&&!strcmp(previous,cache27));
    remote26="TIMEOUT";remote27="TIMEOUT";assert(page_sync_countdown(&now,&verified)==ESP_ERR_NOT_FINISHED&&!verified&&!strcmp(previous,cache27));
    mounted=false;assert(page_countdown_rows(&now,rows,&pending)==6&&!pending);assert(page_sync_countdown(&now,&verified)==ESP_ERR_INVALID_STATE&&!verified);
    mounted=true; now=(struct tm){.tm_year=128,.tm_mon=0,.tm_mday=1,.tm_wday=6,.tm_hour=12};
    assert(page_countdown_rows(&now,rows,&pending)==6&&!pending);
    assert(page_countdown_set("{\"holidays\":true,\"weekend\":true,\"maxRows\":2,\"salary\":false,\"items\":[{\"name\":\"生日\",\"date\":\"2002-08-16\",\"mode\":1,\"lead\":30,\"pinned\":true},{\"name\":\"发薪日\",\"day\":1,\"mode\":2,\"lead\":7}]}" )==ESP_OK);
    now=(struct tm){.tm_year=128,.tm_mon=0,.tm_mday=4,.tm_wday=2,.tm_hour=12};
    assert(page_countdown_rows(&now,rows,&pending)==2&&rows[0].kind==0&&rows[1].kind==1);
    puts("PASS countdown: dates, leap/month-end, expiry, sorted/limited rows, config validation, offline seeds, invalid network payload preserves cache, repeat sync does not rewrite SD, unpublished year");
}
'''
lib=ctypes.util.find_library('cjson')
if not lib:raise SystemExit('libcjson required')
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp);(p/'cJSON.h').write_text('/* ABI declared in test.c */');(p/'test.c').write_text(pre+logic+fixtures+main,encoding='utf8')
    subprocess.run(['cc','-std=c11','-O2','-Wall','-Wextra','-Werror','-Wformat=2','-I',str(p),'-I',str(dash),str(p/'test.c'),'-l:'+lib,'-o',str(p/'test')],check=True)
    subprocess.run([str(p/'test')],check=True,env={**os.environ,'TZ':'Asia/Shanghai'})
