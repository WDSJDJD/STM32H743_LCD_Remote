#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
lvgl_font_gen.py —— 为 LVGL v9 生成中文字体（lv_font_fmt_txt 格式，4bpp）

为什么要自己生成：
    LVGL 内置的中文字体（lv_font_source_han_sans_sc_*_cjk）只含约 1400 个字，
    「关 / 开 / 板 / 滑 / 试 / 刷」这些常用字都不在里面，会显示成方块。
    本脚本只把你界面上真正用到的字打进字体，体积小、字全。

用法：
    python lvgl_font_gen.py                     # 用默认配置
    python lvgl_font_gen.py --size 20           # 生成 20px
    python lvgl_font_gen.py --list-fonts        # 看看系统里有哪些中文字体
    python lvgl_font_gen.py --chars "确定取消设置" --name my_font

字符来源（三者合并，自动去重）：
    1. ASCII 32~126              （始终包含）
    2. --scan 指定的源文件/目录   （默认：..\\USER 和 ..\\sim，自动提取所有非 ASCII 字符）
    3. --chars / --chars-file    （手工补充）

输出：
    <输出目录>/lv_font_<名字>_<字号>.c   —— 直接加进 Keil 工程即可

依赖：Pillow
"""

import argparse
import os
import re
import sys
from collections import OrderedDict

try:
    from PIL import ImageFont
except ImportError:
    sys.exit("需要 Pillow：pip install Pillow")


# --------------------------------------------------------------------------
# 找到一块合适的中文字体
# --------------------------------------------------------------------------
FONT_CANDIDATES = [
    (r"C:\Windows\Fonts\msyh.ttc", 0, "微软雅黑"),
    (r"C:\Windows\Fonts\msyhbd.ttc", 0, "微软雅黑 Bold"),
    (r"C:\Windows\Fonts\msyhl.ttc", 0, "微软雅黑 Light"),
    (r"C:\Windows\Fonts\Deng.ttf", 0, "等线"),
    (r"C:\Windows\Fonts\simhei.ttf", 0, "黑体"),
    (r"C:\Windows\Fonts\simsun.ttc", 0, "宋体"),
    (r"C:\Windows\Fonts\SourceHanSansSC-Regular.otf", 0, "思源黑体"),
]


def list_system_fonts():
    print("候选中文字体：")
    for path, idx, name in FONT_CANDIDATES:
        ok = "存在" if os.path.isfile(path) else "—— 没有"
        print("  %-52s %-16s %s" % (path, name, ok))


def pick_font():
    for path, idx, name in FONT_CANDIDATES:
        if os.path.isfile(path):
            return path, idx, name
    sys.exit("没找到可用的中文字体，请用 --font 指定一个 .ttf/.ttc/.otf")


# --------------------------------------------------------------------------
# 收集字符
# --------------------------------------------------------------------------
def collect_from_text(text, into):
    for ch in text:
        o = ord(ch)
        if o >= 0x20 and o != 0x7F:      # 跳过控制字符
            into.add(o)


def collect_from_path(path, into):
    if os.path.isfile(path):
        files = [path]
    elif os.path.isdir(path):
        files = []
        for root, _dirs, names in os.walk(path):
            for n in names:
                if os.path.splitext(n)[1].lower() in (".c", ".h", ".cpp", ".hpp", ".txt", ".md"):
                    files.append(os.path.join(root, n))
    else:
        print("  警告：找不到 %s，跳过" % path)
        return 0

    got = set()
    for f in files:
        for enc in ("utf-8-sig", "utf-8", "gbk", "latin-1"):
            try:
                with open(f, "r", encoding=enc) as fp:
                    collect_from_text(fp.read(), got)
                break
            except (UnicodeDecodeError, LookupError):
                continue
    into |= got
    return len(files)


# --------------------------------------------------------------------------
# 渲染 & 打包
# --------------------------------------------------------------------------
def render_glyph(font, cp):
    """返回 (bitmap_bytes, adv_w, box_w, box_h, ofs_x, ofs_y)，字形为空返回 None"""
    ch = chr(cp)

    # anchor='ls' = left / baseline，这样 offset 直接相对基线，y 向下为正
    mask, (ox, oy) = font.getmask2(ch, mode="L", anchor="ls")
    w, h = mask.size

    if w == 0 or h == 0:
        adv = font.getlength(ch)
        return b"", int(round(adv * 16)), 0, 0, 0, 0

    # 注意：getmask2 返回的是 ImagingCore，既没有 getdata() 也没有 tobytes()，
    #       只能逐像素用 getpixel() 取。（convert() 也仍然返回 ImagingCore）
    px = [mask.getpixel((x, y)) for y in range(h) for x in range(w)]

    # 8bit -> 4bit
    nib = [(v * 15 + 127) // 255 for v in px]

    # 按位紧 packed（stride = 0）：先左后右，高半字节在前，跨行连续
    out = bytearray()
    i = 0
    while i < len(nib):
        hi = nib[i]
        lo = nib[i + 1] if i + 1 < len(nib) else 0
        out.append(((hi & 0xF) << 4) | (lo & 0xF))
        i += 2

    adv_w = int(round(font.getlength(ch) * 16))       # 8.4 定点
    ofs_x = ox
    ofs_y = -(oy + h)                                 # 相对基线，向上为正

    return bytes(out), adv_w, w, h, ofs_x, ofs_y


def fmt_bytes(data, per_line=16, indent="    "):
    lines = []
    for i in range(0, len(data), per_line):
        chunk = data[i:i + per_line]
        lines.append(indent + "".join("0x%02x, " % b for b in chunk).rstrip())
    return "\n".join(lines)


def fmt_u16_list(vals, per_line=12, indent="    "):
    lines = []
    for i in range(0, len(vals), per_line):
        chunk = vals[i:i + per_line]
        lines.append(indent + "".join("%d, " % v for v in chunk).rstrip())
    return "\n".join(lines)


# --------------------------------------------------------------------------
def main():
    ap = argparse.ArgumentParser(description="为 LVGL v9 生成 4bpp 中文字体")
    ap.add_argument("--font", help="字体文件 .ttf/.ttc/.otf")
    ap.add_argument("--font-index", type=int, default=0, help="ttc 里的第几个字体（默认 0）")
    ap.add_argument("--size", type=int, default=16, help="字号像素（默认 16）")
    ap.add_argument("--name", default="ui", help="字体名（默认 ui），影响符号名与文件名")
    ap.add_argument("--out-dir", default=".", help="输出目录（默认当前目录）")
    ap.add_argument("--scan", nargs="*", help="扫描这些文件/目录，自动提取用到的字符")
    ap.add_argument("--chars", default="", help="额外补充的字符")
    ap.add_argument("--chars-file", help="额外的字符文件（整个文件内容都算字符）")
    ap.add_argument("--list-fonts", action="store_true", help="列出候选字体后退出")
    ap.add_argument("--no-ascii", action="store_true", help="不自动加入 ASCII 32~126")
    args = ap.parse_args()

    if args.list_fonts:
        list_system_fonts()
        return

    font_path = args.font
    font_idx = args.font_index
    font_name = "指定字体"
    if not font_path:
        font_path, font_idx, font_name = pick_font()

    if not os.path.isfile(font_path):
        sys.exit("字体文件不存在：%s" % font_path)

    print("字体  : %s (index %d, %s)" % (font_path, font_idx, font_name))
    print("字号  : %d px" % args.size)

    # ---- 收集字符 ----
    cps = set()
    if not args.no_ascii:
        cps.update(range(0x20, 0x7F))

    scan_dirs = args.scan
    if scan_dirs is None:
        here = os.path.dirname(os.path.abspath(__file__))
        proj = os.path.dirname(here)
        scan_dirs = [os.path.join(proj, "USER"), os.path.join(proj, "sim")]

    for s in scan_dirs:
        n = collect_from_path(s, cps)
        print("扫描  : %-40s %d 个文件" % (s, n))

    if args.chars:
        collect_from_text(args.chars, cps)
    if args.chars_file and os.path.isfile(args.chars_file):
        with open(args.chars_file, "r", encoding="utf-8-sig") as f:
            collect_from_text(f.read(), cps)
        print("补充  : %s" % args.chars_file)

    # 去重排序；LVGL 的 unicode_list 是 uint16，所以只支持 BMP
    cps = sorted(c for c in cps if c <= 0xFFFF)
    print("字符数: %d" % len(cps))

    # ---- 加载字体 ----
    try:
        font = ImageFont.truetype(font_path, args.size, index=font_idx)
    except Exception as e:
        sys.exit("加载字体失败：%s" % e)

    ascent, descent = font.getmetrics()
    line_height = ascent + descent
    base_line = descent
    print("度量  : ascent=%d descent=%d -> line_height=%d base_line=%d"
          % (ascent, descent, line_height, base_line))

    # ---- 渲染 ----
    bitmap = bytearray()
    dscs = []           # (bitmap_index, adv_w, box_w, box_h, ofs_x, ofs_y)
    ascii_cps = [c for c in cps if 0x20 <= c <= 0x7E]
    other_cps = [c for c in cps if not (0x20 <= c <= 0x7E)]

    # 1) 保留字形 id 0（LVGL 约定）
    dscs.append((0, 0, 0, 0, 0, 0))

    missing = []
    order = ascii_cps + other_cps
    for cp in order:
        try:
            data, adv_w, w, h, ox, oy = render_glyph(font, cp)
        except Exception:
            data, adv_w, w, h, ox, oy = b"", 0, 0, 0, 0, 0
            missing.append(cp)
        if w == 0 or h == 0:
            if cp not in missing:
                missing.append(cp)
        dscs.append((len(bitmap), adv_w, w, h, ox, oy))
        bitmap += data

    n_glyphs = len(dscs)
    print("字形  : %d 个（含 id0），位图 %d 字节 (%.1f KB)"
          % (n_glyphs, len(bitmap), len(bitmap) / 1024.0))

    if missing:
        show = "".join(chr(c) for c in missing[:40])
        print("注意  : %d 个字符该字体渲染为空（多半字体里没有）：%s" % (len(missing), show))

    # ---- 生成 cmap ----
    # cmap0: ASCII 32..126 -> glyph id 1..95
    # cmap1: 其余字符 -> SPARSE_TINY
    glyph_id_start_1 = 1 + len(ascii_cps)
    cmaps_src = []
    cmaps_src.append(
        "    { .range_start = 32, .range_length = %d, .glyph_id_start = 1,\n"
        "      .unicode_list = NULL, .glyph_id_ofs_list = NULL, .list_length = 0,\n"
        "      .type = LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY },"
        % len(ascii_cps)
    )

    if other_cps:
        rstart = other_cps[0]
        rlen = other_cps[-1] - rstart + 1
        if rlen > 0xFFFF:
            sys.exit("字符范围太宽（%d），请缩小字符集" % rlen)
        offsets = [c - rstart for c in other_cps]
        if max(offsets) > 0xFFFF:
            sys.exit("码点跨度超过 uint16，请把最靠前的字符往中间挪")
        cmaps_src.append(
            "    { .range_start = %d, .range_length = %d, .glyph_id_start = %d,\n"
            "      .unicode_list = unicode_list_1, .glyph_id_ofs_list = NULL,\n"
            "      .list_length = %d, .type = LV_FONT_FMT_TXT_CMAP_SPARSE_TINY },"
            % (rstart, rlen, glyph_id_start_1, len(other_cps))
        )
        unicode_list_src = "static const uint16_t unicode_list_1[] = {\n%s\n};\n" % fmt_u16_list(offsets)
    else:
        unicode_list_src = ""

    # ---- 输出 C 文件 ----
    sym = "lv_font_%s_%d" % (args.name, args.size)
    guard = "LV_FONT_%s_%d" % (args.name.upper(), args.size)

    dsc_lines = []
    for i, (bi, aw, bw, bh, ox, oy) in enumerate(dscs):
        tag = " /* id = %d reserved */" % i if i == 0 else ""
        dsc_lines.append(
            "    {.bitmap_index = %d, .adv_w = %d, .box_w = %d, .box_h = %d, .ofs_x = %d, .ofs_y = %d},%s"
            % (bi, aw, bw, bh, ox, oy, tag)
        )

    c_src = """/**
 * @file    %(file)s
 * @brief   LVGL v9 字体（4bpp），由 tools/lvgl_font_gen.py 自动生成，请勿手改。
 *
 *  来源字体 : %(fpath)s
 *  字号     : %(size)d px      line_height = %(lh)d   base_line = %(bl)d
 *  字符数   : %(nch)d          字形数 = %(nglyph)d
 *  位图体积 : %(bsize)d 字节
 *
 *  重新生成：
 *      python tools/lvgl_font_gen.py
 *  想多加字就往 tools/font_chars.txt 里写，或者改 --chars。
 */

