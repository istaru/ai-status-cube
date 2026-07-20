#include "page_chat.h"
#include "colors.h"
#include "components/face.h"
#include "components/font_fallback.h"
#include "text_view_string.h"

extern uint32_t animFrame;

static const char *chatLabelFor(ChatState state) {
  if (state == ChatState::Listening) return "聆听中…";
  if (state == ChatState::Thinking)  return "思考中…";
  return "回答中";
}
// 佑伊三态各有专属帧（Y·Y / Y~Y / YOY‥YoY），对应 face.cpp 的 listen/think/speak
static const char *chatMoodFor(ChatState state) {
  if (state == ChatState::Listening) return "listen";
  if (state == ChatState::Thinking)  return "think";
  return "speak";
}

static lv_obj_t *chatPage     = nullptr;
static lv_obj_t *chatFaceObj  = nullptr;
static lv_obj_t *chatNameLbl  = nullptr;
static lv_obj_t *chatStateLbl = nullptr;
static lv_obj_t *chatLinesBox = nullptr;
static lv_obj_t *chatFootLbl  = nullptr;
static int       chatLineCnt  = -1;

static void chatMakeLine(lv_obj_t *box) {
  lv_obj_t *l = lv_label_create(box);
  lv_obj_set_style_text_font(l, &lv_font_noto_sc_12, LV_PART_MAIN);
  lv_obj_set_style_text_color(l, lv565(TEXT_C), LV_PART_MAIN);
  lv_obj_set_style_text_line_space(l, 5, LV_PART_MAIN);
  lv_label_set_recolor(l, true);
  lv_obj_set_width(l, LV_PCT(100));
  lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
}

static void chatRebuildLines(int n) {
  lv_obj_clean(chatLinesBox);
  for (int i = 0; i < n; i++) chatMakeLine(chatLinesBox);
}

static String chatLineMarkup(bool fromUser, TextView text, bool cursor) {
  String body = textString(text);
  body.replace("#", "");
  String s = fromUser ? "#7fa8ff 你# " : "#33e07a 智# ";
  s += body;
  if (cursor) s += "#7fd4ff │#";
  return s;
}

lv_obj_t *chatCreate(lv_obj_t *parent) {
  lv_obj_t *page = lv_obj_create(parent);
  lv_obj_remove_style_all(page);
  lv_obj_set_size(page, LV_PCT(100), LV_PCT(100));
  lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(page, lv565(SCREEN_BG), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(page, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_pad_ver(page, 13, LV_PART_MAIN);
  lv_obj_set_style_pad_hor(page, 15, LV_PART_MAIN);
  lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(page, 8, LV_PART_MAIN);
  chatPage = page;

  lv_obj_t *head = lv_obj_create(page);
  lv_obj_remove_style_all(head);
  lv_obj_clear_flag(head, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(head, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(head, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(head, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(head, 9, LV_PART_MAIN);

  chatFaceObj = faceCreate(head, 40);

  lv_obj_t *title = lv_obj_create(head);
  lv_obj_remove_style_all(title);
  lv_obj_clear_flag(title, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(title, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(title, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(title, 3, LV_PART_MAIN);

  chatNameLbl = lv_label_create(title);
  lv_obj_set_style_text_font(chatNameLbl, &lv_font_noto_sc_14, LV_PART_MAIN);
  lv_obj_set_style_text_color(chatNameLbl, lv565(CHAT_NAME), LV_PART_MAIN);
  lv_obj_set_style_text_letter_space(chatNameLbl, 1, LV_PART_MAIN);
  lv_label_set_text(chatNameLbl, "佑伊");

  chatStateLbl = lv_label_create(title);
  lv_obj_set_style_text_font(chatStateLbl, &lv_font_noto_sc_12, LV_PART_MAIN);
  lv_obj_set_style_text_color(chatStateLbl, lv565(CHAT_STATE), LV_PART_MAIN);
  lv_obj_set_style_text_letter_space(chatStateLbl, 1, LV_PART_MAIN);
  lv_label_set_text(chatStateLbl, "");

  chatLinesBox = lv_obj_create(page);
  lv_obj_remove_style_all(chatLinesBox);
  lv_obj_clear_flag(chatLinesBox, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_width(chatLinesBox, LV_PCT(100));
  lv_obj_set_flex_grow(chatLinesBox, 1);
  lv_obj_set_flex_flow(chatLinesBox, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(chatLinesBox, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_set_style_pad_row(chatLinesBox, 5, LV_PART_MAIN);

  chatFootLbl = lv_label_create(page);
  lv_obj_set_style_text_font(chatFootLbl, smallLatinFont(), LV_PART_MAIN);
  lv_obj_set_style_text_color(chatFootLbl, lv565(FOOT_TIME), LV_PART_MAIN);
  lv_obj_set_style_text_letter_space(chatFootLbl, 1, LV_PART_MAIN);
  lv_obj_set_width(chatFootLbl, LV_PCT(100));
  lv_obj_set_style_text_align(chatFootLbl, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
  lv_label_set_text(chatFootLbl, "");

  chatLineCnt = -1;
  return page;
}

void chatUpdate(const ChatFrame &frame) {
  if (!chatPage) return;
  faceUpdate(chatFaceObj, chatMoodFor(frame.state), /*working=*/true, CHATC, animFrame);
  lv_label_set_text(chatStateLbl, chatLabelFor(frame.state));

  int n = frame.lineCount;
  if (n != chatLineCnt) { chatRebuildLines(n); chatLineCnt = n; }
  bool blink = (animFrame % 2 == 0);
  for (int i = 0; i < n; i++) {
    lv_obj_t *l = lv_obj_get_child(chatLinesBox, i);
    if (!l) continue;
    bool last = (i == n - 1);
    lv_label_set_text(l, chatLineMarkup(frame.lines[i].fromUser, frame.lines[i].text,
                                       last && blink).c_str());
  }

  String foot = textString(frame.footerDate);
  String footTime = textString(frame.footerTime);
  if (foot.length() && footTime.length()) foot += " \xC2\xB7 ";
  foot += footTime;
  lv_label_set_text(chatFootLbl, foot.c_str());
}

#if CHAT_DEMO
void chatDemo(lv_obj_t *parent) {
  chatCreate(parent);
  ChatFrame frame;
  frame.state = ChatState::Speaking; frame.lineCount = 1;
  frame.lines[0] = {false, {"演示字幕", strlen("演示字幕")}};
  frame.footerDate = {"07-16 WED", 9}; frame.footerTime = {"14:32", 5};
  chatUpdate(frame);
}
#endif
