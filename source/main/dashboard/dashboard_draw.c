#include "quote_picker.h"
#include "esp_random.h"
#include "nvs.h"
#include "dashboard.h"
#include "page_data.h"
#include "axp2101.h"
#include "native_font.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "screen_driver.h"
#include "dashboard_layout.h"
#include "countdown_theme.h"
#include "tf_card.h"
#include "wifi_mgr.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

typedef enum { RECT, CIRCLE, NATIVE_GLYPH, BITMAP, DASH, CD_DASH_BOX } shape_t;
typedef struct {
    shape_t shape;
    int x, y, w, h, scale;
    uint8_t color;
    const void *bits;
} draw_op_t;

/* Render the display a column at a time to avoid a 172800-byte framebuffer. */
static draw_op_t s_ops[320];
static size_t s_count;
static size_t s_sent;
static unsigned s_rotation;
static bool s_mono;
static int s_last_x, s_width, s_height;
/* Both orientations have at most 720 pixels per streamed line. */
static uint8_t s_column[SCREEN_HEIGHT];
static const char *const weekdays[] = {"周日", "周一", "周二", "周三", "周四", "周五", "周六"};

static void add(draw_op_t op)
{
    if (s_count < sizeof(s_ops) / sizeof(s_ops[0])) s_ops[s_count++] = op;
    else if (s_count == sizeof(s_ops) / sizeof(s_ops[0])) ESP_LOGW("dashboard", "绘制命令达到上限");
}

static void rect(int x, int y, int w, int h, uint8_t color)
{
    add((draw_op_t){.shape = RECT, .x = x, .y = y, .w = w, .h = h, .color = color});
}

static void circle(int x, int y, int r, uint8_t color)
{
    add((draw_op_t){.shape = CIRCLE, .x = x - r, .y = y - r, .w = r * 2 + 1,
        .h = r * 2 + 1, .scale = r, .color = color});
}

static unsigned next_code(const char **input)
{
    const unsigned char *p=(const unsigned char *)*input;
    unsigned result=*p++;
    if(result>=0xc2&&result<=0xdf&&(p[0]&0xc0)==0x80){result=((result&31)<<6)|(*p++&63);}
    else if(result>=0xe0&&result<=0xef&&p[0]&&(p[0]&0xc0)==0x80&&p[1]&&(p[1]&0xc0)==0x80){
        result=((result&15)<<12)|((p[0]&63)<<6)|(p[1]&63);p+=2;
        if(result<0x800||(result>=0xd800&&result<=0xdfff))result=0xfffd;
    }else if(result>=0xf0&&result<=0xf4&&p[0]&&(p[0]&0xc0)==0x80&&p[1]&&(p[1]&0xc0)==0x80&&p[2]&&(p[2]&0xc0)==0x80){
        result=((result&7)<<18)|((p[0]&63)<<12)|((p[1]&63)<<6)|(p[2]&63);p+=3;
        if(result<0x10000||result>0x10ffff)result=0xfffd;
    }else if(result>=128)result=0xfffd;
    *input=(const char *)p;return result;
}

/* 所有文字使用原生尺寸字形；不对 16 像素旧点阵做整数放大。 */
typedef enum { FONT_SMALL=1, FONT_BODY=2, FONT_TITLE=3, FONT_VALUE=4, FONT_YEAR=5, FONT_HERO=7, FONT_DATE=8 } font_style_t;
/* Countdown scales native thresholded bitmaps only, avoiding new full-size font tables. */
enum { CD_FONT_TITLE_STYLE=11, CD_FONT_NAME_STYLE, CD_FONT_SMALL_STYLE, CD_FONT_VALUE_STYLE, CD_FONT_UNIT_STYLE };
static unsigned cd_font_target(int style){
    switch(style){case CD_FONT_TITLE_STYLE:return CD_TITLE_FONT;case CD_FONT_NAME_STYLE:return CD_NAME_FONT;case CD_FONT_SMALL_STYLE:return CD_SMALL_FONT;case CD_FONT_VALUE_STYLE:return CD_VALUE_FONT;case CD_FONT_UNIT_STYLE:return CD_UNIT_FONT;default:return 0;}
}
static unsigned cd_font_source(int style){
    return style==CD_FONT_VALUE_STYLE?56:style==CD_FONT_SMALL_STYLE||style==CD_FONT_UNIT_STYLE?20:28;
}
static int glyph_advance(unsigned code, int style)
{
    const unsigned target=cd_font_target(style);
    if(!target)return hlf_advance(code, hlf_size_for_style(style));
    if(style==CD_FONT_VALUE_STYLE&&code>='0'&&code<='9')return 29;
    const unsigned src=cd_font_source(style);hlf_glyph_t g;
    if(hlf_lookup(code,src,&g))return ((int)g.advance*(int)target+(int)g.size/2)/(int)g.size;
    return code<128?(int)target/2:(int)target;
}
static int text_width(const char *value)
{
    int width=0;
    while(*value) width+=glyph_advance(next_code(&value),FONT_SMALL);
    return width;
}
static void text(int x,int y,const char *value,int style,uint8_t color)
{
    const unsigned target=cd_font_target(style);
    const unsigned size=target?cd_font_source(style):hlf_size_for_style(style);
    const int baseline=y+(int)((target?target:size)*84+50)/100;
    while(*value){
        unsigned code=next_code(&value);
        hlf_glyph_t g;
        const int advance=glyph_advance(code,style);
        if(hlf_lookup(code,size,&g)){
            if(g.width&&g.height){
                const int t=target?(int)target:(int)g.size,src=(int)g.size;
                add((draw_op_t){.shape=NATIVE_GLYPH,.x=x+g.bearing_x*t/src,.y=baseline-g.bearing_y*t/src,
                    .w=(g.width*t+src-1)/src,.h=(g.height*t+src-1)/src,
                    .scale=target?(g.stride|(src<<8)|(t<<16)):g.stride,.color=color,.bits=g.bits});
            }
        }else{
            static unsigned last_missing;
            if(last_missing!=code){ESP_LOGW("dashboard","缺字 U+%04X",code);last_missing=code;}
            if(hlf_lookup(0x25a1,size,&g)){
                const int t=target?(int)target:(int)g.size,src=(int)g.size;
                add((draw_op_t){.shape=NATIVE_GLYPH,.x=x+g.bearing_x*t/src,.y=baseline-g.bearing_y*t/src,
                    .w=(g.width*t+src-1)/src,.h=(g.height*t+src-1)/src,.scale=target?(g.stride|(src<<8)|(t<<16)):g.stride,.color=color,.bits=g.bits});
            }
        }
        x+=advance;
    }
}

#include "dashboard_layout.inc"

static void legacy_center(int x, int y, const char *value, int scale, uint8_t color)
{
    aligned(x, y + (int)hlf_size_for_style(scale) / 2, value, scale, color, ALIGN_CENTER, false);
}

static int month_length(int year, int month)
{
    static const int days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    return days[month] + (month == 1 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0));
}

