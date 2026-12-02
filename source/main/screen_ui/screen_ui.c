#include "screen_ui.h"
#include "pin_map.h"
#include "screen_rotation.h"

#include <string.h>
#include <stdio.h>
#include "esp_log.h"
#include "qrcode.h"
#include "screen_driver.h"
#include "wifi_mgr.h"
#include "native_font.h"

static const char *TAG = "screen_ui";
static bool s_wifi_qr;

typedef struct {
    uint8_t modules[QR_MAX_SIZE * QR_MAX_SIZE];
    int qr_size;
    int scale;
    int origin_x;
    int origin_y;
    const char *title;
    const char *url;
    size_t sent;
    int last_x;
    uint8_t col[SCREEN_HEIGHT];
} qr_stream_t;

/* Setup text and LAN QR share the same column buffer. Only the UI task uses it. */
static qr_stream_t s_stream;
static int ui_width=SCREEN_WIDTH, ui_height=SCREEN_HEIGHT;
static unsigned ui_rotation;
static char saved_title[48], saved_url[96], saved_ssid[48];

static unsigned ui_code(const char **input)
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

static void draw_text_row(uint8_t *col, int x, int y, const char *text, int style)
{
    unsigned size=style>=4?32:style>=3?28:20;
    int tw=0;
    for(const char *p=text;*p;)tw+=hlf_advance(ui_code(&p),size);
    if(tw>ui_width-56&&size>20){size=20;tw=0;for(const char *p=text;*p;)tw+=hlf_advance(ui_code(&p),size);}
    int pen=tw>ui_width-56?28:(ui_width-tw)/2,baseline=y+(int)(size*84+50)/100;
    for(const char *p=text;*p;){
        unsigned code=ui_code(&p);hlf_glyph_t g;
        if(!hlf_lookup(code,size,&g)&&!hlf_lookup(0x25a1,size,&g))continue;
        if(pen+g.advance>ui_width-28)break;
        int gx=x-pen-g.bearing_x;
        if(gx>=0&&gx<g.width){
            for(int gy=0;gy<g.height;++gy){int yy=baseline-g.bearing_y+gy;
                if(yy>=0&&yy<ui_height&&(g.bits[gy*g.stride+gx/8]&(128>>(gx%8))))col[yy]=SCREEN_COLOR_BLACK;}
        }
        pen+=g.advance;
    }
}

static uint8_t pixel_at(const qr_stream_t *s, int x, int y)
{
    int qr_pix = s->qr_size * s->scale;
    if (x >= s->origin_x && x < s->origin_x + qr_pix &&
        y >= s->origin_y && y < s->origin_y + qr_pix) {
        int mx = (x - s->origin_x) / s->scale;
        int my = (y - s->origin_y) / s->scale;
        if (s->modules[my * s->qr_size + mx]) {
            return SCREEN_COLOR_BLACK;
        }
    }
    return SCREEN_COLOR_WHITE;
}

static void paint_column(qr_stream_t *s, int x)
{
    memset(s->col, SCREEN_COLOR_WHITE, SCREEN_HEIGHT);
    if (s->qr_size == 0) {
        draw_text_row(s->col, x, ui_height / 2 - 64, "等待配网", 4);
        draw_text_row(s->col, x, ui_height / 2 - 8, "连接设备热点", 2);
        draw_text_row(s->col, x, ui_height / 2 + 24, s->url, 2);
        return;
    }
    for (int y = 0; y < ui_height; y++) {
        s->col[y] = pixel_at(s, x, y);
    }
    if (s->title) {
        draw_text_row(s->col, x, 36, s_wifi_qr?"设备配网":"打开后台", 3);
    }
    if (s_wifi_qr) {
        draw_text_row(s->col, x, 68, "扫码连接热点", 2);
        draw_text_row(s->col, x, ui_height - 110, saved_ssid, 2);
    }
    if (s->url) draw_text_row(s->col, x, ui_height - 78, s->url, 2);
    /* 正常网络状态不重复展示，地址和热点名保留。 */
}

