/*******************************************************************************
 * Size: 12 px
 * Bpp: 2
 * Opts: --font PressStart2P-Regular.ttf --size 12 --bpp 2 --format lvgl --no-compress --no-kerning --symbols 0OYoxy~·• --lv-font-name lv_font_press_start_12 -o /home/user/ai-status-cube/firmware/src/fonts/lv_font_press_start_12.c
 ******************************************************************************/

#ifdef LV_LVGL_H_INCLUDE_SIMPLE
#include "lvgl.h"
#else
#include "lvgl/lvgl.h"
#endif

#ifndef LV_FONT_PRESS_START_12
#define LV_FONT_PRESS_START_12 1
#endif

#if LV_FONT_PRESS_START_12

/*-----------------
 *    BITMAPS
 *----------------*/

/*Store the image of the glyphs*/
static LV_ATTRIBUTE_LARGE_CONST const uint8_t glyph_bitmap[] = {
    /* U+0030 "0" */
    0x3, 0xfe, 0x0, 0xba, 0xbf, 0x2, 0xc0, 0xfc,
    0x3f, 0x0, 0xbe, 0xfc, 0x2, 0xfb, 0xf0, 0xb,
    0xef, 0xc0, 0x2f, 0xaf, 0x90, 0xb9, 0x1b, 0xea,
    0x80, 0xf, 0xf8, 0x0,

    /* U+004F "O" */
    0x2f, 0xff, 0xc3, 0xfa, 0xaf, 0xef, 0xc0, 0x2f,
    0xbf, 0x0, 0xbe, 0xfc, 0x2, 0xfb, 0xf0, 0xb,
    0xef, 0xc0, 0x2f, 0xbf, 0x0, 0xbe, 0xbe, 0xab,
    0xe4, 0xbf, 0xff, 0x0,

    /* U+0059 "Y" */
    0xbe, 0xb, 0xeb, 0xe0, 0xbe, 0xbe, 0xb, 0xeb,
    0xe0, 0xbe, 0x6f, 0xff, 0x90, 0xbf, 0xe0, 0x2,
    0xf8, 0x0, 0x2f, 0x80, 0x2, 0xf8, 0x0, 0x2f,
    0x80,

    /* U+006F "o" */
    0x2f, 0xff, 0xc3, 0xfa, 0xaf, 0xef, 0xc0, 0x2f,
    0xbf, 0x0, 0xbe, 0xfc, 0x2, 0xfa, 0xfa, 0xaf,
    0x92, 0xff, 0xfc, 0x0,

    /* U+0078 "x" */
    0xfc, 0x2, 0xfa, 0xfe, 0x3f, 0x91, 0xbe, 0xf8,
    0x0, 0xff, 0x80, 0x2f, 0x8f, 0xc2, 0xf9, 0x2f,
    0x9f, 0xc0, 0x2f, 0x80,

    /* U+0079 "y" */
    0xfc, 0x2, 0xfb, 0xf0, 0xb, 0xef, 0xc0, 0x2f,
    0xbf, 0x0, 0xbe, 0xbe, 0xab, 0xf8, 0xbf, 0xff,
    0xe0, 0x0, 0x2f, 0x86, 0xaa, 0xf0, 0x2f, 0xff,
    0xc0,

    /* U+007E "~" */
    0x1a, 0xa0, 0x0, 0xbf, 0xc0, 0xe, 0x3f, 0xe3,
    0xa4, 0xbf, 0xe9, 0x0, 0xbf, 0xc0,

    /* U+00B7 "·" */
    0xff, 0xff, 0xc0,

    /* U+2022 "•" */
    0x2f, 0x8f, 0xff, 0xff, 0xff, 0xff, 0x2f, 0x82,
    0xf8
};


/*---------------------
 *  GLYPH DESCRIPTION
 *--------------------*/