static void calendar_layout(void)
{
    struct tm now;
    if (!dashboard_local_time(&now)) {
        header("月历时钟", INK_STRUCTURE, "", INK_TEXT);
        empty_state("等待时间同步", "");
        return;
    }
    char date[40], clock[16];
    strftime(date, sizeof(date), "%Y-%m", &now);
    strftime(clock, sizeof(clock), "%H:%M", &now);
    header(date, INK_STRUCTURE, clock, INK_TEXT);
    snprintf(date, sizeof(date), "%02d", now.tm_mday);
    legacy_center(240, 125, date, 8, INK_TEXT);
    /* 大日号与月历中的当天高亮是同一信息的导航指示，保留月历语义；周几仅在大日号下显示。 */
    legacy_center(240, 249, weekdays[now.tm_wday], 2, INK_TEXT);
    rect(PAGE_LEFT, 304, PAGE_WIDTH, 2, INK_STRUCTURE);

    const int first = (now.tm_wday - (now.tm_mday - 1) % 7 + 13) % 7;
    const int last = month_length(now.tm_year + 1900, now.tm_mon);
    for (int i = 0; i < 7; ++i) {
        legacy_center(PAGE_LEFT + (2 * i + 1) * PAGE_WIDTH / 14, 323, weekdays[(i + 1) % 7] + 3, 2, i >= 5 ? INK_ALERT : INK_TEXT);
    }
    for (int day = 1; day <= last; ++day) {
        const int index = first + day - 1;
        const int x = PAGE_LEFT + (2 * (index % 7) + 1) * PAGE_WIDTH / 14;
        const int y = 376 + (index / 7) * 52;
        snprintf(date, sizeof(date), "%d", day);
        if (day == now.tm_mday) circle(x, y + 16, 24, INK_STRUCTURE);
        legacy_center(x, y, date, 2, day == now.tm_mday ? INK_PAPER : index % 7 >= 5 ? INK_ALERT : INK_TEXT);
    }
}

static int s_quote_day = -1;
static int s_countdown_day = -1;
enum { QUOTE_FIRST, QUOTE_SECOND, QUOTE_TITLE, QUOTE_AUTHOR, QUOTE_URL, QUOTE_FIELDS };
static const char *const quotes[][QUOTE_FIELDS] = {
    {"直到这一刻", "我才认清自己", "《傲慢与偏见》", "简·奥斯汀", "https://www.gutenberg.org/ebooks/1342"},
    {"我究竟是谁", "这才是个谜", "《爱丽丝漫游奇境》", "刘易斯·卡罗尔", "https://www.gutenberg.org/ebooks/11"},
    {"我不是鸟", "没有网能困住我", "《简·爱》", "夏洛蒂·勃朗特", "https://www.gutenberg.org/ebooks/1260"},
    {"我不怕风暴", "我正学着掌舵", "《小妇人》", "路易莎·梅·奥尔科特", "https://www.gutenberg.org/ebooks/514"},
    {"那是最好的时代", "也是最坏的时代", "《双城记》", "查尔斯·狄更斯", "https://www.gutenberg.org/ebooks/98"},
    {"生存还是毁灭", "这是一个问题", "《哈姆雷特》", "威廉·莎士比亚", "https://www.gutenberg.org/ebooks/1524"},
    {"除了一个孩子", "所有孩子都会长大", "《彼得·潘》", "詹姆斯·巴里", "https://www.gutenberg.org/ebooks/16"},
    {"有朋自远方来", "不亦乐乎", "《论语·学而》", "孔子及其弟子", "https://ctext.org/analects/xue-er/zhs"},
    {"千里之行", "始于足下", "《道德经》第六十四章", "老子", "https://ctext.org/dao-de-jing/zhs"},
};

#define QUOTE_FILE TF_CARD_MOUNT_POINT "/QUOTES.TSV"
#define QUOTE_TEMP TF_CARD_MOUNT_POINT "/QUOTES.TMP"
#define QUOTE_BACKUP TF_CARD_MOUNT_POINT "/QUOTES.BAK"
#define QUOTE_LIBRARY_BYTES (32 * 1024)
#define QUOTE_LINE_BYTES 512
static SemaphoreHandle_t s_quote_lock;
static char s_quote_preview[QUOTE_LINE_BYTES];
static long s_quote_size=-1;

void dashboard_quote_init(void)
{
    s_quote_lock = xSemaphoreCreateMutex();
    if (!tf_card_is_mounted()) return;
    struct stat info;
    if (stat(QUOTE_FILE, &info) == 0 || rename(QUOTE_BACKUP, QUOTE_FILE) == 0) {
        remove(QUOTE_TEMP);
        remove(QUOTE_BACKUP);
        return;
    }
    FILE *file = fopen(QUOTE_TEMP, "w");
    if (!file) return;
    bool ok = true;
    for (size_t i = 0; ok && i < sizeof(quotes) / sizeof(quotes[0]); ++i) {
        const char *const *entry = quotes[i];
        ok = fprintf(file, "%s\t%s\t%s\t%s\t%s\n",
            entry[QUOTE_FIRST], entry[QUOTE_SECOND], entry[QUOTE_TITLE],
            entry[QUOTE_AUTHOR], entry[QUOTE_URL]) > 0;
    }
    if (fclose(file) != 0) ok = false;
    if (ok && rename(QUOTE_TEMP, QUOTE_FILE) == 0) {
        ESP_LOGI("dashboard", "Seeded SD quote database at " QUOTE_FILE);
        return;
    }
    remove(QUOTE_TEMP);
}

static bool quote_text_valid(const char *value)
{
    int width = 0;
    for (const char *p = value; *p;) {
        const unsigned code = next_code(&p);
        if (code == 0xFFFD) return false;
        width += code < 128 ? 10 : 17;
    }
    return width > 0 && width <= 434;
}

static bool parse_quote(char *line, const char **fields)
{
    for (int i = 0; i < QUOTE_FIELDS - 1; ++i) {
        char *tab = strchr(line, '\t');
        if (!tab) return false;
        *tab = 0;
        fields[i] = line;
        if (!quote_text_valid(line)) return false;
        line = tab + 1;
    }
    fields[QUOTE_URL] = line;
    return (!*line || (strncmp(line, "https://", 8) == 0 && line[8])) &&
        !strpbrk(line, "\t\r\n ");
}

static esp_err_t read_quote_library(char **content, size_t *length)
{
    FILE *file = fopen(QUOTE_FILE, "rb");
    if (!file) return ESP_ERR_NOT_FOUND;
    esp_err_t err = ESP_FAIL;
    if (fseek(file, 0, SEEK_END) == 0) {
        const long size = ftell(file);
        if (size >= 0 && size <= QUOTE_LIBRARY_BYTES && fseek(file, 0, SEEK_SET) == 0) {
            char *buffer = malloc((size_t)size + 1);
            if (!buffer) err = ESP_ERR_NO_MEM;
            else if (fread(buffer, 1, size, file) != (size_t)size) free(buffer);
            else {
                buffer[size] = 0;
                *content = buffer;
                *length = size;
                err = ESP_OK;
            }
        } else if (size > QUOTE_LIBRARY_BYTES) err = ESP_ERR_INVALID_SIZE;
    }
    fclose(file);
    return err;
}

esp_err_t dashboard_quote_export(char **content, size_t *length)
{
    if (!s_quote_lock || !tf_card_is_mounted()) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(s_quote_lock, portMAX_DELAY);
    const esp_err_t err = read_quote_library(content, length);
    xSemaphoreGive(s_quote_lock);
    return err;
}

static bool quote_already_saved(const char *saved, const char *line)
{
    const size_t length = strlen(line);
    for (const char *hit = strstr(saved, line); hit; hit = strstr(hit + 1, line)) {
        if ((hit == saved || hit[-1] == '\n') &&
            (hit[length] == '\0' || hit[length] == '\n' || hit[length] == '\r')) return true;
    }
    return false;
}