static uint8_t qr_pair_byte(qr_stream_t *s, size_t pixel_index)
{
    int x = (int)(pixel_index / (SCREEN_HEIGHT / 2));
    int byte_in_col = (int)(pixel_index % (SCREEN_HEIGHT / 2));
    int y0 = byte_in_col * 2;
    /* 与网页 packIdsMirrored 一致：列优先写入时对 X 做镜像 */
    int xr, yr;
    screen_rotation_source_xy(ui_rotation, SCREEN_WIDTH-1-x, y0, &xr, &yr);
    if(xr!=s->last_x){paint_column(s,xr);s->last_x=xr;}
    uint8_t hi=s->col[yr];
    screen_rotation_source_xy(ui_rotation, SCREEN_WIDTH-1-x, y0+1, &xr, &yr);
    if(xr!=s->last_x){paint_column(s,xr);s->last_x=xr;}
    return (uint8_t)((hi<<4)|s->col[yr]);
}

static esp_err_t qr_read_cb(void *context, uint8_t *buffer, size_t capacity, size_t *received)
{
    qr_stream_t *s = context;
    size_t need = SCREEN_FRAME_BYTES - s->sent;
    size_t n = need > capacity ? capacity : need;
    for (size_t i = 0; i < n; ++i) {
        buffer[i] = qr_pair_byte(s, s->sent + i);
    }

    s->sent += n;
    *received = n;
    return ESP_OK;
}

/* 旋转后重新分配二维码区域，为标题、静区和连接信息留出空间。 */
static void place_qr(qr_stream_t *stream)
{
    if (!stream->qr_size) return;
    const int quiet = stream->qr_size + 8;
    const int available = ui_height - 192;
    const int max_width = ui_width - 56;
    int scale = (max_width < available ? max_width : available) / quiet;
    if (scale < 1) scale = 1;
    if (scale > 12) scale = 12;
    const int size = stream->qr_size * scale;
    stream->scale = scale;
    stream->origin_x = (ui_width - size) / 2;
    stream->origin_y = (ui_height - size) / 2;
}

static esp_err_t show_qr(const char *title, const char *url, const char *payload, bool wifi)
{
    int qr_size = 0;

    if (url == NULL || url[0] == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    ui_rotation = screen_rotation_get();
    screen_rotation_size(ui_rotation, &ui_width, &ui_height);
    memset(&s_stream, 0, sizeof(s_stream));
    if (!qrcode_encode(payload, s_stream.modules, (int)sizeof(s_stream.modules), &qr_size)) {
        ESP_LOGE(TAG, "QR encode failed for %s", url);
        return ESP_FAIL;
    }

    s_stream.qr_size = qr_size;
    place_qr(&s_stream);
    snprintf(saved_title, sizeof(saved_title), "%s", title ? title : "");
    s_stream.title = saved_title;
    snprintf(saved_url, sizeof(saved_url), "%s", url);
    s_stream.url = saved_url;
    s_stream.sent = 0;
    s_stream.last_x = -1;
    s_wifi_qr = wifi;

    ESP_LOGI(TAG, "QR %s  modules=%d scale=%d", url, qr_size, s_stream.scale);
    screen_rotation_note_external();
    esp_err_t err = screen_driver_show_stream(qr_read_cb, &s_stream);

    if (err == ESP_OK) screen_rotation_note_ui();
    return err;
}

esp_err_t screen_ui_show_link_qr(const char *title, const char *url)
{
    return show_qr(title, url, url, false);
}

esp_err_t screen_ui_show_wifi_qr(const char *ssid, const char *url)
{
    char payload[72];
    snprintf(payload, sizeof(payload), "WIFI:T:nopass;S:%s;;", ssid);
    snprintf(saved_ssid, sizeof(saved_ssid), "%s", ssid);
    return show_qr("Device Wi-Fi", url, payload, true);
}

esp_err_t screen_ui_show_setup(const char *url)
{
    if (url == NULL || url[0] == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    ui_rotation = screen_rotation_get();
    screen_rotation_size(ui_rotation, &ui_width, &ui_height);
    memset(&s_stream, 0, sizeof(s_stream));
    s_wifi_qr = false;
    snprintf(saved_url, sizeof(saved_url), "%s", url);
    s_stream.url = saved_url;
    s_stream.last_x = -1;
    ESP_LOGI(TAG, "setup text %s", url);
    screen_rotation_note_external();
    esp_err_t err = screen_driver_show_stream(qr_read_cb, &s_stream);

    if (err == ESP_OK) screen_rotation_note_ui();
    return err;
}

esp_err_t screen_ui_redraw_rotation(unsigned rotation)
{
    ui_rotation = rotation;
    screen_rotation_size(rotation, &ui_width, &ui_height);
    place_qr(&s_stream);
    s_stream.sent = 0;
    s_stream.last_x = -1;
    return screen_driver_show_stream(qr_read_cb, &s_stream);
}
