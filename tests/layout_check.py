"""用固件的页面绘制函数生成 PNG，依赖 C 编译器及 Pillow。"""
import argparse
import os
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
MAIN = ROOT / "source/main"
DASH = MAIN / "dashboard"
OUT = ROOT / "docs/preview/layout"


def without_includes(content):
    return re.sub(r'^#include "[^"]+"\s*$', '', content, flags=re.M)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", nargs="+", default=["cc"])
    args = parser.parse_args()
    src = (DASH / "dashboard_draw.c").read_text(encoding="utf8")
    declarations = r"""
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <time.h>
#include <stdio.h>
#include <stdlib.h>
#define assert(condition) do {if (!(condition)) {fprintf(stderr, "%d: %s\n", __LINE__, #condition); exit(1);}} while (0)
#define localtime_r(input, output) (localtime(input) ? (*(output) = *localtime(input), (output)) : NULL)
#define SCREEN_WIDTH 480
#define SCREEN_HEIGHT 720
#define SCREEN_COLOR_BLACK 0
#define SCREEN_COLOR_WHITE 1
#define SCREEN_COLOR_YELLOW 2
#define SCREEN_COLOR_RED 3
#define SCREEN_COLOR_BLUE 5
#define SCREEN_COLOR_GREEN 6
#define ESP_OK 0
typedef int esp_err_t;
typedef int screen_mode_t;
typedef int SemaphoreHandle_t;
#define xSemaphoreTake(...) ((void)0)
#define xSemaphoreGive(...) ((void)0)
#define ESP_LOGI(...) ((void)0)
typedef struct {unsigned day;} quote_state_t;
static quote_state_t quote_state;
static int scenario;
static const struct tm sample = {.tm_year=126,.tm_mon=10,.tm_mday=28,.tm_wday=6,.tm_hour=19,.tm_min=18};
static unsigned esp_random(void) {return 1;}
static bool wifi_mgr_is_sta_up(void) {return false;}
"""
    declarations += without_includes((DASH / "dashboard.h").read_text(encoding="utf8"))
    declarations += without_includes((DASH / "page_data.h").read_text(encoding="utf8"))
    preamble, rest = src.split("void dashboard_quote_init(void)", 1)
    preamble = re.sub(r'^#include "(?!(?:glyphs|native_glyphs|dashboard_layout)[.])[^"]+"\s*$', '', preamble, flags=re.M)
    preamble = re.sub(r'^extern const (?:quote_glyph_t|uint8_t) quote_font_.*;$', '', preamble, flags=re.M)
    font = next(MAIN.rglob("quote_font.bin")).read_bytes()
    words = [int.from_bytes(font[i:i+2], "little") for i in range(0, len(font), 2)]
    rows = ["{%d,{%s}}" % (words[i], ",".join(str(n) for n in words[i+1:i+17]))
            for i in range(0, len(words), 17)]
    preamble = preamble.replace("static const uint16_t *find_glyph",
        "static const quote_glyph_t quote_font_start[] = {" + ",\n".join(rows) +
        "};\n#define quote_font_end ((const uint8_t *)(quote_font_start + sizeof(quote_font_start)/sizeof(*quote_font_start)))\n"
        "static const uint16_t *find_glyph")
    renderer = rest[rest.index("static void clipped_text"):rest.index("static uint8_t panel_pixel")]
    ui = (MAIN / "screen_ui/screen_ui.c").read_text(encoding="utf8")
    qr_render = ui[ui.index("#define FONT_W"):ui.index("static uint8_t qr_pair_byte")]
    qr_render += ui[ui.index("static void place_qr"):ui.index("static esp_err_t show_qr")]
    qr_render = (qr_render.replace("paint_column", "paint_qr_column")
                 .replace("s_stream", "qr_preview_stream"))
    qr = '#include "qrcode.h"\nstatic bool s_wifi_qr;\nstatic const char *s_wifi_status;\n' + qr_render
    with TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        unit = tmp / "layout.c"
        exe = tmp / ("layout.exe" if os.name == "nt" else "layout")
        harness = Path(__file__).with_suffix(".inc").read_text(encoding="utf-8-sig")
        unit.write_text(declarations + preamble + qr + harness + renderer +
                        "\nint main(void) {return preview();}\n", encoding="utf8")
        subprocess.run(args.cc + ["-std=c11", "-O2", "-I", str(DASH), "-I", str(MAIN / "qrcode"),
                                   str(unit), str(MAIN / "qrcode/qrcode.c"), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], cwd=tmp, check=True)
        OUT.mkdir(parents=True, exist_ok=True)
        # 通用设备近似色。个体面板的校准文件在设备上独立保存。
        palette = [20, 20, 20, 235, 234, 224, 240, 197, 47, 165, 43, 45,
                   0, 0, 0, 41, 77, 131, 65, 111, 69]
        for frame in sorted(tmp.glob("*.ids")):
            img = Image.frombytes("P", (480, 720), frame.read_bytes())
            img.putpalette(palette)
            img.convert("RGB").save(OUT / (frame.stem + ".png"))
            grid = img.convert("RGBA")
            layer = Image.new("RGBA", img.size)
            draw = ImageDraw.Draw(layer)
            for x in (28, 240, 451):
                draw.line((x, 0, x, 719), fill=(100, 100, 100, 100))
            for y in (28, 52, 84, 360, 691):
                draw.line((0, y, 479, y), fill=(100, 100, 100, 100))
            Image.alpha_composite(grid, layer).convert("RGB").save(OUT / (frame.stem + "-guides.png"))
        print("Layout checks passed. PNGs:", OUT)


if __name__ == "__main__":
    main()