esp_err_t dashboard_quote_import(char *content, unsigned *bad_row)
{
    if (!s_quote_lock || !tf_card_is_mounted()) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(s_quote_lock, portMAX_DELAY);
    char *saved = NULL;
    size_t length = 0;
    esp_err_t err = read_quote_library(&saved, &length);
    if (err != ESP_OK) goto unlock;
    FILE *file = fopen(QUOTE_TEMP, "w");
    if (!file) { err = ESP_FAIL; goto unlock; }

    bool changed = false;
    if (fwrite(saved, 1, length, file) != length) err = ESP_FAIL;
    if (err == ESP_OK && length && saved[length - 1] != '\n') {
        if (fputc('\n', file) == EOF) err = ESP_FAIL;
        ++length;
    }
    char *cursor = content;
    for (unsigned row = 1; err == ESP_OK && cursor; ++row) {
        char *line = strsep(&cursor, "\n");
        size_t bytes = strlen(line);
        if (bytes && line[bytes - 1] == '\r') line[--bytes] = 0;
        if (!bytes) continue;
        char copy[QUOTE_LINE_BYTES];
        const char *fields[QUOTE_FIELDS];
        if (bytes >= sizeof(copy) || !parse_quote(strcpy(copy, line), fields)) {
            *bad_row = row;
            err = ESP_ERR_INVALID_ARG;
        } else if (!quote_already_saved(saved, line)) {
            length += bytes + 1;
            if (length > QUOTE_LIBRARY_BYTES) err = ESP_ERR_INVALID_SIZE;
            else if (fprintf(file, "%s\n", line) < 0) err = ESP_FAIL;
            else changed = true;
        }
    }
    if (fclose(file) != 0 && err == ESP_OK) err = ESP_FAIL;
    if (err == ESP_OK && changed) {
        remove(QUOTE_BACKUP);
        if (rename(QUOTE_FILE, QUOTE_BACKUP) != 0) err = ESP_FAIL;
        else if (rename(QUOTE_TEMP, QUOTE_FILE) != 0) {
            rename(QUOTE_BACKUP, QUOTE_FILE);
            err = ESP_FAIL;
        } else {remove(QUOTE_BACKUP);s_quote_size=-1;}
    }
    remove(QUOTE_TEMP);
unlock:
    free(saved);
    xSemaphoreGive(s_quote_lock);
    return err;
}

esp_err_t dashboard_quote_preview(const char *content)
{
    if (!s_quote_lock) return ESP_ERR_INVALID_STATE;
    char copy[QUOTE_LINE_BYTES];
    const char *fields[QUOTE_FIELDS];
    if (strlen(content) >= sizeof(copy) || !parse_quote(strcpy(copy, content), fields)) {
        return ESP_ERR_INVALID_ARG;
    }
    xSemaphoreTake(s_quote_lock, portMAX_DELAY);
    strcpy(s_quote_preview, content);
    xSemaphoreGive(s_quote_lock);
    return ESP_OK;
}

typedef struct { quote_picker_t picker; char today[QUOTE_LINE_BYTES]; } quote_record_t;
static quote_record_t quote_record;
#define quote_state (quote_record.picker)
static bool quote_state_loaded;
static uint32_t s_quote_ids[QUOTE_PICK_MAX];
static long s_quote_offsets[QUOTE_PICK_MAX];
static size_t s_quote_count;
static time_t s_quote_mtime;
static bool s_quote_truncated;

static void quote_load_state(void)
{
    if(quote_state_loaded)return;
    nvs_handle_t h;
    if(nvs_open("quotes",NVS_READONLY,&h)==ESP_OK){
        size_t size=sizeof(quote_record);
        if(nvs_get_blob(h,"state_v2",&quote_record,&size)!=ESP_OK||size!=sizeof(quote_record)||
            quote_state.magic!=QUOTE_PICK_MAGIC||quote_state.count>QUOTE_PICK_MAX||quote_state.pos>quote_state.count||quote_state.mode>1){
            memset(&quote_record,0,sizeof(quote_record));
            /* 迁移旧版模式、最后日期和历史；旧版没有今日快照或待用顺序。 */
            struct {uint32_t magic,mode,day,last,recent[6],used[QUOTE_PICK_MAX],count;} old;
            size=sizeof(old);
            if(nvs_get_blob(h,"state_v1",&old,&size)==ESP_OK&&size==sizeof(old)&&old.magic==0x51504b31&&old.mode<=1&&old.count<=QUOTE_PICK_MAX){
                quote_state.mode=old.mode;quote_state.day=old.day;quote_state.last=old.last;
                memcpy(quote_state.recent,old.recent,sizeof(old.recent));
                memcpy(quote_state.order,old.used,old.count*sizeof(uint32_t));quote_state.count=quote_state.pos=old.count;
            }
        }
        nvs_close(h);
    }
    quote_record.today[sizeof(quote_record.today)-1]=0;
    quote_state.magic=QUOTE_PICK_MAGIC;quote_state_loaded=true;
}
static esp_err_t quote_save_state(void)
{
    nvs_handle_t h;esp_err_t err=nvs_open("quotes",NVS_READWRITE,&h);
    if(err!=ESP_OK)return err;
    /* NVS blob 自带 CRC，整条记录一次提交。 */
    err=nvs_set_blob(h,"state_v2",&quote_record,sizeof(quote_record));
    if(err==ESP_OK)err=nvs_commit(h);
    nvs_close(h);
    return err;
}
static uint32_t quote_hash(const char *value)
{
    uint32_t hash=2166136261u;while(*value)hash=(hash^(unsigned char)*value++)*16777619u;return hash?hash:1;
}
static void format_quote(char *line,size_t size,const char *const *q)
{
    snprintf(line,size,"%s\t%s\t%s\t%s\t%s",q[0],q[1],q[2],q[3],q[4]);
}
/* 只在文件变化时扫描一次，后续按哈希索引定位；调用者持有 s_quote_lock。 */
static void index_quotes(void)
{
    struct stat info;
    if(!tf_card_is_mounted()||stat(QUOTE_FILE,&info)!=0){s_quote_count=0;s_quote_size=-1;s_quote_truncated=false;return;}
    if(s_quote_size==info.st_size&&s_quote_mtime==info.st_mtime)return;
    s_quote_count=0;s_quote_truncated=false;
    FILE *file=fopen(QUOTE_FILE,"r");if(!file)return;
    char line[QUOTE_LINE_BYTES];const char *fields[QUOTE_FIELDS];
    while(1){
        long offset=ftell(file);if(offset<0||!fgets(line,sizeof(line),file))break;
        size_t end=strcspn(line,"\r\n");
        if(!line[end]&&!feof(file)){int byte;while((byte=fgetc(file))!='\n'&&byte!=EOF){}continue;}
        line[end]=0;uint32_t id=quote_hash(line);if(!parse_quote(line,fields))continue;
        size_t i=0;while(i<s_quote_count&&s_quote_ids[i]!=id)++i;if(i!=s_quote_count)continue;
        if(s_quote_count==QUOTE_PICK_MAX){s_quote_truncated=true;break;}
        s_quote_offsets[s_quote_count]=offset;s_quote_ids[s_quote_count++]=id;
    }
    fclose(file);s_quote_size=info.st_size;s_quote_mtime=info.st_mtime;
}
static bool select_quote(unsigned day,char *line,const char **fields)
{
    quote_load_state();
    if((!day||(quote_state.day&&day<=quote_state.day))&&quote_record.today[0]){
        strcpy(line,quote_record.today);return parse_quote(line,fields);
    }
    index_quotes();
    uint32_t backup[sizeof(quotes)/sizeof(quotes[0])];
    size_t n=s_quote_count;const uint32_t *ids=s_quote_ids;
    if(!n){n=sizeof(backup)/sizeof(backup[0]);ids=backup;for(size_t i=0;i<n;++i){format_quote(line,QUOTE_LINE_BYTES,quotes[i]);backup[i]=quote_hash(line);}}
    quote_picker_t previous=quote_state;
    uint32_t selected=quote_pick(&quote_state,ids,n,day,esp_random());
    size_t i=0;while(i<n&&ids[i]!=selected)++i;
    if(i==n){quote_state=previous;return false;}
    if(s_quote_count){
        FILE *file=fopen(QUOTE_FILE,"r");if(!file){quote_state=previous;return false;}
        bool ok=fseek(file,s_quote_offsets[i],SEEK_SET)==0&&fgets(line,QUOTE_LINE_BYTES,file);
        fclose(file);if(!ok){quote_state=previous;return false;}line[strcspn(line,"\r\n")]=0;
    }else format_quote(line,QUOTE_LINE_BYTES,quotes[i]);
    if(day && (quote_state.day!=previous.day || !quote_record.today[0])){
        char prior[QUOTE_LINE_BYTES];strcpy(prior,quote_record.today);
        strcpy(quote_record.today,line);
        if(quote_save_state()!=ESP_OK){quote_state=previous;strcpy(quote_record.today,prior);ESP_LOGW("dashboard","日签进度保存失败");return false;}
    }
    return parse_quote(line,fields);
}
esp_err_t dashboard_quote_settings(int action,unsigned *mode,unsigned *used,unsigned *total,char *today,size_t capacity,bool *truncated)
{
    if(!s_quote_lock||action < -1||action>2)return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(s_quote_lock,portMAX_DELAY);quote_load_state();index_quotes();esp_err_t err=ESP_OK;
    if(action>=0&&(action==2||(unsigned)action!=quote_state.mode)){
        quote_picker_t previous=quote_state;quote_state.count=quote_state.pos=quote_state.signature=0;
        if(action<2)quote_state.mode=action;
        err=quote_save_state();
        if(err!=ESP_OK)quote_state=previous;
    }
    *mode=quote_state.mode;*used=quote_state.pos;*total=s_quote_count?s_quote_count:sizeof(quotes)/sizeof(quotes[0]);
    *truncated=s_quote_truncated;snprintf(today,capacity,"%s",quote_record.today);
    xSemaphoreGive(s_quote_lock);return err;
}

