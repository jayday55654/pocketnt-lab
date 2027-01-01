#include "ui_render.h"

#include "get_programs.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

// 5x7 pixel font: 50 glyphs, 7 rows each, 2 hex digits per row (5 bits).
const char kGlyphs[] =
    "000000000000000e11111f1111111e11111e11111e0e11101010110e1e111111"
    "11111e1f10101e10101f1f10101e1010100e11101711110f1111111f1111110e"
    "04040404040e0702020202120c111214181412111010101010101f111b151511"
    "1111111915131111110e11111111110e1e11111e1010100e11111115120d1e11"
    "111e1412110f10100e01011e1f0404040404041111111111110e11111111110a"
    "0411111115151b1111110a040a111111110a040404041f01020408101f0e1113"
    "1519110e040c040404040e0e11010204081f1e01010e01011e02060a121f0202"
    "1f101e0101110e0608101e11110e1f0102040808080e11110e11110e0e11110f"
    "01020c000404000404000000001f00000000000000000c0c0204080808040208"
    "0402020204080101020408101000001f001f00000004041f0404000000000000"
    "001f0e110102040004"
    // Added glyphs: backslash, comma, percent, ampersand (same order as kChars).
    "10080402010000"
    "00000000000604"
    "191a0408080b13"
    "0c12120c15120d";
const char kChars[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:-.()/=+_?\\,%&";

int hexval(char c) { return c <= '9' ? c - '0' : c - 'a' + 10; }

struct Rect {
  int x, y, w, h;
};

bool hit(const Rect& r, int x, int y) {
  return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}

struct Canvas {
  unsigned int* px;
  int w, h;
};

struct Palette {
  unsigned int bg, panel, panel2, accent, accent_text, text, muted, good, warn,
      bad, border, desktop_bg, desktop_band, desktop_sun;
};

Palette make_palette(int theme) {
  if (theme == POCKETNT_THEME_LIGHT) {
    return {0xFFDCE8F7u, 0xFFFFFFFFu, 0xFFEDF4FFu, 0xFF1E63D6u, 0xFFFFFFFFu,
            0xFF0F1B2Du, 0xFF4E6280u, 0xFF1F7A3Au, 0xFFA85A00u, 0xFFB3261Eu,
            0xFF9FB6D6u, 0xFFC9DDF5u, 0xFFAECBF0u, 0xFFF6E7B8u};
  }
  return {0xFF0B1220u, 0xFF142033u, 0xFF1B2A40u, 0xFF4DA3FFu, 0xFF061020u,
          0xFFEAF2FFu, 0xFF9DB2CEu, 0xFF7CE38Bu, 0xFFFFC857u, 0xFFFF7A6Bu,
          0xFF2A3F5Cu, 0xFF0F1B2Du, 0xFF14283Fu, 0xFF1C3552u};
}

void clear_canvas(Canvas& c, unsigned int color) {
  const int n = c.w * c.h;
  for (int i = 0; i < n; ++i) c.px[i] = color;
}

void fill_rect(Canvas& c, int x, int y, int w, int h, unsigned int color) {
  if (x < 0) {
    w += x;
    x = 0;
  }
  if (y < 0) {
    h += y;
    y = 0;
  }
  if (x + w > c.w) w = c.w - x;
  if (y + h > c.h) h = c.h - y;
  if (w <= 0 || h <= 0) return;
  for (int yy = y; yy < y + h; ++yy) {
    unsigned int* row = c.px + yy * c.w;
    for (int xx = x; xx < x + w; ++xx) row[xx] = color;
  }
}

void outline(Canvas& c, Rect r, unsigned int color, int thick) {
  if (thick < 1) thick = 1;
  fill_rect(c, r.x, r.y, r.w, thick, color);
  fill_rect(c, r.x, r.y + r.h - thick, r.w, thick, color);
  fill_rect(c, r.x, r.y, thick, r.h, color);
  fill_rect(c, r.x + r.w - thick, r.y, thick, r.h, color);
}

void draw_text(Canvas& c, int x, int y, int sc, const char* s,
               unsigned int color) {
  for (; *s; ++s, x += 6 * sc) {
    char ch = *s;
    if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 32);
    int idx = 0;
    while (kChars[idx] && kChars[idx] != ch) ++idx;
    if (!kChars[idx]) idx = 46;
    const char* g = kGlyphs + idx * 14;
    for (int row = 0; row < 7; ++row) {
      unsigned int bits = (hexval(g[row * 2]) << 4) | hexval(g[row * 2 + 1]);
      for (int col = 0; col < 5; ++col) {
        if ((bits & (1u << (4 - col))) == 0) continue;
        for (int dy = 0; dy < sc; ++dy) {
          for (int dx = 0; dx < sc; ++dx) {
            int px = x + col * sc + dx, py = y + row * sc + dy;
            if (px >= 0 && px < c.w && py >= 0 && py < c.h) {
              c.px[py * c.w + px] = color;
            }
          }
        }
      }
    }
  }
}

int text_px(const char* s, int sc) {
  return static_cast<int>(std::strlen(s ? s : "")) * 6 * sc;
}

void fit_copy(char* out, size_t cap, const char* src, int max_chars) {
  if (!out || cap == 0) return;
  if (!src) src = "";
  if (max_chars < 0) max_chars = 0;
  size_t len = std::strlen(src);
  if (len > static_cast<size_t>(max_chars)) {
    if (max_chars <= 0) {
      out[0] = '\0';
      return;
    }
    size_t keep = static_cast<size_t>(max_chars - 1);
    if (keep >= cap) keep = cap - 1;
    std::memcpy(out, src, keep);
    out[keep] = '?';
    out[keep + 1] = '\0';
    return;
  }
  if (len >= cap) len = cap - 1;
  std::memcpy(out, src, len);
  out[len] = '\0';
}

void draw_fit(Canvas& c, int x, int y, int max_w, int sc, const char* text,
              unsigned int color) {
  int max_chars = max_w / (6 * sc);
  if (max_chars <= 0) return;
  char tmp[256];
  fit_copy(tmp, sizeof(tmp), text, max_chars);
  draw_text(c, x, y, sc, tmp, color);
}

int draw_wrap2(Canvas& c, int x, int y, int max_w, int sc, int line_h,
               const char* text, unsigned int color) {
  int max_chars = max_w / (6 * sc);
  if (max_chars <= 0) return 0;
  const char* src = text ? text : "";
  int len = static_cast<int>(std::strlen(src));
  if (len <= max_chars) {
    draw_text(c, x, y, sc, src, color);
    return 1;
  }
  int split = max_chars;
  while (split > 0 && src[split] != ' ') --split;
  if (split <= 0) split = max_chars;
  char first[256];
  int n = split < 255 ? split : 255;
  std::memcpy(first, src, static_cast<size_t>(n));
  first[n] = '\0';
  draw_text(c, x, y, sc, first, color);
  const char* rest = src + split;
  while (*rest == ' ') ++rest;
  draw_fit(c, x, y + line_h, max_w, sc, rest, color);
  return 2;
}