#ifdef LV_LVGL_H_INCLUDE_SIMPLE
    #include "lvgl.h"
#else
    #include "lvgl.h"
#endif

/*----------------
 *    BITMAPS
 *----------------*/
static const uint8_t glyph_bitmap[] = {
%(bitmap)s
};

/*-------------------------
 *  GLYPH DESCRIPTIONS
 *-------------------------*/
static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc[] = {
%(dsc)s
};

/*---------------------
 *  CHARACTER MAPPING
 *---------------------*/
%(unilist)s
static const lv_font_fmt_txt_cmap_t cmaps[] = {
%(cmaps)s
};

/*---------------------
 *  FONT DESCRIPTOR
 *---------------------*/
static const lv_font_fmt_txt_dsc_t font_dsc = {
    .glyph_bitmap = glyph_bitmap,
    .glyph_dsc = glyph_dsc,
    .cmaps = cmaps,
    .kern_dsc = NULL,
    .kern_scale = 0,
    .cmap_num = %(ncmap)d,
    .bpp = 4,
    .kern_classes = 0,
    .bitmap_format = 0,
};

/*-----------------
 *  PUBLIC FONT
 *-----------------*/
const lv_font_t %(sym)s = {
    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt,
    .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,
    .line_height = %(lh)d,
    .base_line = %(bl)d,
    .subpx = LV_FONT_SUBPX_NONE,
    .underline_position = %(up)d,
    .underline_thickness = %(ut)d,
    .dsc = &font_dsc,
};
""" % {
        "file": "lv_font_%s_%d.c" % (args.name, args.size),
        "fpath": font_path.replace("\\", "/"),
        "size": args.size,
        "lh": line_height,
        "bl": base_line,
        "nch": len(order),
        "nglyph": n_glyphs,
        "bsize": len(bitmap),
        "guard": guard,
        "bitmap": fmt_bytes(bitmap, indent="    "),
        "dsc": "\n".join(dsc_lines),
        "unilist": unicode_list_src,
        "cmaps": "\n".join(cmaps_src),
        "ncmap": len(cmaps_src),
        "sym": sym,
        "up": -(max(1, args.size // 8)),
        "ut": 1,
    }

    os.makedirs(args.out_dir, exist_ok=True)
    out_path = os.path.join(args.out_dir, "lv_font_%s_%d.c" % (args.name, args.size))
    with open(out_path, "w", encoding="utf-8") as f:
        f.write(c_src)

    print("")
    print("生成  : %s  (%.1f KB C 源码)" % (out_path, len(c_src) / 1024.0))
    print("符号  : extern const lv_font_t %s;" % sym)
    print("用法  : lv_obj_set_style_text_font(obj, &%s, 0);  或者设成默认字体" % sym)


if __name__ == "__main__":
    main()