static int quote_day(struct tm *local)
{
    if (!dashboard_local_time(local)) return -1;
    struct tm noon = *local;
    noon.tm_hour = 12;
    noon.tm_min = 0;
    noon.tm_sec = 0;
    return (int)(mktime(&noon) / 86400);
}

bool dashboard_quote_due(void)
{
    struct tm local;
    const int day = quote_day(&local);
    return day >= 0 && day != __atomic_load_n(&s_quote_day, __ATOMIC_RELAXED);
}

bool dashboard_countdown_due(void)
{
    struct tm local;
    const int day=quote_day(&local);
    return day>=0 && day!=__atomic_load_n(&s_countdown_day,__ATOMIC_RELAXED);
}

static void clipped_text(int x, int y, const char *value, int scale, int width, uint8_t color, align_t align)
{
    char line[224];
    const char *p = value, *end = value;
    int fit = 0;
    for (const char *scan = value; *scan;) fit += glyph_advance(next_code(&scan), scale);
    while (fit > width && scale > 1) {
        --scale; fit=0;
        for (const char *scan=value;*scan;) fit+=glyph_advance(next_code(&scan),scale);
    }
    int used = 0;
    while (*p) {
        const int advance = glyph_advance(next_code(&p), scale);
        if (used + advance > width || p - value >= sizeof(line)) break;
        used += advance;
        end = p;
    }
    memcpy(line, value, end - value);
    line[end - value] = 0;
    if (*end) {
        const int dots_width = 3 * glyph_advance('.', scale);
        while (end > value && (used > width - dots_width || end - value > sizeof(line) - 4)) {
            const char *start = end - 1;
            while (start > value && ((unsigned char)*start & 0xC0) == 0x80) --start;
            const char *next = start;
            used -= glyph_advance(next_code(&next), scale);
            end = start;
        }
        memcpy(line, value, end - value);
        strcpy(line + (end - value), "...");
    }
    aligned(x, y, line, scale, color, align, false);
}

static void quote_layout(const struct tm *local, int day)
{
    char meta[32] = "";
    if (day >= 0) snprintf(meta, sizeof(meta), "%04d-%02d", local->tm_year+1900, local->tm_mon + 1);
    header("日历日签", INK_ALERT, meta, INK_TEXT);
    if (day >= 0) {
        char date[32];
        strftime(date, sizeof(date), "%d", local);
        legacy_center(240, 106, date, 10, INK_TEXT);
        aligned(PAGE_CENTER,268,weekdays[local->tm_wday],1,INK_TEXT,ALIGN_CENTER,false);
        page_lunar_t lunar;
        if (page_lunar_get(local, &lunar)) {
            snprintf(date, sizeof(date), "%s", lunar.term);
            legacy_center(240, 294, lunar.lunar, 2, INK_TEXT);
            if (*date) legacy_center(240, 333, date, 1, INK_POSITIVE);
            rect(PAGE_LEFT, 376, PAGE_WIDTH, 2, INK_TEXT);
            aligned(PAGE_LEFT, 412, "宜", 2, INK_POSITIVE, ALIGN_LEFT, false);
            clipped_text(76, 412, lunar.yi, 1, PAGE_RIGHT - 76, INK_TEXT, ALIGN_LEFT);
            aligned(PAGE_LEFT, 456, "忌", 2, INK_ALERT, ALIGN_LEFT, false);
            clipped_text(76, 456, lunar.ji, 1, PAGE_RIGHT - 76, INK_TEXT, ALIGN_LEFT);
        } else legacy_center(240, 318, "暂无农历", 1, INK_ALERT);
    } else legacy_center(240, 252, "等待时间同步", 2, INK_STRUCTURE);
    rect(PAGE_LEFT, 488, PAGE_WIDTH, 2, INK_STRUCTURE);
    const size_t date_index = day < 0 ? 0 : (size_t)day;
    const size_t index = date_index % (sizeof(quotes) / sizeof(quotes[0]));
    char saved[QUOTE_LINE_BYTES];
    const char *fields[QUOTE_FIELDS];
    const char *const *entry = quotes[index];
    if (s_quote_lock) {
        xSemaphoreTake(s_quote_lock, portMAX_DELAY);
        if (s_quote_preview[0]) {
            if (parse_quote(strcpy(saved, s_quote_preview), fields)) entry = fields;
            s_quote_preview[0] = 0;
            ESP_LOGI("dashboard", "Selected quote displayed");
        } else if(select_quote(day<0?0:date_index,saved,fields))entry=fields;
        else {
            static const char *const unavailable[QUOTE_FIELDS]={"今日暂无可用摘句","请检查句库或状态","","",""};
            entry=unavailable;
        }
        xSemaphoreGive(s_quote_lock);
    }
    const int first_width = text_width(entry[QUOTE_FIRST]);
    const int second_width = text_width(entry[QUOTE_SECOND]);
    const int width = first_width > second_width ? first_width : second_width;
    const int scale = width <= 144 ? 3 : width <= 217 ? 2 : 1;
    const int quote_scale = scale > 2 ? 2 : scale;
    clipped_text(PAGE_CENTER, 525, entry[QUOTE_FIRST], quote_scale, PAGE_WIDTH, INK_TEXT, ALIGN_CENTER);
    clipped_text(PAGE_CENTER, 566, entry[QUOTE_SECOND], quote_scale, PAGE_WIDTH, INK_TEXT, ALIGN_CENTER);
    clipped_text(PAGE_CENTER, 620, entry[QUOTE_TITLE], 1, PAGE_WIDTH, INK_TEXT, ALIGN_CENTER);
    clipped_text(PAGE_CENTER, 648, entry[QUOTE_AUTHOR], 1, PAGE_WIDTH, INK_TEXT, ALIGN_CENTER);
}

static char s_todo_labels[TODO_MAX_ITEMS][TODO_LABEL_BYTES];