void draw_center(Canvas& c, Rect r, int sc, const char* text,
                 unsigned int color) {
  char tmp[160];
  int max_chars = (r.w - 4 * sc) / (6 * sc);
  if (max_chars < 1) max_chars = 1;
  fit_copy(tmp, sizeof(tmp), text, max_chars);
  int tw = text_px(tmp, sc);
  int x = r.x + (r.w - tw) / 2;
  if (x < r.x + 2 * sc) x = r.x + 2 * sc;
  int y = r.y + (r.h - 7 * sc) / 2;
  draw_text(c, x, y, sc, tmp, color);
}

void draw_card(Canvas& c, const Palette& pal, Rect r) {
  fill_rect(c, r.x, r.y, r.w, r.h, pal.panel);
  outline(c, r, pal.border, 1);
}

void draw_button(Canvas& c, const Palette& pal, Rect r, int sc,
                 const char* label, bool active, bool enabled) {
  if (active) {
    fill_rect(c, r.x, r.y, r.w, r.h, pal.accent);
    outline(c, r, pal.accent, 1);
  } else {
    fill_rect(c, r.x, r.y, r.w, r.h, pal.panel2);
    outline(c, r, pal.border, 1);
  }
  unsigned int fg = active ? pal.accent_text : (enabled ? pal.text : pal.muted);
  draw_center(c, r, sc, label, fg);
}

struct Layout {
  int s, pad, line, bh, w, h;
  Rect tab[3];
  Rect content;
  Rect desk;
  Rect add_btn;
  Rect game_row[POCKETNT_UI_MAX_GAMES];
  int game_rows;
  Rect sheet_panel;
  Rect sheet_btn[12];
  Rect sheet_close;
  Rect setup_btn[12];
  int setup_cols;
  int top_inset;
  int bottom_inset;
  Rect taskbar;
  Rect start_btn;
  Rect task_item[3];
  Rect icon[3];
  Rect start_menu;
  Rect start_item[6];
  Rect explorer_panel;
  Rect explorer_close;
  Rect hud_panel;
  Rect hud_export;
  Rect hud_close;
  Rect hud_widget;
};

Layout build_layout(const PocketntUiState* st, int w, int h) {
  Layout L{};
  L.w = w;
  L.h = h;
  int m = w < h ? w : h;
  int s = m / 320;
  if (s < 1) s = 1;
  if (s > 3) s = 3;
  L.s = s;
  L.pad = 4 * s;
  L.line = 9 * s;
  L.bh = 26 * s;
  int gap = 2 * s;
  int tab_h = 28 * s;
  int top = st ? st->device.status_bar_px : 0;
  int bottom = st ? st->device.nav_bar_px : 0;
  if (top < 0) top = 0;
  if (bottom < 0) bottom = 0;
  if (top > h / 4) top = h / 4;
  if (bottom > h / 4) bottom = h / 4;
  L.top_inset = top;
  L.bottom_inset = bottom;
  int tw = (w - 2 * L.pad - 2 * s) / 3;
  if (tw < 16) tw = (w - 2 * L.pad) / 3;
  for (int i = 0; i < 3; ++i) {
    L.tab[i] = {L.pad + i * (tw + s), top + 2 * s, tw, tab_h};
  }
  int content_y = top + 2 * s + tab_h + L.pad;
  int content_bottom = h - bottom - L.pad;
  if (content_bottom <= content_y) content_bottom = content_y + L.line;
  L.content = {L.pad, content_y, w - 2 * L.pad, content_bottom - content_y};
  int cx = L.content.x, cy = L.content.y, cw = L.content.w, ch = L.content.h;

  // Home layout.
  L.add_btn = {cx, cy + 2 * L.line + L.pad, cw, L.bh};
  int note_y = L.add_btn.y + L.add_btn.h + L.pad;
  int tune_y = note_y + 2 * L.line + L.pad;
  int tune_h = 3 * L.line + 2 * L.pad;
  int list_label_y = tune_y + tune_h + L.pad;
  int list_y = list_label_y + L.line + L.pad;
  int row_h = 30 * s;
  int max_rows = (cy + ch - list_y) / (row_h + gap);
  if (max_rows < 0) max_rows = 0;
  if (max_rows > POCKETNT_UI_MAX_GAMES) max_rows = POCKETNT_UI_MAX_GAMES;
  int gcount = st ? st->game_count : 0;
  if (st && st->sheet_game >= 0) {
    L.game_rows = 0;
  } else {
    L.game_rows = gcount < max_rows ? gcount : max_rows;
  }
  for (int i = 0; i < L.game_rows; ++i) {
    L.game_row[i] = {cx, list_y + i * (row_h + gap), cw, row_h};
  }

  // Game settings sheet (two-column grid, six rows, then close).
  L.sheet_panel = {cx, cy + 2 * L.line, cw, ch - 2 * L.line};
  int header_h = 5 * L.line + L.pad;
  int grid_x = L.sheet_panel.x + L.pad;
  int grid_y = L.sheet_panel.y + header_h;
  int grid_w = L.sheet_panel.w - 2 * L.pad;
  int col_w = (grid_w - gap) / 2;
  for (int i = 0; i < 12; ++i) {
    int row = i / 2, col = i % 2;
    L.sheet_btn[i] = {grid_x + col * (col_w + gap),
                      grid_y + row * (L.bh + gap), col_w, L.bh};
  }
  int close_y = grid_y + 6 * (L.bh + gap);
  L.sheet_close = {grid_x, close_y, grid_w, L.bh};

  // Setup layout: 12 buttons in 3 columns on wide screens, 2 otherwise,
  // anchored above the one-line notice area at the bottom of the content.
  int setup_cols = (cw / s >= 520) ? 3 : 2;
  L.setup_cols = setup_cols;
  int setup_rows = (12 + setup_cols - 1) / setup_cols;
  int setup_grid_w = cw;
  int setup_col_w =
      (setup_grid_w - gap * (setup_cols - 1)) / setup_cols;
  int setup_grid_h = setup_rows * L.bh + (setup_rows - 1) * gap;
  int setup_text_h = 20 * L.line + 4 * L.pad;
  int setup_grid_y = cy + setup_text_h + L.pad;
  int setup_bottom = cy + ch - (L.line + L.pad);
  if (setup_grid_y + setup_grid_h > setup_bottom) {
    setup_grid_y = setup_bottom - setup_grid_h;
  }
  if (setup_grid_y < cy) setup_grid_y = cy;
  for (int i = 0; i < 12; ++i) {
    int row = i / setup_cols;
    int col = i % setup_cols;
    L.setup_btn[i] = {cx + col * (setup_col_w + gap),
                      setup_grid_y + row * (L.bh + gap), setup_col_w, L.bh};
  }

  // Desktop layout.
  int tb_h = 28 * s;
  int taskbar_y = h - bottom - tb_h - 2 * s;
  if (taskbar_y < cy + 20 * s) taskbar_y = cy + 20 * s;
  L.taskbar = {L.pad, taskbar_y, w - 2 * L.pad, tb_h};
  int btn_y = L.taskbar.y + (tb_h - L.bh) / 2;
  int start_w = 42 * s, task_w = 42 * s;
  L.start_btn = {L.taskbar.x + L.pad, btn_y, start_w, L.bh};
  for (int i = 0; i < 3; ++i) {
    L.task_item[i] = {L.start_btn.x + L.start_btn.w + gap +
                          i * (task_w + gap),
                      btn_y, task_w, L.bh};
  }
  L.desk = {cx, cy, cw, L.taskbar.y - gap - cy};
  if (L.desk.h < 20 * s) L.desk.h = 20 * s;
  int icon_w = 50 * s, icon_h = 34 * s;
  for (int i = 0; i < 3; ++i) {
    L.icon[i] = {cx + 2 * s, cy + 2 * s + i * (icon_h + gap), icon_w,
                 icon_h};
  }
  L.hud_widget = {cx + 54 * s, cy + 2 * s, cw - 56 * s, 10 * L.line + 2 * L.pad};
  int menu_h = L.line + 2 * L.pad + 6 * (L.bh + gap);
  L.start_menu = {cx, L.taskbar.y - gap - menu_h, cw, menu_h};
  if (L.start_menu.y < cy) L.start_menu.y = cy;
  int mi_y = L.start_menu.y + L.line + L.pad;
  for (int i = 0; i < 6; ++i) {
    L.start_item[i] = {L.start_menu.x + L.pad, mi_y + i * (L.bh + gap),
                       L.start_menu.w - 2 * L.pad, L.bh};
  }
  L.explorer_panel = L.desk;
  L.explorer_close = {L.desk.x + L.pad, L.desk.y + L.desk.h - L.bh - L.pad,
                      L.desk.w - 2 * L.pad, L.bh};
  L.hud_panel = L.desk;
  L.hud_close = L.explorer_close;
  L.hud_export = {L.desk.x + L.pad,
                  L.desk.y + L.desk.h - 2 * L.bh - 2 * L.pad,
                  L.desk.w - 2 * L.pad, L.bh};
  return L;
}

