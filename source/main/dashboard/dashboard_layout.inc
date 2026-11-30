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

static void header(const char *title, uint8_t accent, const char *meta, uint8_t color)
{
    const ink_box_t b = aligned(44, HEADER_CENTER, title, 2, INK_TEXT, ALIGN_LEFT, false);
    rect(PAGE_LEFT, b.top, 5, b.bottom - b.top, accent);
    aligned(PAGE_RIGHT, HEADER_CENTER, meta, 1, color, ALIGN_RIGHT, false);
    rect(PAGE_LEFT, HEADER_RULE, PAGE_WIDTH, 2, accent);
}

static void footer(const char *left, const char *right)
{
    aligned(PAGE_LEFT, FOOTER_BASE, left, 1, INK_TEXT, ALIGN_LEFT, true);
    aligned(PAGE_RIGHT, FOOTER_BASE, right, 1, INK_TEXT, ALIGN_RIGHT, true);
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
    const ink_box_t suffix = aligned(number.right + 8, number.bottom, unit, unit_scale,
                                    INK_TEXT, ALIGN_LEFT, true);
    const int dx = x - (unit[0] ? suffix.right : number.right) / 2;
    for (size_t i = first; i < s_count; ++i) s_ops[i].x += dx;
}