static void todo_layout(void)
{
    unsigned count = 0, done = 0, zoom = 100;
    char due[TODO_MAX_ITEMS][TODO_DUE_BYTES] = {0};
    const esp_err_t err = dashboard_todo_render_data(NULL, &count, &done, &zoom, due, s_todo_labels);
    unsigned completed = 0;
    for (unsigned i = 0; i < count; ++i) completed += (done >> i) & 1U;
    char progress[24];
    snprintf(progress, sizeof(progress), "%u / %u", completed, count);
    header("待办事项", INK_STRUCTURE, progress, INK_TEXT);
    struct tm now;
    const bool has_clock = dashboard_local_time(&now);
    if (has_clock) {
        char stamp[32];
        strftime(stamp, sizeof(stamp), "%H:%M", &now);
        aligned(PAGE_LEFT, 156, stamp, 4, INK_TEXT, ALIGN_LEFT, true);
        snprintf(stamp, sizeof(stamp), "%02d/%02d %s", now.tm_mon + 1, now.tm_mday, weekdays[now.tm_wday]);
        aligned(PAGE_RIGHT, 156, stamp, 1, INK_TEXT, ALIGN_RIGHT, true);
    }
    rect(PAGE_LEFT, 168, PAGE_WIDTH, 4, INK_TEXT);
    if (count) rect(PAGE_LEFT, 168, PAGE_WIDTH * completed / count, 4, INK_POSITIVE);
    if (err != ESP_OK || !count) {
        empty_state(err == ESP_OK ? "暂无待办" : "读取失败", "请在网页管理");
        return;
    }
    for (unsigned i = 0; i < count; ++i) {
        const int y = 192 + i * 88;
        const bool checked = (done & (1U << i)) != 0;
        const uint8_t color = checked ? INK_POSITIVE : INK_STRUCTURE;
        rect(34, y + 18, 28, 28, color);
        if (checked) {
            for (int j = 0; j < 6; ++j) rect(40 + j, y + 31 + j, 3, 3, INK_PAPER);
            for (int j = 0; j < 12; ++j) rect(45 + j, y + 36 - j, 3, 3, INK_PAPER);
        } else rect(37, y + 21, 22, 22, INK_PAPER);
        const int row_width = due[i][0] ? 218 : PAGE_RIGHT - 80;
        clipped_text(80, y + 32, s_todo_labels[i], zoom==150?3:zoom==125?2:1,
                     row_width, checked ? INK_POSITIVE : INK_TEXT, ALIGN_LEFT);
        if (due[i][0]) {
            char deadline[14];
            snprintf(deadline, sizeof(deadline), "%.2s/%.2s %.5s", due[i] + 5, due[i] + 8, due[i] + 11);
            char day[11] = "";
            if (has_clock) strftime(day, sizeof(day), "%Y-%m-%d", &now);
            const bool urgent = !checked && has_clock && strncmp(due[i], day, 10) <= 0;
            aligned(PAGE_RIGHT, y + 32, deadline, 1, urgent ? INK_ALERT : INK_TEXT, ALIGN_RIGHT, false);
        }
        add((draw_op_t){.shape = DASH, .x = 28, .y = y + 70, .w = 424, .h = 1, .color = INK_TEXT});
    }
}

static const char *weather_label(int code)
{
    if (code == 0) return "晴";
    if (code == 1 || code == 2) return "多云";
    if (code == 3) return "阴";
    if (code == 45 || code == 48) return "雾";
    if ((code >= 71 && code <= 77) || code == 85 || code == 86) return "雪";
    if (code >= 95) return "雷雨";
    if (code >= 51) return "雨";
    return "-";
}

static void weather_icon(int x, int y, int r, int code)
{
    if (code < 0) {
        rect(x - r / 3, y, r * 2 / 3, 2, INK_STRUCTURE);
        return;
    }
    if (code == 0) {
        circle(x, y, r * 3 / 5, INK_TEXT);
        circle(x, y, r * 3 / 5 - 2, INK_SUN);
        const int t = r / 8 + 1, d = r * 3 / 4;
        rect(x - t / 2, y - r, t, r - d, INK_SUN);
        rect(x - t / 2, y + d, t, r - d, INK_SUN);
        rect(x - r, y - t / 2, r - d, t, INK_SUN);
        rect(x + d, y - t / 2, r - d, t, INK_SUN);
    } else if(code==45||code==48){
        for(int i=-1;i<=1;++i)rect(x-r*4/5,y+i*r/3,r*8/5,r/8+1,INK_STRUCTURE);
    } else {
        /* 图形区分多云、阴、降雨、降雪、雷雨，默认不再依赖重复文字。 */
        if(code==1||code==2){circle(x+r/3,y-r/3,r/2,INK_TEXT);circle(x+r/3,y-r/3,r/2-2,INK_SUN);}
        circle(x-r/2,y,r/3,INK_STRUCTURE);circle(x,y-r/4,r/2,INK_STRUCTURE);
        circle(x+r/2,y,r/3,INK_STRUCTURE);rect(x-r/2,y,r,r/3,INK_STRUCTURE);
        if(code>=95){for(int i=0;i<r/2;++i)rect(x+r/8-i/2,y+r/3+i,r/5+1,1,INK_SUN);}
        else if((code>=71&&code<=77)||code==85||code==86){
            for(int i=-1;i<=1;++i){int xx=x+i*r/2, yy=y+3*r/5;rect(xx-3,yy,7,2,INK_STRUCTURE);rect(xx,yy-3,2,7,INK_STRUCTURE);}
        }else if(code>=51){for(int i=-1;i<=1;++i)rect(x+i*r/2,y+r/2,r/8+1,r/5+1,INK_STRUCTURE);}
    }
}

static void reading(char *out, size_t size, int value, const char *suffix)
{
    if (value == WEATHER_MISSING) snprintf(out, size, "--");
    else snprintf(out, size, "%d%s", value, suffix);
}