const char* gate_text(const PocketntUiDevice& d) {
  if (!d.is_arm64) return d.cpu_gate[0] ? d.cpu_gate : "N/A";
  return d.cpu_gate_ok ? "PASS" : "BLOCKED";
}

const char* net_short(int net) {
  switch (net) {
    case 0: return "OFF";
    case 1: return "WIFI";
    case 2: return "CELL";
    case 3: return "ETH";
    case 4: return "NET";
    default: return "NET--";
  }
}

void draw_notice(Canvas& c, const Palette& pal, const Layout& L,
                 const PocketntUiState* st) {
  if (!st->notice[0]) return;
  char line[POCKETNT_UI_MSG_MAX + 16];
  std::snprintf(line, sizeof(line), "LAST: %s", st->notice);
  int y = L.content.y + L.content.h - L.line;
  if (L.s >= 2) fill_rect(c, L.content.x, y - 2, L.content.w, L.line + 3, pal.panel);
  draw_fit(c, L.content.x + 2, y, L.content.w - 4, L.s, line, pal.warn);
}

void render_sheet(Canvas& c, const Palette& pal, const Layout& L,
                  PocketntUiState* st) {
  const Rect& p = L.sheet_panel;
  int s = L.s;
  draw_card(c, pal, p);
  int x = p.x + L.pad, y = p.y + L.pad, w = p.w - 2 * L.pad;
  const PocketntUiGame& g = st->games[st->sheet_game];
  char line[256];
  std::snprintf(line, sizeof(line), "GAME: %s", g.name);
  draw_fit(c, x, y, w, s, line, pal.accent);
  y += L.line;
  std::snprintf(line, sizeof(line), "SAFE MODE: %s  CRASHES: %d  LAST-GOOD: %s",
                g.safe_mode ? "ON" : "OFF", g.crash_count,
                g.has_last_good ? "SAVED" : "NONE");
  draw_fit(c, x, y, w, s, line, g.safe_mode ? pal.warn : pal.text);
  y += L.line;
  std::snprintf(line, sizeof(line), "BACKUPS: SAVES %s  PREFIX %s  RUNTIME: M3 BLOCKED",
                g.saves.has ? "SAVED" : "NONE",
                g.prefix.has ? "SAVED" : "NONE");
  draw_fit(c, x, y, w, s, line, pal.text);
  y += L.line;
  std::snprintf(line, sizeof(line), "HINT: %s",
                g.compat_hint[0] ? g.compat_hint : "NONE");
  draw_fit(c, x, y, w, s, line, pal.muted);
  y += L.line;
  draw_fit(c, x, y, w, s, "PROFILE ONLY - NO TRANSLATOR OR DRIVER APPLIED YET",
           pal.warn);

  const PocketntUiProfile& pr = g.profile;
  char labels[12][96];
  std::snprintf(labels[0], sizeof(labels[0]), "TRANSLATOR: %s",
                pocketnt_ui_translator_name(pr.translator));
  std::snprintf(labels[1], sizeof(labels[1]), "DRIVER: %s",
                pocketnt_ui_driver_name(pr.driver));
  std::snprintf(labels[2], sizeof(labels[2]), "RES: %s",
                pocketnt_ui_resolution_name(pr.resolution));
  std::snprintf(labels[3], sizeof(labels[3]), "FPS: %s",
                pocketnt_ui_fps_name(pr.fps_cap));
  std::snprintf(labels[4], sizeof(labels[4]), "UPSCALE: %s",
                pocketnt_ui_upscaling_name(pr.upscaling));
  std::snprintf(labels[5], sizeof(labels[5]), "LAYOUT: %s",
                pocketnt_ui_controller_name(pr.controller_layout));
  std::snprintf(labels[6], sizeof(labels[6]), "MARK LAST-GOOD");
  std::snprintf(labels[7], sizeof(labels[7]), "CLEAR SAFE MODE");
  std::snprintf(labels[8], sizeof(labels[8]), "SAVE SAVES");
  std::snprintf(labels[9], sizeof(labels[9]), "RESTORE SAVES");
  std::snprintf(labels[10], sizeof(labels[10]), "SAVE PREFIX");
  std::snprintf(labels[11], sizeof(labels[11]), "RESTORE PREFIX");
  for (int i = 0; i < 12; ++i) {
    bool active = i == 0 && pr.translator == POCKETNT_TRANSLATOR_FEX;
    draw_button(c, pal, L.sheet_btn[i], s, labels[i], active, true);
  }
  draw_button(c, pal, L.sheet_close, s, "CLOSE SETTINGS", false, true);
}

void render_game_row(Canvas& c, const Palette& pal, const Layout& L,
                     const PocketntUiState* st, int idx) {
  Rect r = L.game_row[idx];
  int s = L.s;
  const PocketntUiGame& g = st->games[idx];
  fill_rect(c, r.x, r.y, r.w, r.h, pal.panel2);
  outline(c, r, g.safe_mode ? pal.warn : pal.border, 1);
  int x = r.x + L.pad;
  int y1 = r.y + 5 * s;
  int y2 = y1 + L.line;
  char line[256];
  std::snprintf(line, sizeof(line), "%s%s", g.name,
                g.safe_mode ? "  [SAFE MODE]" : "");
  draw_fit(c, x, y1, r.w - 2 * L.pad, s, line,
           g.safe_mode ? pal.warn : pal.accent);
  PocketntUiGuard guard{};
  pocketnt_ui_thermal_guard(&st->device, &guard);
  PocketntUiProfile prof{};
  pocketnt_ui_effective_profile(&g, &st->device, &guard, &prof);
  const char* tr = prof.translator == POCKETNT_TRANSLATOR_FEX ? "FEX" : "BOX64";
  std::snprintf(line, sizeof(line), "%s %dFPS - %s - DRV %s - TAP SETTINGS",
                pocketnt_ui_resolution_name(prof.resolution), prof.fps_cap, tr,
                pocketnt_ui_driver_name(pocketnt_ui_resolve_driver(
                    &prof, st->device.gpu_family, g.safe_mode)));
  draw_fit(c, x, y2, r.w - 2 * L.pad, s, line, pal.muted);
}

