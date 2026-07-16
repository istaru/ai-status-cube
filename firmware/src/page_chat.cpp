#include "page_chat.h"
#include "colors.h"
#include "face.h"

extern uint32_t animFrame;

static const char *chatLabelFor(const String &st) {
  if (st == "listening") return "聆听中…";
  if (st == "thinking")  return "思考中…";
  return "回答中";
}
static const char *chatMoodFor(const String &st) {
  return (st == "thinking") ? "sweat" : "work";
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

static String chatLineMarkup(const char *role, const char *text, bool cursor) {
  String body(text ? text : "");
  body.replace("#", "");
  bool user = String(role) == "user";
  String s = user ? "#7fa8ff 你# " : "#33e07a 智# ";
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
  lv_label_set_text(chatNameLbl, "小智");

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
  lv_obj_set_style_text_font(chatFootLbl, &lv_font_montserrat_10, LV_PART_MAIN);
  lv_obj_set_style_text_color(chatFootLbl, lv565(FOOT_TIME), LV_PART_MAIN);
  lv_obj_set_style_text_letter_space(chatFootLbl, 1, LV_PART_MAIN);
  lv_obj_set_width(chatFootLbl, LV_PCT(100));
  lv_obj_set_style_text_align(chatFootLbl, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
  lv_label_set_text(chatFootLbl, "");

  chatLineCnt = -1;
  return page;
}

void chatUpdate(JsonObjectConst chat, const char *footDate, const char *footTime) {
  if (!chatPage) return;
  String st = chat["state"] | "listening";
  faceUpdate(chatFaceObj, chatMoodFor(st), /*working=*/true, CHATC, animFrame);
  lv_label_set_text(chatStateLbl, chatLabelFor(st));

  JsonArrayConst lines = chat["lines"];
  int n = lines.size();
  if (n != chatLineCnt) { chatRebuildLines(n); chatLineCnt = n; }
  bool blink = (animFrame % 2 == 0);
  for (int i = 0; i < n; i++) {
    lv_obj_t *l = lv_obj_get_child(chatLinesBox, i);
    if (!l) continue;
    JsonObjectConst ln = lines[i];
    const char *role = ln["role"] | "assistant";
    const char *text = ln["text"] | "";
    bool last = (i == n - 1);
    lv_label_set_text(l, chatLineMarkup(role, text, last && blink).c_str());
  }

  String foot(footDate ? footDate : "");
  if (foot.length() && footTime && strlen(footTime)) foot += " \xC2\xB7 ";
  if (footTime) foot += footTime;
  lv_label_set_text(chatFootLbl, foot.c_str());
}

#if CHAT_DEMO
void chatDemo(lv_obj_t *parent) {
  chatCreate(parent);
  StaticJsonDocument<512> doc;
  doc["state"] = "speaking";
  JsonArray lines = doc.createNestedArray("lines");
  JsonObject a = lines.createNestedObject(); a["role"] = "user";      a["text"] = "今天天气怎么样？";
  JsonObject b = lines.createNestedObject(); b["role"] = "assistant"; b["text"] = "深圳多云，现在 31 度，今天 26 到 33 度。";
  JsonObject c = lines.createNestedObject(); c["role"] = "user";      c["text"] = "Claude 干完了吗？";
  JsonObject d = lines.createNestedObject(); d["role"] = "assistant"; d["text"] = "还在跑，上下文用了 62%，两个会话都在工作中。";
  chatUpdate(doc.as<JsonObjectConst>(), "07-16 WED", "14:32");
}
#endif
