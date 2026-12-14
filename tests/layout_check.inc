static void weather_layout(void);
static void todo_layout(void);
static void quote_layout(const struct tm *, int);
static void trip_layout(void);
static void history_layout(const struct tm *, int);
static void paint_line(int);
static uint8_t frame[480 * 720];

static bool countdown_example;
bool dashboard_local_time(struct tm *now) {*now = sample; if(countdown_example)*now=(struct tm){.tm_year=126,.tm_mon=11,.tm_mday=14,.tm_wday=1}; return scenario != 1;}
bool dashboard_weather_ready(void) {return scenario != 1;}
bool dashboard_weather_is_live(void) {return false;}
uint32_t dashboard_weather_fetched_at(void) {struct tm t=sample;return (uint32_t)mktime(&t)-7*3600;}
bool dashboard_weather_stale(const struct tm *now,unsigned h) {(void)now;(void)h;return scenario==3||scenario==4;}

const uint8_t *dashboard_weather_name(void) {
    static uint8_t name[WEATHER_NAME_BYTES];
    if(scenario!=4)return NULL;
    /* 192×32 满宽标题压力，真实城市位图由原有后台生成。 */
    memset(name,0,sizeof(name));
    int pen=0;
    for(const char *p="中华人民共和国扬州市";*p;){hlf_glyph_t g;unsigned code=next_code(&p);if(!hlf_lookup(code,20,&g))continue;
        for(int y=0;y<g.height;++y)for(int x=0;x<g.width;++x)if(g.bits[y*g.stride+x/8]&(128>>(x%8))){int xx=pen+g.bearing_x+x,yy=24-g.bearing_y+y;
            if(xx>=0&&xx<WEATHER_NAME_WIDTH&&yy>=0&&yy<WEATHER_NAME_HEIGHT)name[(yy*WEATHER_NAME_WIDTH+xx)/8]|=128>>(xx%8);}
        pen+=g.advance;
    } return name;
}
const weather_data_t *dashboard_weather_data(void)
{
    static weather_data_t weather; weather = (weather_data_t) {.year=2026,.month=11,.day=28,.weekday=6,.hour=14,.minute=40,
        .code=2,.temperature=-12,.humidity=87,.wind=15,.direction=45,.aqi=54,.nmc=true,
        .daily={{2,-12,6},{61,1,7},{1,4,12},{0,5,14},{3,3,12},{95,4,10},{45,2,11}}};
    if (scenario == 2) weather.temperature = weather.wind = weather.aqi = WEATHER_MISSING;
    if (scenario == 4) {weather.humidity=100;weather.wind=99;weather.aqi=500;weather.nmc=false;}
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
    char due[TODO_MAX_ITEMS][TODO_DUE_BYTES], char labels[TODO_MAX_ITEMS][TODO_LABEL_BYTES])
{
    (void)bitmap;
    *count = scenario == 1 ? 0 : 5;
    *done = 2;
    *zoom = 100;
    for (unsigned row = 0; row < *count; ++row) {
        strcpy(labels[row], scenario == 2 ? "今天的待办事项较长需要裁剪" : "今天的待办事项");
        strcpy(due[row], "2026-11-28T21:00");
    }
    return 0;
}
static bool parse_quote(char *s, const char **fields) {(void)s;(void)fields;return false;}
static bool select_quote(unsigned day,char *line,const char **fields){(void)day;(void)line;for(int i=0;i<QUOTE_FIELDS;++i)fields[i]=quotes[0][i];return true;}