void render_home(Canvas& c, const Palette& pal, const Layout& L,
                 PocketntUiState* st) {
  int s = L.s, x = L.content.x, y = L.content.y, w = L.content.w;
  draw_fit(c, x, y, w, s, "POCKETNT LAB - HOME / GAME LIBRARY", pal.accent);
  y += L.line;
  draw_fit(c, x, y, w, s, "ONE APK - ONE UID - APP-PRIVATE STORAGE", pal.muted);
  draw_button(c, pal, L.add_btn, s, "ADD .EXE / .MSI (SAF PICKER)", false, true);
  int ny = L.add_btn.y + L.add_btn.h + L.pad;
  draw_fit(c, x, ny, w, s, "SAF IMPORT WAITS FOR M3 - NO FILE IS EXECUTED",
           pal.muted);
  ny += L.line;
  draw_fit(c, x, ny, w, s, "NEVER RUN FILES FROM /SDCARD OR SHARED STORAGE",
           pal.warn);
  int ty = ny + L.line + L.pad;
  Rect tune{x, ty, w, 3 * L.line + 2 * L.pad};
  draw_card(c, pal, tune);
  PocketntUiProfile auto_p{};
  char sum[POCKETNT_UI_MSG_MAX];
  pocketnt_ui_autotune(&st->device, &auto_p, sum, sizeof(sum));
  int lx = x + L.pad, ly = ty + L.pad;
  draw_fit(c, lx, ly, w - 2 * L.pad, s, "AUTO-TUNED STARTER PROFILE", pal.accent);
  ly += L.line;
  draw_fit(c, lx, ly, w - 2 * L.pad, s, sum, pal.text);
  ly += L.line;
  const char* fex = "FEX NEEDS 4 KB ARM64 + GATE";
  if (st->device.page_size == 16384) fex = "FEX LOCKED: 16 KB KERNEL";
  else if (st->device.page_size == 4096 && st->device.cpu_gate_ok &&
           st->device.is_arm64) fex = "FEX OPTION: 4 KB OK";
  char line[192];
  std::snprintf(line, sizeof(line), "BCN: %s  %s",
                st->device.bcn ? "HARDWARE" : "SOFTWARE FALLBACK", fex);
  draw_fit(c, lx, ly, w - 2 * L.pad, s, line, pal.text);
  int label_y = tune.y + tune.h + L.pad;
  std::snprintf(line, sizeof(line), "GAMES: %d", st->game_count);
  draw_fit(c, x, label_y, w, s, line, pal.accent);

  if (st->sheet_game >= 0 && st->sheet_game < st->game_count) {
    render_sheet(c, pal, L, st);
  } else if (st->game_count == 0) {
    int list_y = label_y + L.line + L.pad;
    Rect card{x, list_y, w, 8 * L.line + 2 * L.pad};
    draw_card(c, pal, card);
    int ey = list_y + L.pad;
    draw_fit(c, lx, ey, w - 2 * L.pad, s, "NO GAMES YET", pal.accent);
    ey += L.line;
    draw_fit(c, lx, ey, w - 2 * L.pad, s,
             "ADD .EXE / .MSI VIA SAF PICKER NOTE", pal.text);
    ey += L.line;
    draw_fit(c, lx, ey, w - 2 * L.pad, s,
             "IMPORTED FILES STAY APP-PRIVATE", pal.text);
    ey += L.line;
    draw_fit(c, lx, ey, w - 2 * L.pad, s,
             "NEVER EXECUTE DIRECTLY FROM /SDCARD", pal.warn);
    ey += L.line;
    draw_fit(c, lx, ey, w - 2 * L.pad, s,
             "SAFE MODE + BACKUP SLOTS READY IN MODEL", pal.muted);
    ey += L.line;
    draw_fit(c, lx, ey, w - 2 * L.pad, s,
             "GET PROGRAMS: 27 CURATED - OFFICIAL URLS ONLY", pal.muted);
    ey += L.line;
    draw_fit(c, lx, ey, w - 2 * L.pad, s,
             "GAME LAUNCH WAITS FOR M3 RUNTIME (BLOCKED)", pal.warn);
  } else {
    for (int i = 0; i < L.game_rows; ++i) {
      render_game_row(c, pal, L, st, i);
    }
    if (st->game_count > L.game_rows) {
      char more[64];
      std::snprintf(more, sizeof(more), "+%d MORE GAMES",
                    st->game_count - L.game_rows);
      Rect last = L.game_row[L.game_rows > 0 ? L.game_rows - 1 : 0];
      draw_fit(c, x, last.y + last.h + L.pad, w, s, more, pal.muted);
    }
  }
  draw_notice(c, pal, L, st);
}

