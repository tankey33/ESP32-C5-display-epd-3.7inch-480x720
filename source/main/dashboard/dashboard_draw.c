#include "quote_picker.h"
#include "esp_random.h"
#include "nvs.h"
#include "dashboard.h"
#include "page_data.h"
#include "axp2101.h"
#include "glyphs.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "screen_driver.h"
#include "dashboard_layout.h"
#include "tf_card.h"
#include "wifi_mgr.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

typedef enum { RECT, CIRCLE, GLYPH, NATIVE_GLYPH, BITMAP, DASH } shape_t;
typedef struct {
    shape_t shape;
    int x, y, w, h, scale;
    uint8_t color;
    const void *bits;
} draw_op_t;

/* Render the display a column at a time to avoid a 172800-byte framebuffer. */
static draw_op_t s_ops[512];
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
    const unsigned char *p = (const unsigned char *)*input;
    unsigned result = *p++;
    if (result >= 0xC2 && result <= 0xDF && (p[0] & 0xC0) == 0x80) {
        result = ((result & 31) << 6) | (*p++ & 63);
    } else if ((result & 0xF0) == 0xE0 && (p[0] & 0xC0) == 0x80 && (p[1] & 0xC0) == 0x80) {
        result = ((result & 15) << 12) | ((p[0] & 63) << 6) | (p[1] & 63);
        p += 2;
        if (result < 0x800) result = 0xFFFD;
    } else if (result >= 128) {
        result = 0xFFFD;
    }
    *input = (const char *)p;
    return result;
}

typedef struct { uint16_t code; uint16_t row[16]; } quote_glyph_t;
extern const quote_glyph_t quote_font_start[] asm("_binary_quote_font_bin_start");
extern const uint8_t quote_font_end[] asm("_binary_quote_font_bin_end");

typedef struct {
    uint32_t key;
    uint8_t width, height, stride;
    const uint8_t *bits;
} native_glyph_t;
#include "native_glyphs.h"

static const native_glyph_t *native_glyph(unsigned code, int scale)
{
    const unsigned key = scale * 65536u + code;
    size_t lo = 0, hi = sizeof(native_glyphs) / sizeof(native_glyphs[0]);
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        if (native_glyphs[mid].key == key) return &native_glyphs[mid];
        if (native_glyphs[mid].key < key) lo = mid + 1;
        else hi = mid;
    }
    return NULL;
}

static int glyph_advance(unsigned code, int scale)
{
    const native_glyph_t *known = native_glyph(code, scale);
    return known ? known->width : (code < 128 ? 10 : 17) * scale;
}

static const uint16_t *find_glyph(unsigned code)
{
    for (size_t i = 0; i < sizeof(glyphs) / sizeof(glyphs[0]); ++i) {
        if (glyphs[i].code == code) return glyphs[i].row;
    }
    size_t low = 0;
    size_t high = (quote_font_end - (const uint8_t *)quote_font_start) / sizeof(quote_glyph_t);
    while (low < high) {
        const size_t mid = low + (high - low) / 2;
        const quote_glyph_t *glyph = &quote_font_start[mid];
        if (glyph->code == code) return glyph->row;
        if (glyph->code < code) low = mid + 1;
        else high = mid;
    }
    return NULL;
}

static int text_width(const char *value)
{
    int width = 0;
    while (*value) width += next_code(&value) < 128 ? 10 : 17;
    return width;
}

static void text(int x, int y, const char *value, int scale, uint8_t color)
{
    while (*value) {
        unsigned code = next_code(&value);
        const int advance = glyph_advance(code, scale);
        const native_glyph_t *native = native_glyph(code, scale);
        if (native) {
            add((draw_op_t){.shape = NATIVE_GLYPH, .x = x, .y = y, .w = native->width,
                .h = native->height, .scale = native->stride, .color = color, .bits = native->bits});
            x += advance;
            continue;
        }
        const uint16_t *rows = find_glyph(code);
        if (rows) {
            add((draw_op_t){.shape = GLYPH, .x = x, .y = y, .w = 16 * scale,
                .h = 16 * scale, .scale = scale, .color = color, .bits = rows});
        }
        x += advance;
    }
}

#include "dashboard_layout.inc"

