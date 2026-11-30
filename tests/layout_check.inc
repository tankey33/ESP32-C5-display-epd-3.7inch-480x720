static void weather_layout(void);
static void todo_layout(void);
static void quote_layout(const struct tm *, int);
static void trip_layout(void);
static void history_layout(const struct tm *, int);
static void paint_line(int);
static uint8_t frame[480 * 720];

bool dashboard_local_time(struct tm *now) {*now = sample; return scenario != 1;}
bool dashboard_weather_ready(void) {return scenario != 1;}
bool dashboard_weather_is_live(void) {return false;}
const uint8_t *dashboard_weather_name(void) {return NULL;}
const weather_data_t *dashboard_weather_data(void)
{
    static weather_data_t weather = {.year=2026,.month=11,.day=28,.weekday=6,.hour=14,.minute=40,
        .code=2,.temperature=-12,.humidity=87,.wind=15,.direction=45,.aqi=54,.nmc=true,
        .daily={{2,-12,6},{61,1,7},{1,4,12},{0,5,14},{3,3,12},{95,4,10},{45,2,11}}};
    if (scenario == 2) weather.temperature = weather.wind = weather.aqi = WEATHER_MISSING;
    return &weather;
}
bool page_trip_get(const struct tm *date, page_trip_t *trip)
{
    (void)date;
    *trip = (page_trip_t){.date="2026-11-28",.arrival_date="2026-11-29",.depart="08:48",.arrive="13:36",
        .number="D2870",.from="扬州东",.to="烟台南",.gate="C21",.seat="二等座 14车 16A号",.city="烟台市",.note="地铁换乘"};
    if (scenario == 2) strcpy(trip->to, "超长目的地站点名称用于验证竖屏");
    return scenario != 1;
}
bool page_trip_weather(const page_trip_t *trip, page_trip_weather_t *weather)
{
    (void)trip;
    *weather = (page_trip_weather_t){.high=10,.low=-4,.rain=60,.code=61,.updated="2026-11-22"};
    return scenario != 2;
}
bool page_history_get(const struct tm *now, page_history_t *item)
{
    (void)now;
    *item = (page_history_t){.year=1963,.domestic_source=true,
        .text="达拉斯发生一起震惊世界的事件。此后，相关调查和公开资料持续受到关注。这一段文字也用于检查多行排版。"};
    return true;
}
bool page_lunar_get(const struct tm *now, page_lunar_t *lunar)
{
    (void)now;
    *lunar = (page_lunar_t){.lunar="十月二十",.yi="祭祀 纳采 出行",.ji="动土",.term="小雪"};
    return scenario != 2;
}
esp_err_t dashboard_todo_render_data(uint8_t *bitmap, unsigned *count, unsigned *done, unsigned *zoom,
    char due[TODO_MAX_ITEMS][TODO_DUE_BYTES])
{
    memset(bitmap, 0, TODO_MAX_ITEMS * TODO_ROW_BYTES);
    *count = scenario == 1 ? 0 : 5;
    *done = 2;
    *zoom = 100;
    for (unsigned row = 0; row < *count; ++row) {
        const uint16_t *glyph = find_glyph(0x4ECA);
        assert(glyph);
        for (unsigned col = 0; col < 5; ++col)
            for (unsigned y = 0; y < 16; ++y)
                for (unsigned x = 0; x < 16; ++x)
                    if (glyph[y] & (0x8000 >> x)) {
                        const unsigned bit = ((y + 4) * TODO_TEXT_WIDTH) + col * 18 + x;
                        bitmap[row * TODO_ROW_BYTES + bit / 8] |= 0x80 >> (bit % 8);
                    }
        strcpy(due[row], "2026-11-28T21:00");
    }
    return 0;
}
static bool parse_quote(char *s, const char **fields) {(void)s;(void)fields;return false;}
static bool sd_quote(size_t day, char *s, const char **fields) {(void)day;(void)s;(void)fields;return false;}
static void quote_load_state(void) {}
static esp_err_t quote_save_state(void) {return 0;}
static unsigned quote_hash(const char *s) {return (unsigned char)*s;}
static unsigned quote_pick(quote_state_t *state, const uint32_t *ids, size_t n, unsigned d, unsigned r)
{(void)state;(void)n;(void)d;(void)r;return ids[0];}