void render_setup(Canvas& c, const Palette& pal, const Layout& L,
                  PocketntUiState* st) {
  int s = L.s, x = L.content.x, y = L.content.y, w = L.content.w;
  char line[256];
  draw_fit(c, x, y, w, s, "SETUP & UPDATES - LIVE CHECKS & M3 CONTRACT",
           pal.accent);
  y += L.line + L.pad;
  draw_fit(c, x, y, w, s, "PINNED COMPONENTS - MATCHES CONFIG/UPSTREAMS.JSON",
           pal.muted);
  y += L.line + L.pad;
  int cc = 0;
  const PocketntUiComponent* comps = pocketnt_ui_components(&cc);
  for (int i = 0; i < 6 && i < cc; ++i) {
    std::snprintf(line, sizeof(line), "%s: %s  %s %s", comps[i].name,
                  comps[i].pinned_tag, comps[i].milestone,
                  comps[i].sha_pinned ? "SHA PINNED" : "TAG ONLY");
    draw_fit(c, x, y, w, s, line, pal.text);
    y += L.line;
  }
  draw_fit(c, x, y, w, s,
           "ADVISORY: MESA, NTSYNC, POCKETNT V0.5.7 - REFERENCE ONLY",
           pal.muted);
  y += L.line + L.pad;
  draw_fit(c, x, y, w, s, "SHA-256 VERIFY: REQUIRED BEFORE ANY INSTALL",
           pal.good);
  y += L.line;
  draw_fit(c, x, y, w, s, "PACKS: NONE INSTALLED  SAF: NO BROAD STORAGE",
           pal.muted);
  y += L.line + L.pad;

  const PocketntUiDevice& d = st->device;
  if (!st->live.checked) {
    draw_fit(c, x, y, w, s, "LIVE CHECKS: NOT RUN - TAP RE-CHECK LIVE CHECKS",
             pal.warn);
  } else {
    std::snprintf(line, sizeof(line), "PAGE SIZE: %ld B  GPU/VULKAN: %s (%d)",
                  d.page_size, d.vk_status_text, d.vk_status);
    draw_fit(c, x, y, w, s, line, d.vk_status == 0 ? pal.good : pal.warn);
  }
  y += L.line;
  if (st->live.storage_known) {
    std::snprintf(line, sizeof(line),
                  "STORAGE: %llu MB FREE OF %llu MB (APP-PRIVATE DIR)",
                  st->live.storage_free_mb, st->live.storage_total_mb);
    draw_fit(c, x, y, w, s, line, pal.text);
  } else {
    draw_fit(c, x, y, w, s, "STORAGE: UNAVAILABLE (NO APP-PRIVATE DIR)",
             pal.warn);
  }
  y += L.line;
  std::snprintf(line, sizeof(line), "M3 BUNDLE: %s  RUNTIME: %s  PREFIX: %s",
                st->live.m3_bundle_present ? "PRESENT" : "MISSING",
                st->live.m3_runtime_present ? "PRESENT" : "MISSING",
                st->live.m3_prefix_present ? "PRESENT" : "MISSING");
  draw_fit(c, x, y, w, s, line,
           st->live.m3_bundle_present ? pal.good : pal.warn);
  y += L.line;
  std::snprintf(line, sizeof(line), "M3 STATUS: %s",
                st->live.m3_status[0] ? st->live.m3_status : "NOT CHECKED");
  int status_lines = draw_wrap2(c, x, y, w, s, L.line, line,
                                st->live.m3_bundle_present ? pal.text : pal.warn);
  if (status_lines < 1) status_lines = 1;
  y += status_lines * L.line;
  std::snprintf(line, sizeof(line), "DRIVE: %s  SCALE: %d%%",
                st->d_drive_label[0] ? st->d_drive_label : "C: APP-PRIVATE",
                st->setup.display_scale_pct);
  draw_fit(c, x, y, w, s, line, pal.muted);
  y += L.line;
  std::snprintf(line, sizeof(line), "CRISP ICONS: %s  WINFLAGS: 0X%X",
                pocketnt_ui_display_crisp_icons(st->setup.display_scale_pct)
                    ? "YES" : "NO",
                pocketnt_ui_window_flags(st));
  draw_fit(c, x, y, w, s, line, pal.muted);

  char labels[12][96];
  std::snprintf(labels[0], sizeof(labels[0]), "AUTO-CHECK: %s",
                pocketnt_ui_autocheck_name(st->setup.autocheck));
  std::snprintf(labels[1], sizeof(labels[1]), "CHANNEL: %s",
                pocketnt_ui_channel_name(st->setup.channel));
  std::snprintf(labels[2], sizeof(labels[2]), "THEME: %s",
                pocketnt_ui_theme_name(st->setup.theme));
  std::snprintf(labels[3], sizeof(labels[3]), "DISPLAY SCALE: %d%%",
                st->setup.display_scale_pct);
  std::snprintf(labels[4], sizeof(labels[4]), "RE-CHECK LIVE CHECKS");
  std::snprintf(labels[5], sizeof(labels[5]), "M3 BOOTSTRAP (BUNDLE)");
  std::snprintf(labels[6], sizeof(labels[6]), "M3 LAUNCH PLAN");
  std::snprintf(labels[7], sizeof(labels[7]), "SAF PICKER TO D: PHONE");
  int pc = 0;
  const PocketntProgramEntry* progs = pocketnt_programs_catalog(&pc);
  (void)progs;
  std::snprintf(labels[8], sizeof(labels[8]), "GET PROGRAMS (%d OFFICIAL)",
                pc);
  std::snprintf(labels[9], sizeof(labels[9]), "WINDOW OF ITS OWN");
  std::snprintf(labels[10], sizeof(labels[10]), "ADD TO HOME SCREEN");
  std::snprintf(labels[11], sizeof(labels[11]), "EXPORT DIAGNOSTICS");
  for (int i = 0; i < 12; ++i) {
    bool active = i == 2 && st->setup.theme == POCKETNT_THEME_LIGHT;
    bool enabled = true;
    if (i == 5) enabled = st->live.m3_bundle_present != 0;
    draw_button(c, pal, L.setup_btn[i], s, labels[i], active, enabled);
  }
  draw_notice(c, pal, L, st);
}

void draw_icon_tile(Canvas& c, const Palette& pal, Rect r, int s, int kind,
                    bool crisp) {
  fill_rect(c, r.x, r.y, r.w, r.h, pal.panel2);
  outline(c, r, pal.border, crisp ? 2 : 1);
  // Vector icon drawing stays sharp when display scaling is above 250%.
  int g = s + (crisp ? 1 : 0);
  int gx = r.x + r.w / 2 - 6 * g, gy = r.y + 2 * s;
  if (kind == 1) {
    // Small performance bars.
    for (int i = 0; i < 3; ++i) {
      fill_rect(c, gx + i * 5 * g, gy + (2 - i) * 3 * g, 3 * g,
                (2 + i) * 3 * g, pal.accent);
    }
  } else if (kind == 2) {
    // Original triangle glyph.
    for (int row = 0; row < 5; ++row) {
      fill_rect(c, gx + (4 - row) * g, gy + row * 2 * g, (2 * row + 1) * g,
                g, pal.accent);
    }
  } else {
    // File lines.
    for (int i = 0; i < 4; ++i) {
      fill_rect(c, gx, gy + i * 2 * g, 12 * g, g,
                i == 0 ? pal.accent : pal.text);
    }
  }
}

void render_explorer(Canvas& c, const Palette& pal, const Layout& L,
                     PocketntUiState* st) {
  Rect p = L.explorer_panel;
  int s = L.s;
  draw_card(c, pal, p);
  int x = p.x + L.pad, y = p.y + L.pad, w = p.w - 2 * L.pad;
  draw_fit(c, x, y, w, s, "FILE EXPLORER - C:\\", pal.accent);
  y += L.line;
  draw_fit(c, x, y, w, s, "C:\\", pal.text);
  y += L.line;
  char line[POCKETNT_UI_PATH_MAX + 64];
  std::snprintf(line, sizeof(line), "D: %s",
                st->d_drive_label[0] ? st->d_drive_label
                                     : "NOT MAPPED - USE SAF PICKER");
  draw_fit(c, x, y, w, s, line,
           st->saf_selected ? pal.good : pal.muted);
  y += L.line;
  if (st->saf_selected) {
    draw_fit(c, x, y, w, s,
             "SAF TREE ACCESS GRANTED - NO BROAD STORAGE PERMISSION",
             pal.muted);
    y += L.line;
  }
  std::snprintf(line, sizeof(line), "APP-PRIVATE: %s", st->explorer_path);
  draw_fit(c, x, y, w, s, line, pal.muted);
  y += L.line;
  draw_fit(c, x, y, w, s, "READ ONLY - NEVER RUNS FILES FROM /SDCARD", pal.muted);
  y += L.line + L.pad;
  int bottom = L.explorer_close.y - L.pad;
  int max_lines = (bottom - y) / L.line;
  if (max_lines < 1) max_lines = 1;
  if (!st->explorer_exists) {
    draw_fit(c, x, y, w, s, "EMPTY - PREFIX NOT INSTALLED YET (M3 BLOCKED)",
             pal.warn);
    y += L.line;
    draw_fit(c, x, y, w, s, "C:\\ MAPS TO APP-PRIVATE drive_c", pal.muted);
  } else if (st->explorer_count == 0) {
    draw_fit(c, x, y, w, s, "EMPTY DIRECTORY", pal.muted);
  } else {
    int drawn = 0;
    for (int i = 0; i < st->explorer_count && drawn + 1 < max_lines; ++i) {
      draw_fit(c, x, y, w, s, st->explorer_entries[i], pal.text);
      y += L.line;
      ++drawn;
    }
    if (drawn < st->explorer_count && drawn < max_lines) {
      std::snprintf(line, sizeof(line), "+%d MORE ENTRIES",
                    st->explorer_count - drawn);
      draw_fit(c, x, y, w, s, line, pal.muted);
    }
  }
  draw_button(c, pal, L.explorer_close, s, "CLOSE FILE EXPLORER", false, true);
}