static void legacy_center(int x, int y, const char *value, int scale, uint8_t color)
{
    aligned(x, y + 8 * scale, value, scale, color, ALIGN_CENTER, false);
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
    strftime(date, sizeof(date), "%Y-%m-%d", &now);
    strftime(clock, sizeof(clock), "%H:%M", &now);
    header(date, INK_STRUCTURE, clock, INK_TEXT);
    snprintf(date, sizeof(date), "%02d", now.tm_mday);
    legacy_center(240, 125, date, 8, INK_TEXT);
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
        if (!native_glyph(code, 1) && !find_glyph(code)) return false;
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
        } else remove(QUOTE_BACKUP);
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

static quote_picker_t quote_state;
static bool quote_state_loaded;

static void quote_load_state(void)
{
    if (quote_state_loaded) return;
    nvs_handle_t handle;
    if (nvs_open("quotes", NVS_READONLY, &handle) == ESP_OK) {
        size_t size = sizeof(quote_state);
        if (nvs_get_blob(handle, "state_v1", &quote_state, &size) != ESP_OK ||
                size != sizeof(quote_state) || quote_state.magic != 0x51504b31 ||
                quote_state.count > QUOTE_PICK_MAX || quote_state.mode > 1)
            memset(&quote_state, 0, sizeof(quote_state));
        nvs_close(handle);
    }
    quote_state.magic = 0x51504b31;
    quote_state_loaded = true;
}

static esp_err_t quote_save_state(void)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open("quotes", NVS_READWRITE, &handle);
    if (err != ESP_OK) return err;
    err = nvs_set_blob(handle, "state_v1", &quote_state, sizeof(quote_state));
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    return err;
}

esp_err_t dashboard_quote_settings(int action, unsigned *mode, unsigned *used)
{
    if (!s_quote_lock) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(s_quote_lock, portMAX_DELAY);
    quote_load_state();
    esp_err_t err = ESP_OK;
    if (action >= 0) {
        quote_picker_t previous = quote_state;
        quote_state.count = 0;
        if (action < 2) quote_state.mode = action;
        err = quote_save_state();
        if (err != ESP_OK) quote_state = previous;
    }
    *mode = quote_state.mode;
    *used = quote_state.count;
    xSemaphoreGive(s_quote_lock);
    return err;
}

static uint32_t quote_hash(const char *value)
{
    uint32_t hash = 2166136261u;
    while (*value) hash = (hash ^ (unsigned char)*value++) * 16777619u;
    return hash ? hash : 1;
}

