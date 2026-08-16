#include "status_header.h"

#include <algorithm>

#include "colors.h"
#include "font_fallback.h"

namespace {
lv_obj_t *root = nullptr;
lv_obj_t *upload = nullptr;
lv_obj_t *download = nullptr;
bool allowed = true;

static void statusOpa(void *var, int32_t v) {
  lv_obj_set_style_opa((lv_obj_t *)var, (lv_opa_t)v, LV_PART_MAIN);
}

static void statusFadeReady(lv_anim_t *a) {
  lv_obj_t *obj = (lv_obj_t *)a->var;
  if (lv_obj_get_style_opa(obj, LV_PART_MAIN) == LV_OPA_TRANSP)
    lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
}

static void statusFade(bool show) {
  if (!root) return;
  lv_anim_del(root, statusOpa);
  if (!show && lv_obj_has_flag(root, LV_OBJ_FLAG_HIDDEN)) return;
  if (show && lv_obj_has_flag(root, LV_OBJ_FLAG_HIDDEN)) {
    lv_obj_set_style_opa(root, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_clear_flag(root, LV_OBJ_FLAG_HIDDEN);
  }
  lv_opa_t from = lv_obj_get_style_opa(root, LV_PART_MAIN);
  if (show && from == LV_OPA_COVER) return;
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, root);
  lv_anim_set_exec_cb(&a, statusOpa);
  lv_anim_set_values(&a, from, show ? LV_OPA_COVER : LV_OPA_TRANSP);
  lv_anim_set_time(&a, 160);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
  lv_anim_set_ready_cb(&a, statusFadeReady);
  lv_anim_start(&a);
}

// 尺寸按 montserrat_10 实测算：行高 11，一个空格 3px，最长文案 "1023K/s" 约 40px。
// 两格本身按内容自适应宽（下面 speedRow 用 LV_SIZE_CONTENT），kSpeedW 只用来
// 给 root 算一个够宽的上限——root 不能用 LV_SIZE_CONTENT，见 statusHeaderCreate。
const lv_coord_t kLineH   = 11;
const lv_coord_t kColGap  = 3;   // 上传格与下载格之间就留一个空格
const lv_coord_t kSpeedW  = 47;  // 文案 40 + 间距 2 + 箭头 5
const lv_coord_t kHeadH   = kLineH;
const lv_coord_t kHeadW   = kSpeedW * 2 + kColGap;

const lv_point_t kUpStem[] = {{2, 7}, {2, 1}};
const lv_point_t kUpHead[] = {{0, 3}, {2, 1}, {4, 3}};
const lv_point_t kDownStem[] = {{2, 1}, {2, 7}};
const lv_point_t kDownHead[] = {{0, 5}, {2, 7}, {4, 5}};

lv_obj_t *plainBox(lv_obj_t *parent) {
  lv_obj_t *box = lv_obj_create(parent);
  lv_obj_remove_style_all(box);
  lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);
  return box;
}

lv_obj_t *statusLabel(lv_obj_t *parent, uint16_t color) {
  lv_obj_t *label = lv_label_create(parent);
  // 与页脚同一枚字体（montserrat_10 带中文回退），字号也跟着页脚走
  lv_obj_set_style_text_font(label, smallLatinFont(), LV_PART_MAIN);
  lv_obj_set_style_text_color(label, lv565(color), LV_PART_MAIN);
  return label;
}

lv_obj_t *arrowCreate(lv_obj_t *parent, bool pointsUp) {
  lv_obj_t *box = plainBox(parent);
  lv_obj_set_size(box, 5, 8);
  const lv_point_t *stem = pointsUp ? kUpStem : kDownStem;
  const lv_point_t *head = pointsUp ? kUpHead : kDownHead;
  lv_obj_t *stemLine = lv_line_create(box);
  lv_line_set_points(stemLine, stem, 2);
  lv_obj_set_style_line_width(stemLine, 1, LV_PART_MAIN);
  lv_obj_set_style_line_color(stemLine, lv565(SYS_FG), LV_PART_MAIN);
  lv_obj_t *headLine = lv_line_create(box);
  lv_line_set_points(headLine, head, 3);
  lv_obj_set_style_line_width(headLine, 1, LV_PART_MAIN);
  lv_obj_set_style_line_color(headLine, lv565(SYS_FG), LV_PART_MAIN);
  return box;
}

lv_obj_t *speedRow(lv_obj_t *parent, bool pointsUp) {
  lv_obj_t *row = plainBox(parent);
  // 宽度跟着文案走。之前写死 47px、标签再右对齐，短文案时左边会空出一截，
  // 叠上列间距后两格看着隔了 11px——用户要的只是一个空格（2026-07-21）。
  lv_obj_set_size(row, LV_SIZE_CONTENT, kLineH);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  // 主轴必须用 START：LV_SIZE_CONTENT 配 END 在 LVGL 8 里算不出正确内容宽
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(row, 2, LV_PART_MAIN);
  lv_obj_t *label = statusLabel(row, SYS_FG);
  lv_label_set_text(label, "0K/s");
  arrowCreate(row, pointsUp);
  return label;
}

void formatSpeed(float kbps, char *out, size_t size) {
  if (kbps >= 1024.0f) snprintf(out, size, "%.1fM/s", kbps / 1024.0f);
  else snprintf(out, size, "%.0fK/s", std::max(0.0f, kbps));
}

}  // namespace

void statusHeaderCreate(lv_obj_t *parent) {
  root = plainBox(parent);
  // 宽度必须写死：LVGL 8 里主轴 LV_SIZE_CONTENT 配 LV_FLEX_ALIGN_END 算不出正确
  // 内容宽，root 右对齐后子对象会被排到框外整片裁掉——表现就是「网速整列不见」
  //（2026-07-21 定位）。
  lv_obj_set_size(root, kHeadW, kHeadH);
  lv_obj_set_flex_flow(root, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(root, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(root, kColGap, LV_PART_MAIN);
  lv_obj_align(root, LV_ALIGN_TOP_RIGHT, -6, 6);
  lv_obj_set_style_opa(root, LV_OPA_TRANSP, LV_PART_MAIN);
  lv_obj_add_flag(root, LV_OBJ_FLAG_HIDDEN);

  // 下载在左、上传在右——先创建的排在左边（2026-07-21 按真机观感调过来）。
  // 各格贴着自己的文案；整块右端固定，左端随文案伸缩
  download = speedRow(root, false);
  upload = speedRow(root, true);
}

void statusHeaderUpdate(const SystemStatusFrame &frame) {
  if (!root) return;
  // allowed 必须在这里也判一次：数据每秒来一帧，只在切页时隐藏会被下一帧顶出来
  if (!allowed || !frame.available) {
    statusFade(false);
    return;
  }
  char text[16];
  formatSpeed(frame.uploadKbps, text, sizeof(text));
  lv_label_set_text(upload, text);
  formatSpeed(frame.downloadKbps, text, sizeof(text));
  lv_label_set_text(download, text);
  statusFade(true);
}


void statusHeaderSetVisible(bool visible) {
  allowed = visible;
  if (root && !visible) statusFade(false);
}
