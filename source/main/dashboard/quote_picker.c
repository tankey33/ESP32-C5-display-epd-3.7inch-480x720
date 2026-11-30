#include "quote_picker.h"
#include <string.h>

static int has(const uint32_t *ids, size_t n, uint32_t id)
{
    for (size_t i = 0; i < n; ++i) if (ids[i] == id) return 1;
    return 0;
}

uint32_t quote_pick(quote_picker_t *s, const uint32_t *ids, size_t n, uint32_t day, uint32_t random)
{
    if (!n || n > QUOTE_PICK_MAX) return 0;
    if (!day || (s->day && day <= s->day)) return has(ids, n, s->last) ? s->last : ids[0];
    size_t index = 0;
    if (!s->mode) {
        for (size_t i = 0; i < n; ++i)
            if (ids[i] == s->last) { index = (i + 1) % n; break; }
    } else {
        size_t kept = 0;
        for (size_t i = 0; i < s->count; ++i)
            if (has(ids, n, s->used[i])) s->used[kept++] = s->used[i];
        s->count = kept == n ? 0 : kept;
        size_t candidates[QUOTE_PICK_MAX], count = 0;
        // 优先排除最近六条；剩余候选不足时优先遵守整轮不重复。
        for (int recent = n >= 7 ? 6 : 1; recent >= 0 && !count; --recent) {
            for (size_t i = 0; i < n; ++i)
                if (!has(s->used, s->count, ids[i]) && !has(s->recent, recent, ids[i]))
                    candidates[count++] = i;
        }
        if (count) index = candidates[random % count];
        s->used[s->count++] = ids[index];
    }
    memmove(s->recent + 1, s->recent, 5 * sizeof(uint32_t));
    s->recent[0] = s->last = ids[index];
    s->day = day;
    return s->last;
}