static bool sd_quote(size_t day, char *line, const char **fields)
{
    if (!tf_card_is_mounted()) return false;
    FILE *file = fopen(QUOTE_FILE, "r");
    if (!file) return false;
    static uint32_t ids[QUOTE_PICK_MAX];
    static long offsets[QUOTE_PICK_MAX];
    size_t count = 0;
    while (count < QUOTE_PICK_MAX) {
        long offset = ftell(file);
        if (offset < 0 || !fgets(line, QUOTE_LINE_BYTES, file)) break;
        size_t end = strcspn(line, "\r\n");
        if (!line[end] && !feof(file)) {
            int byte;
            while ((byte = fgetc(file)) != '\n' && byte != EOF) {}
            continue;
        }
        line[end] = 0;
        uint32_t id = quote_hash(line);
        if (!parse_quote(line, fields)) continue;
        size_t i = 0;
        while (i < count && ids[i] != id) ++i;
        if (i != count) continue;
        offsets[count] = offset;
        ids[count++] = id;
    }
    quote_load_state();
    const uint32_t before = quote_state.day;
    const uint32_t selected = quote_pick(&quote_state, ids, count, day, esp_random());
    if (before != quote_state.day && quote_save_state() != ESP_OK)
        ESP_LOGW("dashboard", "日签进度保存失败");
    size_t i = 0;
    while (i < count && ids[i] != selected) ++i;
    bool found = i < count && fseek(file, offsets[i], SEEK_SET) == 0 &&
        fgets(line, QUOTE_LINE_BYTES, file);
    fclose(file);
    if (!found) return false;
    line[strcspn(line, "\r\n")] = 0;
    return parse_quote(line, fields);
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

static void clipped_text(int x, int y, const char *value, int scale, int width, uint8_t color, align_t align)
{
    char line[224];
    const char *p = value, *end = value;
    int fit = 0;
    for (const char *scan = value; *scan;) fit += glyph_advance(next_code(&scan), scale);
    if (fit > width && scale > 1) --scale;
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
    if (day >= 0) snprintf(meta, sizeof(meta), "%02d/%02d %s", local->tm_mon + 1, local->tm_mday, weekdays[local->tm_wday]);
    header("日历日签", INK_ALERT, meta, INK_TEXT);
    if (day >= 0) {
        char date[32];
        strftime(date, sizeof(date), "%d", local);
        legacy_center(240, 130, date, 10, INK_TEXT);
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
        } else legacy_center(240, 318, "SD 卡暂无本年农历", 1, INK_ALERT);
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
        } else if (sd_quote(day < 0 ? 0 : date_index, saved, fields)) entry = fields;
        else {
            uint32_t ids[sizeof(quotes) / sizeof(quotes[0])];
            for (size_t i = 0; i < sizeof(ids) / sizeof(ids[0]); ++i) ids[i] = quote_hash(quotes[i][0]);
            quote_load_state();
            const uint32_t before = quote_state.day;
            const uint32_t selected = quote_pick(&quote_state, ids, sizeof(ids) / sizeof(ids[0]),
                day < 0 ? 0 : date_index, esp_random());
            if (before != quote_state.day) (void)quote_save_state();
            for (size_t i = 0; i < sizeof(ids) / sizeof(ids[0]); ++i)
                if (ids[i] == selected) { entry = quotes[i]; break; }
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

static uint8_t s_todo_bitmap[TODO_MAX_ITEMS * TODO_ROW_BYTES];

static void todo_layout(void)
{
    unsigned count = 0, done = 0, zoom = 100;
    char due[TODO_MAX_ITEMS][TODO_DUE_BYTES] = {0};
    const esp_err_t err = dashboard_todo_render_data(s_todo_bitmap, &count, &done, &zoom, due);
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
        const int text_height = TODO_TEXT_HEIGHT * zoom / 100;
        const int text_width = TODO_TEXT_WIDTH * zoom / 100;
        const int row_width = due[i][0] ? 240 : PAGE_RIGHT - 80;
        draw_op_t row = {.shape = BITMAP, .x = 80,
            .w = text_width < row_width ? text_width : row_width, .h = text_height, .scale = zoom,
            .color = checked ? INK_POSITIVE : INK_TEXT, .bits = s_todo_bitmap + i * TODO_ROW_BYTES};
        const ink_box_t bounds = ink_bounds(&row);
        row.y = y + 32 - (bounds.top + bounds.bottom) / 2;
        add(row);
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
    if (code == WEATHER_MISSING) {
        rect(x - r / 3, y, r * 2 / 3, 2, INK_STRUCTURE);
        return;
    }
    if (code == 0) {
        circle(x, y, r * 3 / 5, INK_SUN);
        const int t = r / 8 + 1, d = r * 3 / 4;
        rect(x - t / 2, y - r, t, r - d, INK_SUN);
        rect(x - t / 2, y + d, t, r - d, INK_SUN);
        rect(x - r, y - t / 2, r - d, t, INK_SUN);
        rect(x + d, y - t / 2, r - d, t, INK_SUN);
    } else {
        circle(x - r / 2, y, r / 3, INK_STRUCTURE);
        circle(x, y - r / 4, r / 2, INK_STRUCTURE);
        circle(x + r / 2, y, r / 3, INK_STRUCTURE);
        rect(x - r / 2, y, r, r / 3, INK_STRUCTURE);
        if (code >= 51) {
            for (int i = -1; i <= 1; ++i) {
                rect(x + i * (r / 2), y + r / 2, r / 8 + 1, r / 5 + 1, INK_STRUCTURE);
            }
        }
    }
}

static void reading(char *out, size_t size, int value, const char *suffix)
{
    if (value == WEATHER_MISSING) snprintf(out, size, "-");
    else snprintf(out, size, "%d%s", value, suffix);
}

static void weather_layout(void)
{
    const weather_data_t *w = dashboard_weather_data();
    struct tm local;
    const bool clock_valid = dashboard_local_time(&local);
    char line[64], a[14], b[14], clock[16] = "", cache[32] = "";
    if (clock_valid) strftime(clock, sizeof(clock), "%H:%M", &local);
    if (!dashboard_weather_ready()) {
        header("天气时钟", INK_STRUCTURE, clock, INK_TEXT);
        empty_state("天气数据未更新", "等待联网更新");
        return;
    }
    const uint8_t *name = dashboard_weather_name();
    if (name) {
        draw_op_t op = {.shape = BITMAP, .w = WEATHER_NAME_WIDTH,
            .h = WEATHER_NAME_HEIGHT, .color = INK_TEXT, .bits = name};
        const ink_box_t box = ink_bounds(&op);
        op.x = 44 - box.left;
        op.y = HEADER_CENTER - (box.top + box.bottom) / 2;
        add(op);
        rect(PAGE_LEFT, op.y + box.top, 5, box.bottom - box.top, INK_STRUCTURE);
    } else {
        const ink_box_t box = aligned(44, HEADER_CENTER, "扬州", 2, INK_TEXT, ALIGN_LEFT, false);
        rect(PAGE_LEFT, box.top, 5, box.bottom - box.top, INK_STRUCTURE);
    }
    snprintf(line, sizeof(line), "%04d-%02d-%02d", w->year, w->month, w->day);
    aligned(PAGE_RIGHT, HEADER_CENTER, line, 1, INK_TEXT, ALIGN_RIGHT, false);
    aligned(PAGE_LEFT, 92, clock, 2, INK_TEXT, ALIGN_LEFT, false);
    const unsigned weekday = (unsigned)w->weekday % 7;
    snprintf(line, sizeof(line), "%s · 数据 %02d:%02d", weekdays[weekday], w->hour, w->minute);
    aligned(PAGE_RIGHT, 92, line, 1, INK_TEXT, ALIGN_RIGHT, false);
    rect(PAGE_LEFT, 116, PAGE_WIDTH, 2, INK_STRUCTURE);
    if (!dashboard_weather_is_live()) {
        snprintf(cache, sizeof(cache), "CACHE %02d/%02d", w->month, w->day);
    }
    const bool is_today = clock_valid && local.tm_year + 1900 == w->year &&
        local.tm_mon + 1 == w->month && local.tm_mday == w->day;

    weather_icon(105, 214, 67, w->code);
    reading(line, sizeof(line), w->temperature, "");
    value_with_unit(302, 214, line, 7, w->temperature == WEATHER_MISSING ? "" : "°C", 3);
    legacy_center(302, 277, weather_label(w->code), 2, INK_TEXT);
    reading(a, sizeof(a), w->daily[0].low, "");
    reading(b, sizeof(b), w->daily[0].high, "");
    snprintf(line, sizeof(line), "%s ~ %s °C", a, b);
    legacy_center(302, 322, line, 2, INK_TEXT);

    rect(PAGE_LEFT, 368, PAGE_WIDTH, 2, INK_STRUCTURE);
    static const char *directions[] = {"北风","东北风","东风","东南风","南风","西南风","西风","西北风"};
    const char *labels[] = {"湿度", w->direction < 0 || w->direction > 360 ? "风速" :
        directions[((w->direction + 22) / 45) % 8], w->nmc ? "空气质量" : "US AQI"};
    const int values[] = {w->humidity, w->wind, w->aqi};
    const char *units[] = {"%", "m/s", ""};
    for (int i = 0; i < 3; ++i) {
        const int x = PAGE_LEFT + (2 * i + 1) * PAGE_WIDTH / 6;
        if (i) rect(PAGE_LEFT + i * PAGE_WIDTH / 3, 388, 2, 88, INK_STRUCTURE);
        aligned(x, 404, labels[i], 2, i == 2 && !w->nmc ? INK_TEXT : INK_STRUCTURE, ALIGN_CENTER, false);
        reading(line, sizeof(line), values[i], "");
        value_with_unit(x, 452, line, 2, values[i] == WEATHER_MISSING ? "" : units[i], 1);
        if (i == 2 && values[i] != WEATHER_MISSING)
            rect(x + 43, 448, 8, 8, values[i] <= 50 ? INK_POSITIVE : values[i] <= 100 ? INK_SUN : INK_ALERT);
    }
    rect(PAGE_LEFT, 492, PAGE_WIDTH, 2, INK_STRUCTURE);

    for (int i = 0; i < WEATHER_DAYS; ++i) {
        const int x = PAGE_LEFT + (2 * i + 1) * PAGE_WIDTH / (2 * WEATHER_DAYS);
        aligned(x, 520, i == 0 && is_today ? "今天" : weekdays[(weekday + i) % 7], 1, INK_TEXT, ALIGN_CENTER, false);
        weather_icon(x, 556, 16, w->daily[i].code);
        reading(a, sizeof(a), w->daily[i].low, "");
        reading(b, sizeof(b), w->daily[i].high, "");
        aligned(x, 592, b, 1, INK_TEXT, ALIGN_CENTER, false);
        aligned(x, 616, a, 1, INK_TEXT, ALIGN_CENTER, false);
        aligned(x, 640, weather_label(w->daily[i].code), 1, INK_TEXT, ALIGN_CENTER, false);
    }
    footer(cache, w->nmc ? "中央气象台" : "OPEN-METEO / CAMS");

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
    aligned(PAGE_RIGHT, 136, trip.date, 1, INK_TEXT, ALIGN_RIGHT, false);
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
    aligned(PAGE_RIGHT, 516, trip.arrival_date, 1, INK_TEXT, ALIGN_RIGHT, false);
    clipped_text(PAGE_LEFT, 548, trip.city, 1, PAGE_WIDTH, INK_TEXT, ALIGN_LEFT);

    page_trip_weather_t weather;
    if (page_trip_weather(&trip, &weather)) {
        weather_icon(75, 604, 34, weather.code);
        snprintf(line, sizeof(line), "%d ~ %d °C", weather.low, weather.high);
        text(134, 565, line, 3, INK_TEXT);
        if (weather.rain >= 0)
            snprintf(line, sizeof(line), "%s  降水 %d%%", weather_label(weather.code), weather.rain);
        else snprintf(line, sizeof(line), "%s", weather_label(weather.code));
        text(134, 626, line, 1, INK_TEXT);
        if (weather.rain >= 0) rect(408, 628, 8, 8, weather.rain >= 60 ? INK_ALERT : weather.rain >= 30 ? INK_SUN : INK_POSITIVE);
        footer(trip.arrival_date, "OPEN-METEO");
        if (!wifi_mgr_is_sta_up()) {
            snprintf(line, sizeof(line), "CACHE %s", weather.updated);
            aligned(PAGE_LEFT, 664, line, 1, INK_TEXT, ALIGN_LEFT, true);
        }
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
    snprintf(line, sizeof(line), "%d 年前", now->tm_year + 1900 - item.year);
    legacy_center(240, 287, line, 1, INK_ALERT);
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
    line[0] = 0;
    if (!wifi_mgr_is_sta_up() && item.fetched_at) {
        struct tm fetch_time;
        const time_t fetched = item.fetched_at;
        if (localtime_r(&fetched, &fetch_time)) {
            strftime(line, sizeof(line), "CACHE %Y-%m-%d", &fetch_time);
        }
    }
    footer(item.domestic_source ? "来源 接口盒子" : "来源 中文维基百科", line);
}

static bool ink(const draw_op_t *op, int dx, int dy)
{
    switch (op->shape) {
    case DASH: return dx % 14 < 8;
    case CIRCLE: {
        const int x = dx - op->scale, y = dy - op->scale;
        return x * x + y * y <= op->scale * op->scale;
    }
    case NATIVE_GLYPH:
        return (((const uint8_t *)op->bits)[dy * op->scale + dx / 8] >> (7 - dx % 8)) & 1;
    case GLYPH:
        return (((const uint16_t *)op->bits)[dy / op->scale] >> (15 - dx / op->scale)) & 1;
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
    s_count = 0;
    s_sent = 0;
    s_last_x = -1;
    int day = -1;
    if (mode == SCREEN_MODE_CALENDAR) calendar_layout();
    else if (mode == SCREEN_MODE_WEATHER) weather_layout();
    else if (mode == SCREEN_MODE_TODO) todo_layout();
    else if (mode == SCREEN_MODE_TRIP) trip_layout();
    else if (mode == SCREEN_MODE_QUOTE || mode == SCREEN_MODE_HISTORY) {
        struct tm local;
        day = quote_day(&local);
        if (mode == SCREEN_MODE_QUOTE) quote_layout(&local, day);
        else history_layout(&local, day);
    } else return ESP_ERR_INVALID_ARG;
    const int low = axp2101_low_battery_percent();
    if (low >= 0) {
        char message[28];
        snprintf(message, sizeof(message), "电量低 %d%%", low);
        aligned(PAGE_CENTER, 672, message, 1, INK_ALERT, ALIGN_CENTER, false);
    }
    const esp_err_t err = screen_driver_show_stream(read_frame, NULL);
    if (err == ESP_OK && (mode == SCREEN_MODE_QUOTE || mode == SCREEN_MODE_HISTORY)) {
        __atomic_store_n(&s_quote_day, day, __ATOMIC_RELAXED);
    }
    return err;
}
