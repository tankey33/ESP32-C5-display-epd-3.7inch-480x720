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
logic=src[src.index('/* Countdown:'):src.index('\ntypedef struct {',src.index('/* Countdown:'))]
# ABI declarations for the cJSON public API used by the production functions.
# The implementation is the host's actual libcjson, not a simulated JSON parser.
pre=r'''
#include <assert.h>
#include <stdint.h>
#include <time.h>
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
enum { ESP_OK=0, ESP_ERR_NOT_FOUND=1, ESP_ERR_INVALID_STATE, ESP_ERR_INVALID_SIZE, ESP_ERR_INVALID_ARG, ESP_ERR_NO_MEM, ESP_ERR_NOT_FINISHED, ESP_ERR_TIMEOUT };
#define COUNTDOWN_BYTES 4096
#define COUNTDOWN_MAX_ROWS 6
#define COUNTDOWN_MAX_CUSTOM 12
typedef struct { char name[49], date[11]; int days, progress; unsigned kind, priority; } page_countdown_t;
static char config[4096], cache26[192],cache27[192];
static bool mounted=true, expired=false;
static unsigned writes, notifications;
static char *storage(const char *name){if(!strcmp(name,"COUNT.JSN"))return config;if(!strcmp(name,"H2026.JSN"))return cache26;if(!strcmp(name,"H2027.JSN"))return cache27;return NULL;}
static esp_err_t page_sd_read(const char *name,char *body,size_t size){char *s=storage(name);if(!mounted)return ESP_ERR_INVALID_STATE;if(!s||!*s)return ESP_ERR_NOT_FOUND;if(strlen(s)>=size)return ESP_ERR_INVALID_SIZE;strcpy(body,s);return ESP_OK;}
static esp_err_t page_sd_write(const char *name,const char *body){char *s=storage(name);if(!mounted)return ESP_ERR_INVALID_STATE;if(!s)return ESP_ERR_NOT_FOUND;if(strlen(body)>=(s==config?sizeof(config):sizeof(cache26)))return ESP_ERR_INVALID_SIZE;strcpy(s,body);++writes;return ESP_OK;}
static bool tf_card_is_mounted(void){return mounted;}
static bool net_sync_expired(void){return expired;}
static void app_display_countdown_data_changed(void){++notifications;}
typedef const char *esp_http_client_handle_t;
static const char *remote26,*remote27;
static esp_http_client_handle_t open_url(const char *url){return strstr(url,"2026.json")?remote26:strstr(url,"2027.json")?remote27:NULL;}
static int esp_http_client_read_response(esp_http_client_handle_t c,char *body,int size){int n=(int)strlen(c);if(n>size)n=size;memcpy(body,c,n);return n;}
static bool esp_http_client_is_complete_data_received(esp_http_client_handle_t c){return strlen(c)<8191;}
static void esp_http_client_cleanup(esp_http_client_handle_t c){(void)c;}
'''
# Synthetic provider fixtures mirror documented schema; the start dates are the built-in published dates.
names=['元旦','春节','清明节','劳动节','端午节','中秋节','国庆节']
def fixture(y,dates):
    days=[{'name':n,'date':d,'isOffDay':True} for n,d in zip(names,dates)]
    days.insert(0,{'name':'春节','date':f'{y}-01-31','isOffDay':False})
    return json.dumps({'year':y,'days':days},ensure_ascii=False,separators=(',',':'))
def cstr(s):return json.dumps(s,ensure_ascii=False)
fixtures='\nstatic const char data26[]='+cstr(fixture(2026,['2026-01-01','2026-02-15','2026-04-04','2026-05-01','2026-06-19','2026-09-25','2026-10-01']))+';\nstatic const char data27[]='+cstr(fixture(2027,['2027-01-01','2027-02-05','2027-04-03','2027-05-01','2027-06-09','2027-09-15','2027-10-01']))+';\n'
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
    char dates[7][11];assert(cd_parse_remote(data27,2027,dates));assert(!strcmp(dates[1],"2027-02-05"));
    assert(!cd_parse_remote(data27,2026,dates));assert(!cd_parse_remote("{}",2027,dates));
    remote26=data26;remote27=data27;bool verified;
    unsigned before=writes;assert(page_sync_countdown(&now,&verified)==ESP_OK&&verified);assert(writes==before+2&&notifications==0);
    before=writes;assert(page_sync_countdown(&now,&verified)==ESP_OK&&verified&&writes==before);
    char previous[192];strcpy(previous,cache27);remote27="{broken";
    assert(page_sync_countdown(&now,&verified)==ESP_OK&&verified&&!strcmp(previous,cache27));
    remote26="{broken";assert(page_sync_countdown(&now,&verified)==ESP_ERR_NOT_FINISHED&&!verified);
    mounted=false;assert(page_countdown_rows(&now,rows,&pending)==6&&!pending);assert(page_sync_countdown(&now,&verified)==ESP_OK&&!verified);
    mounted=true; now=(struct tm){.tm_year=128,.tm_mon=0,.tm_mday=1,.tm_wday=6,.tm_hour=12};
    assert(page_countdown_rows(&now,rows,&pending)==1&&pending);
    assert(page_countdown_set("{\"holidays\":true,\"weekend\":true,\"maxRows\":2,\"salary\":false,\"items\":[{\"name\":\"生日\",\"date\":\"2000-07-22\",\"mode\":1,\"lead\":30,\"pinned\":true},{\"name\":\"发薪日\",\"day\":1,\"mode\":2,\"lead\":7}]}" )==ESP_OK);
    assert(page_countdown_rows(&now,rows,&pending)==2&&rows[0].days==0&&rows[1].kind==1);
    puts("PASS countdown: dates, leap/month-end, expiry, sorted/limited rows, config validation, offline seeds, invalid network payload preserves cache, repeat sync does not rewrite SD, unpublished year");
}
'''
lib=ctypes.util.find_library('cjson')
if not lib:raise SystemExit('libcjson required')
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp);(p/'test.c').write_text(pre+logic+fixtures+main,encoding='utf8')
    subprocess.run(['cc','-std=c11','-O2','-Wall','-Wextra','-Werror','-Wformat=2','-I',str(dash),str(p/'test.c'),'-l:'+lib,'-o',str(p/'test')],check=True)
    subprocess.run([str(p/'test')],check=True,env={**os.environ,'TZ':'Asia/Shanghai'})