/* 统一统计组件：数字和单位按实际墨迹底线对齐。胶囊独占下一行，避免三位 AQI 撞列。 */
static const char *aqi_grade(int n)
{
    /* US AQI / 中国 AQI 同为 50/100/150/200/300 分段；中文短标签仅作近似展示，标准不同，不混用浓度阈值。 */
    return n<=50?"优":n<=100?"良":n<=150?"轻度":n<=200?"中度":n<=300?"重度":"严重";
}
static void metric(int x,const char *label,int value,const char *unit,bool aqi)
{
    char number[16];reading(number,sizeof(number),value,"");
    slot_text(x,388,label,2,INK_STRUCTURE,ALIGN_CENTER,false,x-69,365,x+69,410);
    const size_t first=s_count;
    ink_box_t n=aligned(0,438,number,2,INK_TEXT,ALIGN_LEFT,true);
    ink_box_t u=n;
    if(value!=WEATHER_MISSING && unit[0]) u=aligned(n.right+(unit[0]=='%'?1:4),438,unit,1,INK_TEXT,ALIGN_LEFT,true);
    int dx=x-(n.left+u.right)/2;
    for(size_t i=first;i<s_count;++i)s_ops[i].x+=dx;
    if(n.left+dx<x-69||u.right+dx>x+69) s_count=first;
    if(aqi && value>=0){
        const char *grade=aqi_grade(value);const uint8_t color=value<=100?INK_POSITIVE:value<=150?INK_SUN:INK_ALERT;
        /* 24 px 高圆角色块，白色反白；黑白模式仍保持可读。 */
        rect(x-24,451,48,26,color);circle(x-24,464,13,color);circle(x+24,464,13,color);
        slot_text(x,464,grade,1,color==INK_SUN&&!s_mono?INK_TEXT:INK_PAPER,ALIGN_CENTER,false,x-35,451,x+35,478);
    }
}
static void weather_layout(void)
{
    const weather_data_t *w = dashboard_weather_data();
    struct tm local={0};
    const bool clock_valid=dashboard_local_time(&local);
    char line[64],a[14],b[14],clock[16]="";
    if(clock_valid)strftime(clock,sizeof(clock),"%H:%M",&local);
    if(!dashboard_weather_ready()){
        header("天气时钟",INK_STRUCTURE,clock,INK_TEXT);
        empty_state("天气数据未更新","等待联网更新");return;
    }
    const uint8_t *name=dashboard_weather_name();
    if(name){
        draw_op_t op={.shape=BITMAP,.w=WEATHER_NAME_WIDTH,.h=WEATHER_NAME_HEIGHT,.color=INK_TEXT,.bits=name};
        const ink_box_t box=ink_bounds(&op);op.x=44-box.left;op.y=HEADER_CENTER-(box.top+box.bottom)/2;
        if(box.right>box.left){add(op);rect(PAGE_LEFT,op.y+box.top,5,box.bottom-box.top,INK_STRUCTURE);}
        else {ink_box_t t=aligned(44,HEADER_CENTER,"天气",2,INK_TEXT,ALIGN_LEFT,false);rect(PAGE_LEFT,t.top,5,t.bottom-t.top,INK_STRUCTURE);}
    }else{ink_box_t t=aligned(44,HEADER_CENTER,"扬州",2,INK_TEXT,ALIGN_LEFT,false);rect(PAGE_LEFT,t.top,5,t.bottom-t.top,INK_STRUCTURE);}
    battery_slot();
    slot_text(PAGE_LEFT,100,clock,2,INK_TEXT,ALIGN_LEFT,false,28,82,168,116);
    unsigned weekday=(unsigned)w->weekday%7;
    if(clock_valid)snprintf(line,sizeof(line),"%04d-%02d-%02d %s",local.tm_year+1900,local.tm_mon+1,local.tm_mday,weekdays[(unsigned)local.tm_wday%7]);
    else snprintf(line,sizeof(line),"%04d-%02d-%02d %s",w->year,w->month,w->day,weekdays[weekday]);
    slot_text(PAGE_RIGHT,100,line,1,INK_TEXT,ALIGN_RIGHT,false,176,82,452,116);
    rect(PAGE_LEFT,116,PAGE_WIDTH,2,INK_STRUCTURE);
    weather_icon(105,210,61,w->code);
    reading(line,sizeof(line),w->temperature,"");
    value_with_unit(302,210,line,strlen(line)>3?4:7,w->temperature==WEATHER_MISSING?"":"°C",3);
    aligned(302,278,weather_label(w->code),2,INK_TEXT,ALIGN_CENTER,false);
    /* 不改变七日缓存格式：不含今天时最多六列。过期数据以真实观测日为基准跳过已过去的日期。 */
    int offset=0;
    if(clock_valid){struct tm base={.tm_year=w->year-1900,.tm_mon=w->month-1,.tm_mday=w->day,.tm_hour=12,.tm_isdst=-1};
        struct tm current=local;current.tm_hour=12;current.tm_min=current.tm_sec=0;current.tm_isdst=-1;
        double delta=difftime(mktime(&current),mktime(&base));if(delta>=0&&delta<86400.0*WEATHER_DAYS)offset=(int)((delta+3600)/86400);else if(delta>=86400.0*WEATHER_DAYS)offset=WEATHER_DAYS;}
    reading(a,sizeof(a),offset<WEATHER_DAYS?w->daily[offset].low:WEATHER_MISSING,"");reading(b,sizeof(b),offset<WEATHER_DAYS?w->daily[offset].high:WEATHER_MISSING,"");
    snprintf(line,sizeof(line),"%s ~ %s °C",a,b);aligned(302,323,line,2,INK_TEXT,ALIGN_CENTER,false);
    rect(PAGE_LEFT,354,PAGE_WIDTH,2,INK_STRUCTURE);
    static const char *directions[]={"北风","东北风","东风","东南风","南风","西南风","西风","西北风"};
    const char *labels[]={"湿度",w->direction<0||w->direction>360?"风速":directions[((w->direction+22)/45)%8],"空气质量"};
    for(int i=0;i<3;++i){
        int x=PAGE_LEFT+(2*i+1)*PAGE_WIDTH/6;
        if(i)rect(PAGE_LEFT+i*PAGE_WIDTH/3,365,2,112,INK_STRUCTURE);
        metric(x,labels[i],i==0?w->humidity:i==1?w->wind:w->aqi,i==0?"%":i==1?"m/s":"",i==2);
    }
    rect(PAGE_LEFT,490,PAGE_WIDTH,2,INK_STRUCTURE);
    int first=offset+(s_info_config.include_today?0:1);
    int count=WEATHER_DAYS-first;if(count>s_info_config.forecast_days)count=s_info_config.forecast_days;
    if(count<=0)aligned(PAGE_CENTER,580,"暂无有效预报",2,INK_TEXT,ALIGN_CENTER,false);
    for(int j=0;j<count;++j){int i=first+j,x=PAGE_LEFT+(2*j+1)*PAGE_WIDTH/(2*count);
        aligned(x,518,i==offset&&clock_valid?"今天":weekdays[(weekday+i)%7],1,INK_TEXT,ALIGN_CENTER,false);
        weather_icon(x,560,23,w->daily[i].code);
        reading(a,sizeof(a),w->daily[i].high,"°");reading(b,sizeof(b),w->daily[i].low,"°");
        aligned(x,603,a,count<=6?2:1,INK_TEXT,ALIGN_CENTER,false);aligned(x,629,b,1,INK_STRUCTURE,ALIGN_CENTER,false);
        if(s_info_config.weather_text)aligned(x,648,weather_label(w->daily[i].code),1,INK_TEXT,ALIGN_CENTER,false);
    }
    line[0]=0;
    if(dashboard_weather_stale(clock_valid?&local:NULL,s_info_config.cache_hours)){
        time_t fetched=dashboard_weather_fetched_at();struct tm now=local;
        if(clock_valid&&fetched>0){time_t current=mktime(&now);if(current>=fetched){long hours=(long)((current-fetched)/3600);if(hours>=24)snprintf(line,sizeof(line),"%ld 天前更新",hours/24);else if(hours>=1)snprintf(line,sizeof(line),"%ld 小时前更新",hours);else snprintf(line,sizeof(line),"天气待更新");}}
        if(!line[0])snprintf(line,sizeof(line),"天气待更新");
    }
    footer(line,w->nmc?"中央气象台":s_info_config.source?"Open-Meteo / CAMS":"Open-Meteo · CAMS");
}

static void trip_layout(void)
{
    struct tm now;
    const bool clock = dashboard_local_time(&now);
    page_trip_t trip;
    const bool has_trip = page_trip_get(clock ? &now : NULL, &trip);
    header("我的行程", INK_STRUCTURE, has_trip ? trip.date : "", INK_TEXT);
    if (!has_trip) {
        empty_state("暂无待出发行程", "请在后台添加机票或高铁票");
        return;
    }
    const bool flight = !strcmp(trip.kind, "flight");
    char line[128];
    snprintf(line, sizeof(line), "%s  %s", flight ? "航班" : "车次", trip.number);
    aligned(PAGE_LEFT, 136, line, 2, INK_STRUCTURE, ALIGN_LEFT, false);
    rect(28, 168, 424, 2, INK_TEXT);
    aligned(PAGE_LEFT, 204, "出发", 2, INK_STRUCTURE, ALIGN_LEFT, false);
    aligned(268, 204, "到达", 2, INK_STRUCTURE, ALIGN_LEFT, false);
    aligned(28, 256, trip.depart, 4, INK_TEXT, ALIGN_LEFT, false);
    aligned(268, 256, trip.arrive, 4, INK_TEXT, ALIGN_LEFT, false);
    // A filled shaft and a stepped head stay legible on the six-color panel.
    rect(220, 253, 30, 7, INK_STRUCTURE);
    for (int column = 0; column < 13; ++column) {
        rect(247 + column, 244 + column, 1, 25 - column * 2, INK_STRUCTURE);
    }
    clipped_text(PAGE_LEFT, 320, trip.from, 2, 184, INK_TEXT, ALIGN_LEFT);
    clipped_text(268, 320, trip.to, 2, 184, INK_TEXT, ALIGN_LEFT);
    if (strcmp(trip.arrival_date, trip.date)) text(268, 347, trip.arrival_date, 1, INK_TEXT);
    snprintf(line, sizeof(line), "%s %s", flight ? "登机口" : "检票口", trip.gate[0] ? trip.gate : "-");
    clipped_text(PAGE_LEFT, 404, line, 2, 200, INK_TEXT, ALIGN_LEFT);
    snprintf(line, sizeof(line), "座位 %s", trip.seat[0] ? trip.seat : "-");
    clipped_text(252, 404, line, 2, 200, INK_TEXT, ALIGN_LEFT);
    if (trip.note[0]) clipped_text(PAGE_LEFT, 452, trip.note, 1, PAGE_WIDTH, INK_TEXT, ALIGN_LEFT);
    rect(28, 487, 424, 3, INK_STRUCTURE);
    aligned(PAGE_LEFT, 516, "目的地天气", 1, INK_TEXT, ALIGN_LEFT, false);
    if(trip.city[0] && !strstr(trip.to,trip.city)) clipped_text(PAGE_LEFT, 548, trip.city, 1, PAGE_WIDTH, INK_TEXT, ALIGN_LEFT);

    page_trip_weather_t weather;
    if (page_trip_weather(&trip, &weather)) {
        weather_icon(75, 604, 34, weather.code);
        snprintf(line, sizeof(line), "%d ~ %d °C", weather.low, weather.high);
        clipped_text(134, 590, line, 3, PAGE_RIGHT - 134, INK_TEXT, ALIGN_LEFT);
        if (weather.rain >= 0)
            snprintf(line, sizeof(line), "降水 %d%%", weather.rain);
        else line[0]=0;
        text(134, 626, line, 1, INK_TEXT);
        footer("", s_info_config.source?"天气 Open-Meteo":"Open-Meteo");
    } else legacy_center(240, 591, "暂无抵达日预报", 2, INK_TEXT);
}