void render_hud_overlay(Canvas& c, const Palette& pal, const Layout& L,
                        PocketntUiState* st) {
  Rect p = L.hud_panel;
  int s = L.s;
  draw_card(c, pal, p);
  int x = p.x + L.pad, y = p.y + L.pad, w = p.w - 2 * L.pad;
  const PocketntUiDevice& d = st->device;
  PocketntUiGuard guard{};
  pocketnt_ui_thermal_guard(&d, &guard);
  char lines[16][256];
  int n = 0;
  std::snprintf(lines[n++], 256, "TASK MANAGER / PERFORMANCE HUD");
  std::snprintf(lines[n++], 256, "ABI: %s %d-BIT  APP: %s", d.abi, d.abi_bits,
                d.app_version[0] ? d.app_version : "0.2.0");
  std::snprintf(lines[n++], 256, "PAGE SIZE: %ld BYTES  16K SHIM: %s",
                d.page_size, d.requires_16k_shim ? "YES" : "NO");
  std::snprintf(lines[n++], 256, "CPU GATE: %s  MISSING: %s", gate_text(d),
                d.cpu_missing[0] ? d.cpu_missing : "(NONE)");
  std::snprintf(lines[n++], 256, "VULKAN: %s  STATUS: %d  PROVIDER: %s",
                d.vk_status_text, d.vk_status, d.provider);
  std::snprintf(lines[n++], 256, "GPU FAMILY: %s  VENDOR: %s 0X%04X",
                d.gpu_family, d.vendor, d.vendor_id);
  std::snprintf(lines[n++], 256, "DEVICE: %s", d.device);
  std::snprintf(lines[n++], 256, "DRIVER: %s", d.driver);
  std::snprintf(lines[n++], 256,
                "API: %u.%u.%u  SURFACE: %s  SINGLE-PROCESS: %s",
                d.api_major, d.api_minor, d.api_patch,
                d.android_surface ? "YES" : "NO",
                d.single_process ? "YES" : "NO");
  std::snprintf(lines[n++], 256, "BCn: %s  SOFTWARE VULKAN: %s  TURNIP: %s",
                d.bcn ? "YES" : "NO", d.software ? "YES" : "NO",
                d.turnip_installed ? "YES" : "NO");
  std::snprintf(lines[n++], 256, "RAM TOTAL: %d MB  AVAILABLE: %d MB",
                d.ram_total_mb, d.ram_avail_mb);
  std::snprintf(lines[n++], 256,
                "BATTERY: %s  NETWORK: %s  THERMAL: %s",
                d.battery_pct >= 0 ? "SEE TASKBAR" : "UNKNOWN",
                pocketnt_ui_network_name(d.network_state),
                pocketnt_ui_thermal_name(d.thermal_status));
  std::snprintf(lines[n++], 256, "GUARD: %s", guard.message);
  std::snprintf(lines[n++], 256, "RUNTIME: M3 BLOCKED - NO GAME PROCESS");
  std::snprintf(lines[n++], 256,
                "EXPORT: DEVICE REPORT + LAST CRASH LOG - NO PERSONAL DATA");
  int max_lines = (L.hud_export.y - L.pad - y) / L.line;
  for (int i = 0; i < n && i < max_lines; ++i) {
    draw_fit(c, x, y, w, s, lines[i], i == 0 ? pal.accent : pal.text);
    y += L.line;
  }
  draw_button(c, pal, L.hud_export, s, "EXPORT DIAGNOSTIC BUNDLE", false, true);
  draw_button(c, pal, L.hud_close, s, "CLOSE TASK MANAGER", false, true);
}

void render_start_menu(Canvas& c, const Palette& pal, const Layout& L,
                       PocketntUiState* st) {
  Rect m = L.start_menu;
  int s = L.s;
  draw_card(c, pal, m);
  draw_fit(c, m.x + L.pad, m.y + L.pad, m.w - 2 * L.pad, s,
           "START - POCKETNT LAB", pal.accent);
  const char* labels[6] = {
      "HOME / LIBRARY", "SETUP & UPDATES", "FILE EXPLORER (C:\\)",
      "TASK MANAGER HUD", nullptr,
      st->smoke_mode ? "BACK TO VULKAN VIEW" : "EXIT POCKETNT LAB"};
  char theme_label[48];
  std::snprintf(theme_label, sizeof(theme_label), "THEME: %s",
                pocketnt_ui_theme_name(st->setup.theme));
  for (int i = 0; i < 6; ++i) {
    const char* label = i == 4 ? theme_label : labels[i];
    draw_button(c, pal, L.start_item[i], s, label, false, true);
  }
}

