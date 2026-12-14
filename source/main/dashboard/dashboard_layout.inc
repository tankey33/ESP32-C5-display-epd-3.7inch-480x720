#include <assert.h>
/* 沿用流式绘制命令，主机和设备可共用相同的墨迹对齐逻辑。 */
static bool ink(const draw_op_t *op, int dx, int dy);

typedef struct { int left, top, right, bottom; } ink_box_t;

static ink_box_t ink_bounds(const draw_op_t *op)
{
    ink_box_t box = {op->w, op->h, 0, 0};
    for (int y = 0; y < op->h; ++y) {
        for (int x = 0; x < op->w; ++x) {
            if (!ink(op, x, y)) continue;
            if (x < box.left) box.left = x;
            if (y < box.top) box.top = y;
            if (x >= box.right) box.right = x + 1;
            if (y >= box.bottom) box.bottom = y + 1;
        }
    }
    return box;
}

static ink_box_t text_bounds(size_t first)
{
    ink_box_t total = {480, 720, -480, -720};
    for (size_t i = first; i < s_count; ++i) {
        const draw_op_t *op = &s_ops[i];
        const ink_box_t b = ink_bounds(op);
        if (b.right <= b.left) continue;
        if (op->x + b.left < total.left) total.left = op->x + b.left;
        if (op->y + b.top < total.top) total.top = op->y + b.top;
        if (op->x + b.right > total.right) total.right = op->x + b.right;
        if (op->y + b.bottom > total.bottom) total.bottom = op->y + b.bottom;
    }
    return total;
}

typedef enum { ALIGN_LEFT, ALIGN_CENTER, ALIGN_RIGHT } align_t;

/* 字形来源不同，墨迹测量与实际点阵绘制始终一致。 */
static ink_box_t aligned(int x, int y, const char *value, int scale,
                         uint8_t color, align_t align, bool baseline)
{
    const size_t first = s_count;
    text(0, 0, value, scale, color);
    ink_box_t b = text_bounds(first);
    if (b.right <= b.left) return (ink_box_t){x, y, x, y};
    const int dx = x - (align == ALIGN_LEFT ? b.left : align == ALIGN_RIGHT ?
                        b.right : (b.left + b.right) / 2);
    const int dy = y - (baseline ? b.bottom : (b.top + b.bottom) / 2);
    for (size_t i = first; i < s_count; ++i) {
        s_ops[i].x += dx;
        s_ops[i].y += dy;
    }
    return (ink_box_t){b.left + dx, b.top + dy, b.right + dx, b.bottom + dy};
}

/* 分区内的文本墨迹越界：调试断言，发布隐藏低优先级项。 */
static bool slot_text(int x,int y,const char *value,int style,uint8_t color,align_t align,bool baseline,
                      int left,int top,int right,int bottom)
{
    const size_t first=s_count;
    ink_box_t b=aligned(x,y,value,style,color,align,baseline);
    if(b.right<=b.left)return true;
    if(b.left>=left && b.top>=top && b.right<=right && b.bottom<=bottom)return true;
    s_count=first;
#ifdef HL_LAYOUT_DEBUG
    assert(!"文字超出语义槽位");
#endif
    ESP_LOGW("dashboard","文字超出语义槽位，已隐藏");
    return false;
}
static int s_low_percent=-1;
static dashboard_info_config_t s_info_config;
static int meta_right(void) {return s_low_percent>=0&&s_low_percent<=100?374:PAGE_RIGHT;}
static void battery_slot(void)
{
    if(s_low_percent<0)return;
    /* int 最坏需要 11 字符、百分号、NUL；同时过滤异常电量。 */
    if(s_low_percent>100)return;
    char value[16];snprintf(value,sizeof(value),"%d%%",s_low_percent);
    rect(382,44,19,15,INK_ALERT);rect(385,47,13,9,INK_PAPER);rect(401,48,3,7,INK_ALERT);
    rect(387,49,3,5,INK_ALERT);
    slot_text(PAGE_RIGHT,52,value,1,INK_ALERT,ALIGN_RIGHT,false,406,28,452,82);
}
static void header(const char *title, uint8_t accent, const char *meta, uint8_t color)
{
    const ink_box_t b = aligned(44, HEADER_CENTER, title, 2, INK_TEXT, ALIGN_LEFT, false);
    rect(PAGE_LEFT, b.top, 5, b.bottom - b.top, accent);
    slot_text(meta_right(),HEADER_CENTER,meta,1,color,ALIGN_RIGHT,false,b.right+8,28,meta_right(),82);
    battery_slot();
    rect(PAGE_LEFT, HEADER_RULE, PAGE_WIDTH, 2, accent);
}

static void footer(const char *warning, const char *source)
{
    /* 单行互斥：低电已在顶部，来源保留于后台；异常优先于可选署名。 */
    /* 数据署名有许可要求，始终保留短署名；开关只控制附加来源信息。 */
    slot_text(PAGE_LEFT,FOOTER_BASE,warning,1,INK_STRUCTURE,ALIGN_LEFT,true,28,662,source[0]?235:452,692);
    slot_text(PAGE_RIGHT,FOOTER_BASE,source,1,INK_TEXT,ALIGN_RIGHT,true,source[0]&&warning[0]?240:28,662,452,692);
}

static void empty_state(const char *title, const char *detail)
{
    aligned(PAGE_CENTER, 340, title, 2, INK_TEXT, ALIGN_CENTER, false);
    aligned(PAGE_CENTER, 384, detail, 1, INK_TEXT, ALIGN_CENTER, false);
}

static void value_with_unit(int x, int y, const char *value, int scale,
                            const char *unit, int unit_scale)
{
    const size_t first = s_count;
    const ink_box_t number = aligned(0, y, value, scale, INK_TEXT, ALIGN_LEFT, false);
    const ink_box_t suffix = aligned(number.right + 8, number.top + (int)hlf_size_for_style(unit_scale), unit, unit_scale,
                                    INK_TEXT, ALIGN_LEFT, true);
    const int dx = x - (unit[0] ? suffix.right : number.right) / 2;
    for (size_t i = first; i < s_count; ++i) s_ops[i].x += dx;
}