/* 避免句末标点在下一行独占一行。 */
static bool closing_punctuation(unsigned code)
{
    static const char marks[] = "。，、；：？！）》」』】,.!?";
    const char *p = marks;
    while (*p) {
        if (next_code(&p) == code) return true;
    }
    return false;
}

static void history_layout(const struct tm *now, int day)
{
    char line[40] = "";
    if (day >= 0) strftime(line, sizeof(line), "%m/%d", now);
    header("历史上的今天", INK_ALERT, line, INK_TEXT);
    if (day < 0) {
        empty_state("等待时间同步", "");
        return;
    }
    page_history_t item;
    if (!page_history_get(now, &item)) {
        empty_state("暂无今天的事件缓存", "设备联网后会自动更新");
        return;
    }
    if (item.year < 0) snprintf(line, sizeof(line), "公元前 %d 年", -item.year);
    else snprintf(line, sizeof(line), "%d 年", item.year);
    legacy_center(240, 182, line, item.year < 0 ? 2 : 5, INK_TEXT);
    /* 年份已表达事件时间，不再重复距今。 */
    rect(PAGE_LEFT, 336, PAGE_WIDTH, 2, INK_STRUCTURE);
    const char *p = item.text;
    for (int i = 0, y = 365; i < 5 && *p; ++i, y += 48) {
        char row[80];
        const char *end = p, *last = p;
        int width = 0;
        while (*end) {
            const char *next = end;
            width += glyph_advance(next_code(&next), 2);
            if (width > PAGE_WIDTH || next - p >= sizeof(row)) break;
            last = end;
            end = next;
        }
        const char *next = end;
        if (last > p && *next && closing_punctuation(next_code(&next))) end = last;
        memcpy(row, p, end - p);
        row[end - p] = 0;
        text(PAGE_LEFT, y, row, 2, INK_TEXT);
        p = end;
    }
    if (*p) text(PAGE_LEFT, 610, "...", 1, INK_STRUCTURE);
    /* 历史条目不会因离线而失效；来源条款未确认时保守保留。 */
    footer("", item.domestic_source ? (s_info_config.source?"来源 接口盒子":"接口盒子") : (s_info_config.source?"来源 中文维基百科":"中文维基百科"));
}

static bool ink(const draw_op_t *op, int dx, int dy)
{
    switch (op->shape) {
    case DASH: return dx % 14 < 8;
    case CD_DASH_BOX: return ((dy<2||dy>=op->h-2)&&dx%9<5)||((dx<2||dx>=op->w-2)&&dy%9<5);
    case CIRCLE: {
        const int x = dx - op->scale, y = dy - op->scale;
        return x * x + y * y <= op->scale * op->scale;
    }
    case NATIVE_GLYPH: {
        int stride=op->scale;
        if(stride>255){const int src=(stride>>8)&255,target=(stride>>16)&255;dx=dx*src/target;dy=dy*src/target;stride&=255;}
        return (((const uint8_t *)op->bits)[dy * stride + dx / 8] >> (7 - dx % 8)) & 1;
    }
    case BITMAP: {
        const int stride = op->scale ? TODO_TEXT_WIDTH : op->w;
        if (op->scale) {
            dx = dx * 100 / op->scale;
            dy = dy * 100 / op->scale;
        }
        return (((const uint8_t *)op->bits)[(dy * stride + dx) / 8] >> (7 - dx % 8)) & 1;
    }
    default:
        return true;
    }
}

static void paint_line(int fixed)
{
    memset(s_column, INK_PAPER, sizeof(s_column));
    const bool landscape = s_width > s_height;
    const int origin = (s_width - 320) / 2;
    for (size_t i = 0; i < s_count; ++i) {
        const draw_op_t *op = &s_ops[i];
        if (landscape) {
            const int dy = fixed * 3 / 2 - op->y;
            if (dy < 0 || dy >= op->h) continue;
            const int begin = (op->x * 2 + 2) / 3;
            const int end = ((op->x + op->w) * 2 + 2) / 3;
            for (int x = begin; x < end && x + origin < s_width; ++x) {
                if (x + origin >= 0 && ink(op, x * 3 / 2 - op->x, dy)) {
                    s_column[x + origin] = s_mono && op->color != INK_PAPER ? INK_TEXT : op->color;
                }
            }
        } else {
            const int dx = fixed - op->x;
            if (dx < 0 || dx >= op->w) continue;
            for (int y = op->y; y < op->y + op->h && y < s_height; ++y) {
                if (y >= 0 && ink(op, dx, y - op->y))
                    s_column[y] = s_mono && op->color != INK_PAPER ? INK_TEXT : op->color;
            }
        }
    }
}