static void history_page(void) {history_layout(&sample, scenario == 1 ? -1 : 1);}
static void quote_page(void) {quote_layout(&sample, scenario == 1 ? -1 : 1);}
static void state_page(void) {empty_state("读取失败", "请在网页管理");}
static void verify_frame(bool header_expected)
{
    assert(s_count < sizeof(s_ops) / sizeof(*s_ops));
    int accent_top = 720, accent_bottom = 0, title_top = 720, title_bottom = 0;
    for (int y = 0; y < 720; ++y) for (int x = 0; x < 480; ++x) {
        if (frame[y*480+x] == INK_PAPER) continue;
        if (!(x >= 28 && x < 452 && y >= 28 && y < 692)) fprintf(stderr, "Pixel outside safe area at %d,%d\n", x, y);
        assert(x >= 28 && x < 452 && y >= 28 && y < 692);
        if (y >= HEADER_RULE) continue;
        if (x == PAGE_LEFT) {
            if (y < accent_top) accent_top = y;
            if (y > accent_bottom) accent_bottom = y;
        }
        if (x >= 44 && x < 250 && frame[y*480+x] == INK_TEXT) {
            if (y < title_top) title_top = y;
            if (y > title_bottom) title_bottom = y;
        }
    }
    if (header_expected) {
        assert(accent_bottom > accent_top);
        assert(title_top == accent_top && title_bottom == accent_bottom);
    }
}
static void save_frame(const char *path)
{
    FILE *out = fopen(path, "wb");
    assert(out && fwrite(frame, 1, sizeof(frame), out) == sizeof(frame));
    fclose(out);
}

static void qr_page(void)
{
    qr_stream_t *qr = &qr_preview_stream;
    s_wifi_qr = true;
    s_wifi_status = "Device hotspot";
    qr->title = "Device Wi-Fi";
    qr->url = "http://192.168.4.1";
    strcpy(saved_ssid, "HueLeaf-Setup");
    assert(qrcode_encode("WIFI:T:nopass;S:HueLeaf-Setup;;", qr->modules,
        sizeof(qr->modules), &qr->qr_size));
    place_qr(qr);
    for (int x = 0; x < 480; ++x) {
        paint_qr_column(qr, x);
        for (int y = 0; y < 720; ++y) frame[y*480+x] = qr->col[y];
    }
    verify_frame(false);
    for (int x = qr->origin_x; x < qr->origin_x + qr->qr_size * qr->scale; ++x) {
        assert(frame[(qr->origin_y - 4 * qr->scale)*480+x] == INK_PAPER);
        assert(frame[(qr->origin_y + (qr->qr_size + 4) * qr->scale - 1)*480+x] == INK_PAPER);
    }
    save_frame("wifi-setup.ids");
}

static int preview(void)
{
    const struct {const char *name; void (*layout)(void);} pages[] = {
        {"calendar",calendar_layout},{"weather",weather_layout},{"history",history_page},
        {"quote",quote_page},{"trip",trip_layout},{"todo",todo_layout},{"status",state_page},
    };
    s_width = 480; s_height = 720;
    for (size_t i = 0; i < sizeof(pages)/sizeof(*pages); ++i) for (scenario = 0; scenario < 3; ++scenario) {
        s_count = 0;
        pages[i].layout();
        for (int x = 0; x < 480; ++x) {
            paint_line(x);
            for (int y = 0; y < 720; ++y) frame[y*480+x] = s_column[y];
        }
        fprintf(stderr, "%s / %d\n", pages[i].name, scenario);
        verify_frame(strcmp(pages[i].name, "status") != 0);
        if (scenario && !strcmp(pages[i].name, "status")) continue;
        char path[64];
        snprintf(path, sizeof(path), "%s%s.ids", pages[i].name, scenario == 1 ? "-empty" : scenario == 2 ? "-edge" : "");
        save_frame(path);
    }
    qr_page();
    return 0;
}
