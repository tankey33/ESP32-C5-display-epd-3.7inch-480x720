"""在主机上直接测试生产配置编码与 PMIC 展示判断，模拟 NVS 和电源寄存器。"""
from pathlib import Path
import subprocess,tempfile,re
root=Path(__file__).resolve().parents[1]/'source/main'
data=(root/'dashboard/dashboard_data.c').read_text(); pmic=(root/'pmic/axp2101.c').read_text(); hdr=(root/'dashboard/dashboard.h').read_text()
config=re.search(r'typedef struct \{\s*uint8_t cache_hours.*?\} dashboard_info_config_t;',hdr,re.S).group()
info=data[data.index('#define INFO_DEFAULT'):data.index('void dashboard_display_style_restore')]
# 可能包含无关字段或函数，截断在 set() 结束
info=info[:info.index('return err;')+len('return err;')]+ '\n}\n'
power=pmic[pmic.index('static unsigned s_power_sample;'):pmic.index('static TaskHandle_t s_indicator_task;')]
unit='''#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <assert.h>
#include <string.h>
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_ERR_INVALID_ARG 1
#define AXP_REG_STATUS1 0
static uint32_t saved;
static bool fail_write=false,s_inited=true;
static uint8_t status=8;
static esp_err_t write_setting(const char*k,const void*p,size_t n){assert(!strcmp(k,"screen_info_v1")&&n==4);if(fail_write)return 2;memcpy(&saved,p,n);return 0;}
static esp_err_t axp_read(int reg,uint8_t *out){(void)reg;*out=status;return 0;}
'''+config+'\n'+info+power+'''
int main(void){
    dashboard_info_config_t c=dashboard_info_get();assert(c.cache_hours==6&&c.low_battery==15&&c.forecast_days==6&&!c.source&&!c.include_today&&!c.weather_text);
    c.cache_hours=72;c.low_battery=50;c.forecast_days=7;c.source=c.include_today=c.weather_text=true;
    assert(dashboard_info_set(c)==0);dashboard_info_config_t restored=info_decode(saved);assert(restored.cache_hours==72&&restored.low_battery==50&&restored.forecast_days==7&&restored.source&&restored.include_today&&restored.weather_text);
    c.cache_hours=0;assert(dashboard_info_set(c)==1);c.cache_hours=1;fail_write=true;assert(dashboard_info_set(c)==2);assert(dashboard_info_get().cache_hours==72);
    s_power_sample=256|14;assert(axp2101_display_battery(15)==14);s_power_sample=256|16;assert(axp2101_display_battery(15)==16);s_power_sample=256|17;assert(axp2101_display_battery(15)==-1);
    s_power_sample=256|1|512|1024;assert(axp2101_display_battery(15)==-1);s_power_sample=256|1|512;assert(axp2101_display_battery(15)==-1);
    s_power_sample=256|1;status=8|32;assert(axp2101_display_battery(15)==-1);status=8;assert(axp2101_display_battery(15)==1);s_power_sample=0;assert(axp2101_display_battery(15)==-1);
    return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
    p=Path(d)/'check.c';p.write_text(unit);exe=Path(d)/'check';subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror',str(p),'-o',str(exe)],check=True);subprocess.run([str(exe)],check=True)
print('Screen settings defaults, persistence encoding, validation, failed writes, battery hysteresis, USB and invalid sample checks passed')