static void cd_name_text(int y,const char *name,int width,uint8_t color){
    char label[52];const char *end=name,*p=name;int used=0;
    const int dots=3*glyph_advance('.',CD_FONT_NAME_STYLE);
    while(*p){const int advance=glyph_advance(next_code(&p),CD_FONT_NAME_STYLE);
        if(used+advance+(*p?dots:0)>width||p-name>48)break;
        used+=advance;end=p;}
    const size_t bytes=(size_t)(end-name);memcpy(label,name,bytes);label[bytes]=0;
    if(*end)strcpy(label+bytes,"...");
    aligned(CD_NAME_X,y,label,CD_FONT_NAME_STYLE,color,ALIGN_LEFT,false);
}
static void countdown_layout(void)
{
    struct tm now;
    const bool valid=dashboard_local_time(&now);
    rect(0,0,480,CD_HEADER,INK_STRUCTURE);
    aligned(CD_LEFT,25,"倒计时看板",CD_FONT_TITLE_STYLE,s_mono?INK_PAPER:INK_SUN,ALIGN_LEFT,false);
    if(!valid){aligned(CD_LEFT,63,"时间未同步",CD_FONT_SMALL_STYLE,INK_PAPER,ALIGN_LEFT,false);return;}
    char date[80];snprintf(date,sizeof(date),"%d年%d月%d日 %s",now.tm_year+1900,now.tm_mon+1,now.tm_mday,weekdays[(unsigned)now.tm_wday%7]);
    aligned(CD_LEFT,63,date,CD_FONT_SMALL_STYLE,INK_PAPER,ALIGN_LEFT,false);
    page_countdown_t rows[COUNTDOWN_MAX_ROWS];bool holiday_pending=false;
    unsigned n=page_countdown_rows(&now,rows,&holiday_pending);
    char count[24];snprintf(count,sizeof(count),"共 %u 项",n);
    aligned(CD_RIGHT,63,count,CD_FONT_SMALL_STYLE,INK_PAPER,ALIGN_RIGHT,false);
    if(!n){empty_state("暂无倒计时",holiday_pending?"假期待更新":"请添加事项");return;}
    const bool grouped=rows[0].grouped;
    unsigned headings=grouped?1:0;
    if(grouped)for(unsigned i=1;i<n;i++)if((rows[i-1].days<=1||rows[i-1].days<=rows[i-1].lead)!=(rows[i].days<=1||rows[i].days<=rows[i].lead))headings++;
    const int pitch=(CD_LIST_HEIGHT-22*(int)headings)/(int)n,bar_width=CD_RIGHT-CD_NAME_X;
    const int base=pitch<CD_BASE_ROW?pitch:CD_BASE_ROW;
    int cursor=CD_LIST_TOP;
    for(unsigned i=0;i<n;i++){
        const page_countdown_t *r=&rows[i];
        const bool near=r->days<=1||r->days<=r->lead;
        if(grouped&&(!i||near!=(rows[i-1].days<=1||rows[i-1].days<=rows[i-1].lead))){
            aligned(CD_NAME_X,cursor+11,near?"近期":"之后",CD_FONT_SMALL_STYLE,INK_TEXT,ALIGN_LEFT,false);cursor+=22;
        }
        const int top=cursor,y=top+(pitch-base)/2;cursor+=pitch;
        const uint8_t category=cd_theme_ink(r->kind);
        const bool today=r->days==0,high=today&&r->highlight;const uint8_t fg=high?INK_PAPER:INK_TEXT;
        const uint8_t urgency=high?INK_PAPER:r->days<=3?INK_ALERT:r->days<=14?(r->kind==0?INK_POSITIVE:INK_STRUCTURE):(r->kind==0?INK_POSITIVE:r->kind==3?INK_STRUCTURE:INK_TEXT);
        if(high)rect(0,top,480,pitch,INK_TEXT);
        if(i)rect(CD_LEFT,top,CD_RIGHT-CD_LEFT,1,INK_TEXT);
        rect(CD_LEFT,y+8,CD_CATEGORY_WIDTH,CD_CATEGORY_HEIGHT,high?INK_PAPER:INK_TEXT);
        rect(CD_LEFT+2,y+10,CD_CATEGORY_WIDTH-4,CD_CATEGORY_HEIGHT-4,category);
        char number[16];snprintf(number,sizeof(number),"%d",r->days);
        const int number_width=(int)strlen(number)*29;
        const int name_width=r->days<=1?300:CD_RIGHT-CD_UNIT_FONT-12-number_width-CD_NAME_X-12;
        cd_name_text(y+CD_NAME_Y,r->name,name_width,fg);
        if(r->days<=1)aligned(CD_RIGHT,y+CD_VALUE_Y,today?"今天":"明天",CD_FONT_NAME_STYLE,urgency,ALIGN_RIGHT,false);
        else {aligned(CD_RIGHT,y+CD_VALUE_Y+9,"天",CD_FONT_UNIT_STYLE,urgency,ALIGN_RIGHT,false);aligned(CD_RIGHT-CD_UNIT_FONT-5,y+CD_VALUE_Y,number,CD_FONT_VALUE_STYLE,urgency,ALIGN_RIGHT,false);}
        int yr=atoi(r->date),mo=atoi(r->date+5),day=atoi(r->date+8);
        struct tm dt={.tm_year=yr-1900,.tm_mon=mo-1,.tm_mday=day,.tm_hour=12,.tm_isdst=-1};mktime(&dt);
        if(yr!=now.tm_year+1900)snprintf(date,sizeof(date),"%d年%d月%d日 %s",yr,mo,day,weekdays[(unsigned)dt.tm_wday%7]);
        else snprintf(date,sizeof(date),"%d月%d日 %s",mo,day,weekdays[(unsigned)dt.tm_wday%7]);
        size_t used=strlen(date);
        if(r->estimated)snprintf(date+used,sizeof(date)-used," · 预估");
        else if(r->holiday_days>0)snprintf(date+used,sizeof(date)-used," · 放假 %d 天",r->holiday_days);
        else if(r->milestone>0)snprintf(date+used,sizeof(date)-used,r->age?" · %d 岁":strstr(r->name,"结婚")?" · 结婚 %d 周年":" · %d 周年",r->milestone);
        aligned(CD_NAME_X,y+CD_DATE_Y,date,CD_FONT_SMALL_STYLE,fg,ALIGN_LEFT,false);
        if(r->days>r->lead){add((draw_op_t){.shape=CD_DASH_BOX,.x=CD_NAME_X,.y=y+CD_BAR_Y,.w=bar_width,.h=CD_BAR_HEIGHT,.color=fg});}
        else {rect(CD_NAME_X,y+CD_BAR_Y,bar_width,CD_BAR_HEIGHT,fg);
        rect(CD_NAME_X+2,y+CD_BAR_Y+2,bar_width-4,CD_BAR_HEIGHT-4,high?INK_TEXT:INK_PAPER);
        int width=(bar_width-4)*r->progress/100;if(!width)width=8;
        rect(CD_NAME_X+2,y+CD_BAR_Y+2,width,CD_BAR_HEIGHT-4,r->progress?urgency:category);}
    }
}

static uint8_t panel_pixel(int x, int y)
{
    int lx, ly;
    screen_rotation_source_xy(s_rotation, x, y, &lx, &ly);
    const bool landscape = s_width > s_height;
    const int fixed = landscape ? ly : lx;
    if (s_last_x != fixed) {
        paint_line(fixed);
        s_last_x = fixed;
    }
    return s_column[landscape ? lx : ly];
}

static esp_err_t read_frame(void *context, uint8_t *out, size_t capacity, size_t *received)
{
    (void)context;
    size_t remain = SCREEN_FRAME_BYTES - s_sent;
    *received = remain < capacity ? remain : capacity;
    for (size_t i = 0; i < *received; ++i, ++s_sent) {
        int x = SCREEN_WIDTH - 1 - (int)(s_sent / (SCREEN_HEIGHT / 2));
        int y = (int)(s_sent % (SCREEN_HEIGHT / 2)) * 2;
        uint8_t high = panel_pixel(x, y);
        out[i] = (high << 4) | panel_pixel(x, y + 1);
    }
    return ESP_OK;
}

esp_err_t dashboard_show(screen_mode_t mode, unsigned rotation)
{
    s_rotation = rotation;
    s_mono = (dashboard_mono_mask() & (1U << mode)) != 0;
    screen_rotation_size(rotation, &s_width, &s_height);
    s_info_config=dashboard_info_get();
    s_low_percent=axp2101_display_battery(s_info_config.low_battery);
    s_count = 0;
    s_sent = 0;
    s_last_x = -1;
    int day = -1;
    if (mode == SCREEN_MODE_CALENDAR) calendar_layout();
    else if (mode == SCREEN_MODE_WEATHER) weather_layout();
    else if (mode == SCREEN_MODE_TODO) todo_layout();
    else if (mode == SCREEN_MODE_TRIP) trip_layout();
    else if (mode == SCREEN_MODE_COUNTDOWN) { struct tm local;day=quote_day(&local);countdown_layout(); }
    else if (mode == SCREEN_MODE_QUOTE || mode == SCREEN_MODE_HISTORY) {
        struct tm local;
        day = quote_day(&local);
        if (mode == SCREEN_MODE_QUOTE) quote_layout(&local, day);
        else history_layout(&local, day);
    } else return ESP_ERR_INVALID_ARG;
    const esp_err_t err = screen_driver_show_stream(read_frame, NULL);
    if (err == ESP_OK && (mode == SCREEN_MODE_QUOTE || mode == SCREEN_MODE_HISTORY)) {
        __atomic_store_n(&s_quote_day, day, __ATOMIC_RELAXED);
    }
    if(err==ESP_OK && mode==SCREEN_MODE_COUNTDOWN) __atomic_store_n(&s_countdown_day,day,__ATOMIC_RELAXED);
    return err;
}