void render_desktop(Canvas& c, const Palette& pal, const Layout& L,
                    PocketntUiState* st) {
  int s = L.s;
  Rect d = L.desk;
  fill_rect(c, d.x, d.y + d.h * 2 / 3, d.w, d.h / 3, pal.desktop_band);
  fill_rect(c, d.x, d.y + d.h * 4 / 5, d.w, d.h / 5, pal.desktop_sun);
  fill_rect(c, d.x + d.w * 2 / 3, d.y, d.w / 3, d.h / 12, pal.desktop_band);

  const char* icon_labels[3] = {"FILES", "TASK HUD", "GAMES"};
  bool crisp = pocketnt_ui_display_crisp_icons(st->setup.display_scale_pct) != 0;
  for (int i = 0; i < 3; ++i) {
    Rect r = L.icon[i];
    draw_icon_tile(c, pal, r, s, i, crisp);
    draw_fit(c, r.x, r.y + 25 * s, r.w, s, icon_labels[i], pal.text);
  }

  const PocketntUiDevice& dev = st->device;
  PocketntUiGuard guard{};
  pocketnt_ui_thermal_guard(&dev, &guard);
  Rect hw = L.hud_widget;
  draw_card(c, pal, hw);
  int x = hw.x + L.pad, y = hw.y + L.pad, w = hw.w - 2 * L.pad;
  char line[256];
  draw_fit(c, x, y, w, s, "PERFORMANCE HUD - LIVE", pal.accent);
  y += L.line;
  std::snprintf(line, sizeof(line), "PAGE: %ld B  16K SHIM: %s", dev.page_size,
                dev.requires_16k_shim ? "YES" : "NO");
  draw_fit(c, x, y, w, s, line, pal.text);
  y += L.line;
  std::snprintf(line, sizeof(line), "CPU: %s %d-BIT  GATE: %s", dev.abi,
                dev.abi_bits, gate_text(dev));
  draw_fit(c, x, y, w, s, line, pal.text);
  y += L.line;
  std::snprintf(line, sizeof(line), "GPU: %s",
                dev.device[0] ? dev.device : (dev.vendor[0] ? dev.vendor : "UNKNOWN"));
  draw_fit(c, x, y, w, s, line, pal.text);
  y += L.line;
  std::snprintf(line, sizeof(line), "FAMILY: %s  PROVIDER: %s",
                dev.gpu_family, dev.provider[0] ? dev.provider : "UNKNOWN");
  draw_fit(c, x, y, w, s, line, pal.muted);
  y += L.line;
  std::snprintf(line, sizeof(line), "DRIVER: %s",
                dev.driver[0] ? dev.driver : "UNKNOWN");
  draw_fit(c, x, y, w, s, line, pal.text);
  y += L.line;
  std::snprintf(line, sizeof(line), "API: %u.%u.%u  SURFACE: %s  SINGLE: %s",
                dev.api_major, dev.api_minor, dev.api_patch,
                dev.android_surface ? "YES" : "NO",
                dev.single_process ? "YES" : "NO");
  draw_fit(c, x, y, w, s, line, pal.text);
  y += L.line;
  char bat[16];
  if (dev.battery_pct >= 0) std::snprintf(bat, sizeof(bat), "%d%%", dev.battery_pct);
  else std::snprintf(bat, sizeof(bat), "--");
  std::snprintf(line, sizeof(line), "RAM: %d/%d MB  BAT: %s",
                dev.ram_avail_mb, dev.ram_total_mb, bat);
  draw_fit(c, x, y, w, s, line, pal.text);
  y += L.line;
  std::snprintf(line, sizeof(line), "THERMAL: %s  %s",
                pocketnt_ui_thermal_name(dev.thermal_status),
                guard.level > 0 ? "GUARD ACTIVE" : "GUARD NORMAL");
  draw_fit(c, x, y, w, s, line, guard.level > 0 ? pal.warn : pal.good);
  y += L.line;
  std::snprintf(line, sizeof(line), "BCn: %s  SOFTWARE VK: %s  TURNIP: %s",
                dev.bcn ? "YES" : "NO", dev.software ? "YES" : "NO",
                dev.turnip_installed ? "YES" : "NO");
  draw_fit(c, x, y, w, s, line, pal.muted);

  if (st->notice[0]) {
    char notice[POCKETNT_UI_MSG_MAX + 16];
    std::snprintf(notice, sizeof(notice), "LAST: %s", st->notice);
    int ny = hw.y + hw.h + L.pad;
    if (ny + L.line < L.taskbar.y) {
      draw_fit(c, d.x, ny, d.w, s, notice, pal.warn);
    }
  }

  draw_card(c, pal, L.taskbar);
  draw_button(c, pal, L.start_btn, s, "START",
              st->start_menu_open, true);
  const char* task_labels[3] = {"HOME", "SETUP", "FILES"};
  for (int i = 0; i < 3; ++i) {
    draw_button(c, pal, L.task_item[i], s, task_labels[i], false, true);
  }
  char tray[64];
  if (dev.battery_pct >= 0) {
    std::snprintf(tray, sizeof(tray), "%02d:%02d BAT %d%% %s", dev.hour,
                  dev.minute, dev.battery_pct, net_short(dev.network_state));
  } else {
    std::snprintf(tray, sizeof(tray), "%02d:%02d BAT-- %s", dev.hour,
                  dev.minute, net_short(dev.network_state));
  }
  int tw = text_px(tray, s);
  int tx = L.taskbar.x + L.taskbar.w - L.pad - tw;
  int ty = L.taskbar.y + (L.taskbar.h - 7 * s) / 2;
  if (tx < L.task_item[2].x + L.task_item[2].w + L.pad) {
    tx = L.task_item[2].x + L.task_item[2].w + L.pad;
  }
  draw_fit(c, tx, ty, L.taskbar.x + L.taskbar.w - L.pad - tx, s, tray,
           pal.muted);

  if (st->explorer_open) render_explorer(c, pal, L, st);
  else if (st->hud_open) render_hud_overlay(c, pal, L, st);
  if (st->start_menu_open) render_start_menu(c, pal, L, st);
}

int next_display_scale(int pct) {
  if (pct < POCKETNT_UI_SCALE_MIN) pct = POCKETNT_UI_SCALE_MIN;
  if (pct >= POCKETNT_UI_SCALE_MAX) return POCKETNT_UI_SCALE_MIN;
  int next = ((pct / 25) + 1) * 25;
  if (next < POCKETNT_UI_SCALE_MIN) next = POCKETNT_UI_SCALE_MIN;
  if (next > POCKETNT_UI_SCALE_MAX) next = POCKETNT_UI_SCALE_MAX;
  return next;
}

void handle_sheet_action(PocketntUiState* st, int action) {
  int g = st->sheet_game;
  if (g < 0 || g >= st->game_count) return;
  switch (action) {
    case 0:
    case 1:
    case 2:
    case 3:
    case 4:
    case 5:
      pocketnt_ui_cycle_setting(st, g, action);
      break;
    case 6:
      pocketnt_ui_mark_last_good(st, g);
      break;
    case 7:
      pocketnt_ui_clear_safe_mode(st, g);
      break;
    case 8:
      pocketnt_ui_backup_save(st, g, 0);
      break;
    case 9:
      pocketnt_ui_backup_restore(st, g, 0);
      break;
    case 10:
      pocketnt_ui_backup_save(st, g, 1);
      break;
    case 11:
      pocketnt_ui_backup_restore(st, g, 1);
      break;
    default:
      break;
  }
}

}  // namespace

extern "C" int pocketnt_ui_render(PocketntUiState* st,
                                  PocketntUiCanvas* cv) {
  if (!st || !cv || !cv->pixels || cv->width <= 0 || cv->height <= 0) {
    return -1;
  }
  Canvas c{cv->pixels, cv->width, cv->height};
  Palette pal = make_palette(st->setup.theme);
  Layout L = build_layout(st, cv->width, cv->height);
  clear_canvas(c, st->screen == POCKETNT_UI_SCREEN_DESKTOP ? pal.desktop_bg
                                                           : pal.bg);
  const char* tabs[3] = {"HOME", "SETUP", "DESKTOP"};
  for (int i = 0; i < 3; ++i) {
    draw_button(c, pal, L.tab[i], L.s, tabs[i], st->screen == i, true);
  }
  if (st->screen == POCKETNT_UI_SCREEN_SETUP) {
    render_setup(c, pal, L, st);
  } else if (st->screen == POCKETNT_UI_SCREEN_DESKTOP) {
    render_desktop(c, pal, L, st);
  } else {
    render_home(c, pal, L, st);
  }
  return 0;
}

