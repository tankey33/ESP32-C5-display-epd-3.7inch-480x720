#!/usr/bin/env python3
"""Compile the actual selected driver routines against a mock command bus.
Checks ordering and abort on injected error; not a hardware or full IDF test.
"""
from pathlib import Path
import tempfile, subprocess, os, re
root=Path(__file__).resolve().parents[1]
folder=root/'source/main/screen_driver'
s=(folder/'screen_driver.c').read_text()
def extract(name):
    m=re.search(r'static esp_err_t '+name+r'\([^)]*\)\s*\{',s)
    assert m,name
    start=m.start(); end=m.end(); depth=1
    while depth:
        if s[end]=='{': depth+=1
        elif s[end]=='}': depth-=1
        end+=1
    return s[start:end]
pre=r'''
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <assert.h>
#include <string.h>
#include "panel_lut.h"
#include "panel_profile.h"
typedef int esp_err_t;
typedef unsigned TickType_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_RETURN_ON_ERROR(expr,tag,msg) do { int e_=(expr); if(e_!=ESP_OK)return e_; } while(0)
#define ESP_LOGI(tag,...) ((void)0)
#define portTICK_PERIOD_MS 1
static unsigned steps,fail_at,ticks,n;
static unsigned trace[128];
static int emit(unsigned code){trace[n++]=code;return ++steps==fail_at?ESP_FAIL:ESP_OK;}
static int hw_reset(void){return emit(0x100);}
static int wait_busy(void){return emit(0x101);}
static int wait_refresh(void){return emit(0x102);}
static int write_cmd(uint8_t v){return emit(v);}
static int write_data_byte(uint8_t v){return emit(0x200+v);}
static int write_data(const uint8_t *b,size_t len){for(size_t i=0;i<len;i++){int e=write_data_byte(b[i]);if(e)return e;}return ESP_OK;}
static TickType_t xTaskGetTickCount(void){return ticks++;}
static void delay_ms(uint32_t t){ticks+=t;}
static void reset_trace(void){steps=fail_at=ticks=n=0;}
'''
# Mock log consumes arguments so -Werror detects ordinary unused variables.
pre=pre.replace('#define ESP_LOGI(tag,...) ((void)0)', '#define ESP_LOGI(tag,...) do { if (0) printf(__VA_ARGS__); } while(0)')
body='\n'.join(extract(n) for n in ('panel_init','select_otp_lut','panel_six_color_init','panel_power_on','panel_refresh_keep','panel_power_off','panel_refresh'))
post=r'''
static void check(const unsigned *expected,unsigned count){assert(n==count);assert(!memcmp(trace,expected,count*sizeof(unsigned)));}
int main(void){
 const unsigned legacy[]={0x100,0xe9,0x201};
 const unsigned full[]={0x100,0xe9,0x201,0x30,0x204,0x41,0x200,0xe0,0x202,0xe6,0x219,0x101,0x00,0x20f,0x229,0x101};
 const unsigned refresh[]={0x04,0x101,0x12,0x200,0x102,0x02,0x200,0x101};
 reset_trace();assert(panel_six_color_init(false)==ESP_OK);check(legacy,sizeof legacy/sizeof *legacy);
 reset_trace();assert(panel_six_color_init(true)==ESP_OK);check(full,sizeof full/sizeof *full);
 for(unsigned i=1;i<=sizeof full/sizeof *full;i++){reset_trace();fail_at=i;assert(panel_six_color_init(true)==ESP_FAIL);assert(n==i);}
 reset_trace();assert(panel_refresh()==ESP_OK);check(refresh,sizeof refresh/sizeof *refresh);
 for(unsigned i=1;i<=sizeof refresh/sizeof *refresh;i++){reset_trace();fail_at=i;assert(panel_refresh()==ESP_FAIL);assert(n==i);}
 puts("PASS legacy/full-init exact command order; 24 injected failure points; PON/DRF/POF order");return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'test.c';p.write_text(pre+body+post)
 out=Path(d)/'test'
 subprocess.run([os.environ.get('CC','cc'),'-std=c11','-Wall','-Wextra','-Werror','-I',str(folder),str(p),'-o',str(out)],check=True)
 subprocess.run([str(out)],check=True)
# Verify photo pipeline and calibration formats remain compatible through explicit A/B.
w=(root/'source/main/web_server/web_server.c').read_text()
a=(root/'source/main/web_server/www/app.js').read_text()
assert 'panel_six_color_init(policy == 3)' in s
assert 'report->completed = err == ESP_OK;' in s
assert 'screen_driver_show_calibration_ex(calibration_read,&c,s_calibration_full_init,&report.refresh_ms)' in w
assert 'ESP_ERR_NOT_FOUND' in w and "body[0]>'3'" in w
assert "&wave=full" in a and 'waveform_init:explicit' in a
print('PASS policy 3 and A/B route static checks')