static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc[] = {
    {.bitmap_index = 0, .adv_w = 0, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0} /* id = 0 reserved */,
    {.bitmap_index = 0, .adv_w = 192, .box_w = 11, .box_h = 10, .ofs_x = 0, .ofs_y = 2},
    {.bitmap_index = 28, .adv_w = 192, .box_w = 11, .box_h = 10, .ofs_x = 0, .ofs_y = 2},
    {.bitmap_index = 56, .adv_w = 192, .box_w = 10, .box_h = 10, .ofs_x = 1, .ofs_y = 2},
    {.bitmap_index = 81, .adv_w = 192, .box_w = 11, .box_h = 7, .ofs_x = 0, .ofs_y = 2},
    {.bitmap_index = 101, .adv_w = 192, .box_w = 11, .box_h = 7, .ofs_x = 0, .ofs_y = 2},
    {.bitmap_index = 121, .adv_w = 192, .box_w = 11, .box_h = 9, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 146, .adv_w = 192, .box_w = 11, .box_h = 5, .ofs_x = 0, .ofs_y = 5},
    {.bitmap_index = 160, .adv_w = 192, .box_w = 3, .box_h = 3, .ofs_x = 3, .ofs_y = 5},
    {.bitmap_index = 163, .adv_w = 192, .box_w = 6, .box_h = 6, .ofs_x = 3, .ofs_y = 3}
};

/*---------------------
 *  CHARACTER MAPPING
 *--------------------*/

static const uint16_t unicode_list_0[] = {
    0x0, 0x1f, 0x29, 0x3f, 0x48, 0x49, 0x4e, 0x87,
    0x1ff2
};

/*Collect the unicode lists and glyph_id offsets*/
static const lv_font_fmt_txt_cmap_t cmaps[] =
{
    {
        .range_start = 48, .range_length = 8179, .glyph_id_start = 1,
        .unicode_list = unicode_list_0, .glyph_id_ofs_list = NULL, .list_length = 9, .type = LV_FONT_FMT_TXT_CMAP_SPARSE_TINY
    }
};



/*--------------------
 *  ALL CUSTOM DATA
 *--------------------*/

#if LVGL_VERSION_MAJOR == 8
/*Store all the custom data of the font*/
static  lv_font_fmt_txt_glyph_cache_t cache;
#endif

#if LVGL_VERSION_MAJOR >= 8
static const lv_font_fmt_txt_dsc_t font_dsc = {
#else
static lv_font_fmt_txt_dsc_t font_dsc = {
#endif
    .glyph_bitmap = glyph_bitmap,
    .glyph_dsc = glyph_dsc,
    .cmaps = cmaps,
    .kern_dsc = NULL,
    .kern_scale = 0,
    .cmap_num = 1,
    .bpp = 2,
    .kern_classes = 0,
    .bitmap_format = 0,
#if LVGL_VERSION_MAJOR == 8
    .cache = &cache
#endif
};



/*-----------------
 *  PUBLIC FONT
 *----------------*/

/*Initialize a public general font descriptor*/
#if LVGL_VERSION_MAJOR >= 8
const lv_font_t lv_font_press_start_12 = {
#else
lv_font_t lv_font_press_start_12 = {
#endif
    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt,    /*Function pointer to get glyph's data*/
    .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,    /*Function pointer to get glyph's bitmap*/
    .line_height = 12,          /*The maximum line height required by the font*/
    .base_line = 0,             /*Baseline measured from the bottom of the line*/
#if !(LVGL_VERSION_MAJOR == 6 && LVGL_VERSION_MINOR == 0)
    .subpx = LV_FONT_SUBPX_NONE,
#endif
#if LV_VERSION_CHECK(7, 4, 0) || LVGL_VERSION_MAJOR >= 8
    .underline_position = -1,
    .underline_thickness = 1,
#endif
    .dsc = &font_dsc,          /*The custom font data. Will be accessed by `get_glyph_bitmap/dsc` */
#if LV_VERSION_CHECK(8, 2, 0) || LVGL_VERSION_MAJOR >= 9
    .fallback = NULL,
#endif
    .user_data = NULL,
};



#endif /*#if LV_FONT_PRESS_START_12*/