extern "C" int pocketnt_ui_tap(PocketntUiState* st, int width, int height,
                               int x, int y) {
  if (!st || width <= 0 || height <= 0) return 0;
  st->notice[0] = '\0';
  Layout L = build_layout(st, width, height);
  for (int i = 0; i < 3; ++i) {
    if (hit(L.tab[i], x, y)) {
      st->screen = i;
      st->sheet_game = -1;
      st->start_menu_open = 0;
      st->explorer_open = 0;
      st->hud_open = 0;
      if (i == POCKETNT_UI_SCREEN_DESKTOP) pocketnt_ui_refresh_explorer(st);
      return 1;
    }
  }
  if (st->screen == POCKETNT_UI_SCREEN_DESKTOP) {
    if (hit(L.start_btn, x, y)) {
      st->start_menu_open = !st->start_menu_open;
      st->explorer_open = 0;
      st->hud_open = 0;
      return 1;
    }
    for (int i = 0; i < 3; ++i) {
      if (hit(L.task_item[i], x, y)) {
        if (i == 0) {
          st->screen = POCKETNT_UI_SCREEN_HOME;
        } else if (i == 1) {
          st->screen = POCKETNT_UI_SCREEN_SETUP;
        } else {
          st->screen = POCKETNT_UI_SCREEN_DESKTOP;
          st->start_menu_open = 0;
          st->hud_open = 0;
          st->explorer_open = 1;
          pocketnt_ui_refresh_explorer(st);
        }
        return 1;
      }
    }
    if (st->start_menu_open) {
      int chosen = -1;
      for (int i = 0; i < 6; ++i) {
        if (hit(L.start_item[i], x, y)) chosen = i;
      }
      if (chosen < 0) return 0;
      st->start_menu_open = 0;
      if (chosen == 0) {
        st->screen = POCKETNT_UI_SCREEN_HOME;
      } else if (chosen == 1) {
        st->screen = POCKETNT_UI_SCREEN_SETUP;
      } else if (chosen == 2) {
        st->explorer_open = 1;
        st->hud_open = 0;
        pocketnt_ui_refresh_explorer(st);
      } else if (chosen == 3) {
        st->hud_open = 1;
        st->explorer_open = 0;
      } else if (chosen == 4) {
        st->setup.theme = (st->setup.theme + 1) % 2;
      } else if (chosen == 5) {
        st->exit_requested = 1;
      }
      return 1;
    }
    if (st->explorer_open) {
      if (hit(L.explorer_close, x, y)) {
        st->explorer_open = 0;
        return 1;
      }
      return 0;
    }
    if (st->hud_open) {
      if (hit(L.hud_close, x, y)) {
        st->hud_open = 0;
        return 1;
      }
      if (hit(L.hud_export, x, y)) {
        pocketnt_ui_export_diagnostics(st);
        return 1;
      }
      return 0;
    }
    for (int i = 0; i < 3; ++i) {
      if (hit(L.icon[i], x, y)) {
        if (i == 0) {
          st->explorer_open = 1;
          pocketnt_ui_refresh_explorer(st);
        } else if (i == 1) {
          st->hud_open = 1;
        } else {
          st->screen = POCKETNT_UI_SCREEN_HOME;
        }
        return 1;
      }
    }
    return 0;
  }
  if (st->screen == POCKETNT_UI_SCREEN_HOME) {
    if (st->sheet_game >= 0 && st->sheet_game < st->game_count) {
      for (int i = 0; i < 12; ++i) {
        if (hit(L.sheet_btn[i], x, y)) {
          handle_sheet_action(st, i);
          return 1;
        }
      }
      if (hit(L.sheet_close, x, y)) {
        st->sheet_game = -1;
        return 1;
      }
      return 0;
    }
    if (hit(L.add_btn, x, y)) {
      st->saf_picker_request = 1;
      std::snprintf(st->notice, sizeof(st->notice),
                    "SAF FOLDER PICKER REQUESTED - SELECT PHONE STORAGE AS D:");
      return 1;
    }
    for (int i = 0; i < L.game_rows; ++i) {
      if (hit(L.game_row[i], x, y)) {
        st->sheet_game = i;
        return 1;
      }
    }
    return 0;
  }
  if (st->screen == POCKETNT_UI_SCREEN_SETUP) {
    if (hit(L.setup_btn[0], x, y)) {
      st->setup.autocheck = (st->setup.autocheck + 1) % 3;
      std::snprintf(st->notice, sizeof(st->notice), "AUTO-CHECK: %s",
                    pocketnt_ui_autocheck_name(st->setup.autocheck));
      return 1;
    }
    if (hit(L.setup_btn[1], x, y)) {
      st->setup.channel = (st->setup.channel + 1) % 2;
      std::snprintf(st->notice, sizeof(st->notice), "CHANNEL: %s",
                    pocketnt_ui_channel_name(st->setup.channel));
      return 1;
    }
    if (hit(L.setup_btn[2], x, y)) {
      st->setup.theme = (st->setup.theme + 1) % 2;
      std::snprintf(st->notice, sizeof(st->notice), "THEME: %s",
                    pocketnt_ui_theme_name(st->setup.theme));
      return 1;
    }
    if (hit(L.setup_btn[3], x, y)) {
      int next = next_display_scale(st->setup.display_scale_pct);
      pocketnt_ui_set_display_scale(st, next);
      std::snprintf(st->notice, sizeof(st->notice),
                    "DISPLAY SCALE: %d%% (100-350%% CLAMP)%s", next,
                    pocketnt_ui_display_crisp_icons(next)
                        ? " - CRISP VECTOR ICONS" : "");
      return 1;
    }
    if (hit(L.setup_btn[4], x, y)) {
      pocketnt_ui_refresh_live_checks(st);
      std::snprintf(st->notice, sizeof(st->notice), "LIVE CHECKS: %s",
                    st->live.m3_status);
      return 1;
    }
    if (hit(L.setup_btn[5], x, y)) {
      if (st->live.m3_bundle_present) {
        st->m3_bootstrap_request = 1;
        std::snprintf(st->notice, sizeof(st->notice),
                      "M3 BOOTSTRAP REQUESTED - APP-PRIVATE STAGE ONLY");
      } else {
        pocketnt_ui_refresh_live_checks(st);
        std::snprintf(st->notice, sizeof(st->notice),
                      "M3 BUNDLE MISSING - STAGE proton-11.0-3-arm64ec.wcp");
      }
      return 1;
    }
    if (hit(L.setup_btn[6], x, y)) {
      st->m3_launch_request = 1;
      std::snprintf(st->notice, sizeof(st->notice),
                    "M3 LAUNCH PLAN REQUESTED - HOST CONTRACT ONLY");
      return 1;
    }
    if (hit(L.setup_btn[7], x, y)) {
      st->saf_picker_request = 1;
      std::snprintf(st->notice, sizeof(st->notice),
                    "SAF FOLDER PICKER REQUESTED - SELECT PHONE STORAGE AS D:");
      return 1;
    }
    if (hit(L.setup_btn[8], x, y)) {
      int pc = 0;
      pocketnt_programs_catalog(&pc);
      std::snprintf(st->notice, sizeof(st->notice),
                    "GET PROGRAMS: %d OFFICIAL URLS - SHA-256 PIN REQUIRED",
                    pc);
      return 1;
    }
    if (hit(L.setup_btn[9], x, y)) {
      st->own_window_request = 1;
      std::snprintf(st->notice, sizeof(st->notice),
                    "WINDOW OF ITS OWN REQUESTED - SEPARATE TASK CARD");
      return 1;
    }
    if (hit(L.setup_btn[10], x, y)) {
      st->pin_shortcut_request = 1;
      std::snprintf(st->notice, sizeof(st->notice),
                    "ADD TO HOME SCREEN REQUESTED - PINNED SHORTCUT");
      return 1;
    }
    if (hit(L.setup_btn[11], x, y)) {
      pocketnt_ui_export_diagnostics(st);
      return 1;
    }
    return 0;
  }
  return 0;
}