unsigned page_countdown_rows(const struct tm *now,page_countdown_t rows[COUNTDOWN_MAX_ROWS],bool *holidays)
{
    (void)now;*holidays=false;
    if(scenario==1)return 0;
    static const char *names[]={"周末","项目纪念日","元旦","生日","春节","清明节"};
    static const char *dates[]={"2026-12-19","2026-12-23","2027-01-01","2027-01-05","2027-02-05","2027-04-03"};
    static const int days[]={5,9,18,22,53,110};
    static const int kinds[]={0,1,2,1,2,2}, duration[]={0,0,3,0,9,3};
    const unsigned n=scenario==3?2:6;
    for(unsigned i=0;i<n;i++){
        rows[i]=(page_countdown_t){.days=days[i],.lead=i==0?5:30,.progress=i==0||days[i]>30?0:(30-days[i])*100/30,.kind=kinds[i],.milestone=i==1?4:i==3?26:0,.age=i==3,.holiday_days=duration[i],.highlight=true,.grouped=scenario==4};
        if(scenario==3){rows[i].days=(int)i;rows[i].progress=i==0?100:85;rows[i].kind=i==0?1:3;}
        if(scenario==4&&i==5){rows[i].days=26680;rows[i].kind=4;}
        strcpy(rows[i].name,scenario==2||scenario==4?"非常长的自定义纪念日名称用于排版":scenario==3?(i==0?"生日":"发薪日"):names[i]);
        strcpy(rows[i].date,scenario==3?(i==0?"2026-12-14":"2026-12-15"):dates[i]);
    }
    return n;
}
static void countdown_layout(void);
static void countdown_page(void){countdown_example=true;countdown_layout();countdown_example=false;}
static void history_page(void) {history_layout(&sample, scenario == 1 ? -1 : 1);}
static void quote_page(void) {quote_layout(&sample, scenario == 1 ? -1 : 1);}
static void state_page(void) {header("状态",INK_STRUCTURE,"",INK_TEXT);empty_state("读取失败", "请在网页管理");}
static bool countdown_full_bleed;
static void verify_frame(bool header_expected)
{
    assert(s_count < sizeof(s_ops) / sizeof(*s_ops));
    int accent_top = 720, accent_bottom = 0, title_top = 720, title_bottom = 0;
    for (int y = 0; y < 720; ++y) for (int x = 0; x < 480; ++x) {
        if (frame[y*480+x] == INK_PAPER) continue;
        if(countdown_full_bleed)continue;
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
        {"quote",quote_page},{"trip",trip_layout},{"todo",todo_layout},{"status",state_page},{"countdown",countdown_page},
    };
    s_width = 480; s_height = 720;
    for (size_t i = 0; i < sizeof(pages)/sizeof(*pages); ++i) for (scenario = 0; scenario < 5; ++scenario) {
        s_count = 0;
        s_info_config=(dashboard_info_config_t){.cache_hours=6,.low_battery=15,.forecast_days=scenario==4?7:6,.source=scenario==4,.include_today=scenario==4,.weather_text=scenario==4};
        s_low_percent=scenario==4?1:-1;
        pages[i].layout();
        /* 非刻意叠放的文字墨迹不能交叉；背景、图标及胶囊叠层除外。 */
        for(size_t a=0;a<s_count;++a)for(size_t b=a+1;b<s_count;++b){
            const draw_op_t *x=&s_ops[a],*y=&s_ops[b];if(x->shape!=NATIVE_GLYPH||y->shape!=NATIVE_GLYPH)continue;
            int l=x->x>y->x?x->x:y->x,t=x->y>y->y?x->y:y->y,r=x->x+x->w<y->x+y->w?x->x+x->w:y->x+y->w,bt=x->y+x->h<y->y+y->h?x->y+x->h:y->y+y->h;
            for(int py=t;py<bt;++py)for(int px=l;px<r;++px)if(ink(x,px-x->x,py-x->y)&&ink(y,px-y->x,py-y->y)){fprintf(stderr,"text collision %s/%d at %d,%d\n",pages[i].name,scenario,px,py);assert(false);}
        }
        if(!strcmp(pages[i].name,"weather")&&scenario!=1){
            int label[3]={0},number[3]={0},base[3]={0},tops[3]={720,720,720};
            for(size_t k=0;k<s_count;++k){const draw_op_t *op=&s_ops[k];
                if(op->shape!=NATIVE_GLYPH)continue;
                ink_box_t b=ink_bounds(op);int left=op->x+b.left,right=op->x+b.right,top=op->y+b.top,bottom=op->y+b.bottom;
                if(top>=365&&bottom<=478){int c=(left-PAGE_LEFT)*3/PAGE_WIDTH;assert(c>=0&&c<3);assert(right<=PAGE_LEFT+(c+1)*PAGE_WIDTH/3);
                    if(top>=365&&bottom<=410){assert(op->color==INK_STRUCTURE);label[c]++;}
                    if(top>=410&&bottom<=438){assert(op->color==INK_TEXT);number[c]++;if(bottom>base[c])base[c]=bottom;if(top<tops[c])tops[c]=top;}
                }
                if(top>=662)assert(bottom<=692);
            }
            for(int c=0;c<3;c++){assert(label[c]>0&&number[c]>0);assert(base[c]==438);}
        }
        if(!strcmp(pages[i].name,"countdown"))for(size_t k=0;k<s_count;k++){const draw_op_t *op=&s_ops[k];assert(op->x>=0&&op->y>=0&&op->x+op->w<=480&&op->y+op->h<=720);}
        for (int x = 0; x < 480; ++x) {
            paint_line(x);
            for (int y = 0; y < 720; ++y) frame[y*480+x] = s_column[y];
        }
        fprintf(stderr, "%s / %d: %zu ops\n", pages[i].name, scenario,s_count);
        countdown_full_bleed=!strcmp(pages[i].name,"countdown");verify_frame(!countdown_full_bleed);countdown_full_bleed=false;

        char path[64];
        snprintf(path, sizeof(path), "%s%s.ids", pages[i].name, scenario == 1 ? "-empty" : scenario == 2 ? "-edge" : scenario==3?"-stale":scenario==4?"-worst":"");
        save_frame(path);
    }
    qr_page();
    return 0;
}
