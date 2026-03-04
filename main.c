#include <ctype.h>
#include <dirent.h>
#include <libndls.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "gfx.h"
#include "settings.h"

#define COL_BG g_default_theme.bg
#define COL_FG g_default_theme.fg
#define COL_HDR g_default_theme.title_bg
#define COL_HDR_FG g_default_theme.title_fg
#define COL_SEL_BG g_default_theme.accent
#define COL_SEL_FG g_default_theme.accent_text
#define COL_DIR_FG g_default_theme.accent
#define COL_BORDER g_default_theme.border_light

#define HEADER_H 14
#define ROW_H 11
#define LIST_Y (HEADER_H + 2)
#define LIST_H (GFX_H - HEADER_H - 4)
#define ROWS_VISIBLE (LIST_H / ROW_H)
#define LIST_X 2
#define LIST_W (GFX_W - 4)

#define GRID_COLS 6
#define GRID_ROWS 4
#define GRID_ITEMS 24

#define MAX_ENTRIES 512
#define MAX_PATH 512
#define MAX_NAME 256

typedef struct {
  char name[MAX_NAME];
  char fullpath[MAX_PATH];
  int is_dir;
  size_t size;
} Entry;

static Entry entries[MAX_ENTRIES];
static int num_entries = 0;

static char clipboard_path[MAX_PATH] = {0};
static int clipboard_is_cut = 0;

// Global toggle for the hidden "God Mode"
static int g_protection_disabled = 0;

/* ------------------------------------------------------------------ */
/* Core Utilities                                                     */
/* ------------------------------------------------------------------ */

static int str_cmp_ci(const char *a, const char *b) {
  while (*a && *b) {
    int d = tolower((unsigned char)*a) - tolower((unsigned char)*b);
    if (d)
      return d;
    a++;
    b++;
  }
  return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

static int is_protected(const char *path) {
  if (g_protection_disabled)
    return 0;

  const char *p = path;
  while (*p == '/')
    p++;
  if (strncmp(p, "documents", 9) != 0)
    return 1;
  if (p[9] != '/' && p[9] != '\0')
    return 1;
  if (p[9] == '\0' || (p[9] == '/' && p[10] == '\0'))
    return 1;
  return 0;
}

static int rm_rf(const char *path) {
  struct stat st;
  if (stat(path, &st) != 0)
    return -1;

  if (S_ISDIR(st.st_mode)) {
    DIR *d = opendir(path);
    if (d) {
      struct dirent *p;
      while ((p = readdir(d))) {
        if (!strcmp(p->d_name, ".") || !strcmp(p->d_name, ".."))
          continue;
        char buf[MAX_PATH * 2 + 64];
        snprintf(buf, sizeof(buf), "%s/%s", path, p->d_name);
        rm_rf(buf);
      }
      closedir(d);
    }
    return rmdir(path);
  }
  return unlink(path);
}

static int cp_file(const char *src, const char *dst) {
  FILE *fs = fopen(src, "rb");
  if (!fs)
    return -1;
  FILE *fd = fopen(dst, "wb");
  if (!fd) {
    fclose(fs);
    return -1;
  }

  char buf[4096];
  size_t n;
  while ((n = fread(buf, 1, sizeof(buf), fs)) > 0) {
    fwrite(buf, 1, n, fd);
  }

  fclose(fs);
  fclose(fd);
  return 0;
}

static void get_assoc_program(const char *filename, char *buf, size_t max_len) {
  buf[0] = '\0';
  const char *last_dot = strrchr(filename, '.');
  if (!last_dot || last_dot == filename)
    return;

  char search_str[64];

  if (strcmp(last_dot, ".tns") == 0) {
    const char *prev_dot = NULL;
    for (const char *p = filename; p < last_dot; p++) {
      if (*p == '.')
        prev_dot = p;
    }

    if (prev_dot && prev_dot != filename) {
      int ext_len = last_dot - prev_dot - 1;
      snprintf(search_str, sizeof(search_str), "ext.%.*s=", ext_len,
               prev_dot + 1);
    } else {
      snprintf(search_str, sizeof(search_str), "ext.tns=");
    }
  } else {
    snprintf(search_str, sizeof(search_str), "ext.%s=", last_dot + 1);
  }

  FILE *f = fopen("/documents/ndless/ndless.cfg.tns", "r");
  if (!f)
    return;

  char line[256];
  size_t search_len = strlen(search_str);

  while (fgets(line, sizeof(line), f)) {
    if (strncmp(line, search_str, search_len) == 0) {
      char *val = line + search_len;
      char *nl = strchr(val, '\n');
      if (nl)
        *nl = '\0';
      char *cr = strchr(val, '\r');
      if (cr)
        *cr = '\0';

      strncpy(buf, val, max_len - 1);
      buf[max_len - 1] = '\0';
      break;
    }
  }
  fclose(f);
}

static void count_dir_items(const char *path, int *out_files, int *out_dirs) {
  *out_files = 0;
  *out_dirs = 0;
  DIR *d = opendir(path);
  if (!d)
    return;

  struct dirent *de;
  while ((de = readdir(d)) != NULL) {
    if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
      continue;

    char fullpath[MAX_PATH * 2 + 64];
    if (strcmp(path, "/") == 0) {
      snprintf(fullpath, sizeof(fullpath), "/%s", de->d_name);
    } else {
      snprintf(fullpath, sizeof(fullpath), "%s/%s", path, de->d_name);
    }

    struct stat st;
    if (stat(fullpath, &st) == 0) {
      if (S_ISDIR(st.st_mode))
        (*out_dirs)++;
      else
        (*out_files)++;
    }
  }
  closedir(d);
}

static void format_size_short(size_t size, char *buf, size_t max_len) {
  if (size < 1024) {
    snprintf(buf, max_len, "%lu B", (unsigned long)size);
  } else if (size < 1024 * 1024) {
    snprintf(buf, max_len, "%lu.%02lu KB", (unsigned long)(size / 1024),
             (unsigned long)((size % 1024) * 100 / 1024));
  } else {
    snprintf(buf, max_len, "%lu.%02lu MB", (unsigned long)(size / 1048576),
             (unsigned long)((size % 1048576) * 100 / 1048576));
  }
}

static char get_alpha_key(void) {
  if (isKeyPressed(KEY_NSPIRE_A))
    return 'a';
  if (isKeyPressed(KEY_NSPIRE_B))
    return 'b';
  if (isKeyPressed(KEY_NSPIRE_C))
    return 'c';
  if (isKeyPressed(KEY_NSPIRE_D))
    return 'd';
  if (isKeyPressed(KEY_NSPIRE_E))
    return 'e';
  if (isKeyPressed(KEY_NSPIRE_F))
    return 'f';
  if (isKeyPressed(KEY_NSPIRE_G))
    return 'g';
  if (isKeyPressed(KEY_NSPIRE_H))
    return 'h';
  if (isKeyPressed(KEY_NSPIRE_I))
    return 'i';
  if (isKeyPressed(KEY_NSPIRE_J))
    return 'j';
  if (isKeyPressed(KEY_NSPIRE_K))
    return 'k';
  if (isKeyPressed(KEY_NSPIRE_L))
    return 'l';
  if (isKeyPressed(KEY_NSPIRE_M))
    return 'm';
  if (isKeyPressed(KEY_NSPIRE_N))
    return 'n';
  if (isKeyPressed(KEY_NSPIRE_O))
    return 'o';
  if (isKeyPressed(KEY_NSPIRE_P))
    return 'p';
  if (isKeyPressed(KEY_NSPIRE_Q))
    return 'q';
  if (isKeyPressed(KEY_NSPIRE_R))
    return 'r';
  if (isKeyPressed(KEY_NSPIRE_S))
    return 's';
  if (isKeyPressed(KEY_NSPIRE_T))
    return 't';
  if (isKeyPressed(KEY_NSPIRE_U))
    return 'u';
  if (isKeyPressed(KEY_NSPIRE_V))
    return 'v';
  if (isKeyPressed(KEY_NSPIRE_W))
    return 'w';
  if (isKeyPressed(KEY_NSPIRE_X))
    return 'x';
  if (isKeyPressed(KEY_NSPIRE_Y))
    return 'y';
  if (isKeyPressed(KEY_NSPIRE_Z))
    return 'z';
  return 0;
}

/* ------------------------------------------------------------------ */
/* Directory Loading & Rendering                                      */
/* ------------------------------------------------------------------ */

static int entry_cmp(const void *a, const void *b) {
  const Entry *ea = (const Entry *)a;
  const Entry *eb = (const Entry *)b;

  if (g_settings.sort_dirs_first) {
    if (ea->is_dir != eb->is_dir)
      return eb->is_dir - ea->is_dir;
  }

  int cmp = 0;
  if (g_settings.sort_mode == 1) {
    if (ea->size != eb->size)
      cmp = (ea->size > eb->size) ? 1 : -1;
  } else if (g_settings.sort_mode == 2 && !ea->is_dir && !eb->is_dir) {
    const char *extA = strrchr(ea->name, '.');
    const char *extB = strrchr(eb->name, '.');
    if (extA && extB)
      cmp = str_cmp_ci(extA, extB);
    else if (extA)
      cmp = -1;
    else if (extB)
      cmp = 1;
  }

  if (cmp == 0)
    cmp = str_cmp_ci(ea->name, eb->name);

  return g_settings.sort_descending ? -cmp : cmp;
}

static void load_dir(const char *path) {
  DIR *d = opendir(path);
  num_entries = 0;
  if (!d)
    return;

  if (strcmp(path, "/") != 0) {
    strncpy(entries[0].name, "../  (parent)", MAX_NAME - 1);
    strncpy(entries[0].fullpath, path, MAX_PATH - 1);
    char *slash = strrchr(entries[0].fullpath, '/');
    if (slash && slash != entries[0].fullpath)
      *slash = '\0';
    else
      strcpy(entries[0].fullpath, "/");
    entries[0].is_dir = 1;
    entries[0].size = 0;
    num_entries = 1;
  }

  struct dirent *de;
  while ((de = readdir(d)) != NULL && num_entries < MAX_ENTRIES) {
    if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
      continue;
    if (!g_settings.show_hidden_files && de->d_name[0] == '.')
      continue;

    char fullpath[MAX_PATH * 2 + 64];
    if (strcmp(path, "/") == 0) {
      snprintf(fullpath, sizeof(fullpath), "/%s", de->d_name);
    } else {
      snprintf(fullpath, sizeof(fullpath), "%s/%s", path, de->d_name);
    }

    struct stat st;
    int is_dir = 0;
    size_t fsize = 0;
    if (stat(fullpath, &st) == 0) {
      if (S_ISDIR(st.st_mode))
        is_dir = 1;
      fsize = st.st_size;
    }

    strncpy(entries[num_entries].name, de->d_name, MAX_NAME - 1);
    strncpy(entries[num_entries].fullpath, fullpath, MAX_PATH - 1);
    entries[num_entries].is_dir = is_dir;
    entries[num_entries].size = fsize;
    num_entries++;
  }
  closedir(d);

  if (num_entries > 0) {
    int start_idx = (strcmp(path, "/") != 0) ? 1 : 0;
    if (num_entries - start_idx > 1) {
      qsort(&entries[start_idx], num_entries - start_idx, sizeof(Entry),
            entry_cmp);
    }
  }
}

static void render(const char *path, int cursor, int scroll) {
  int view_mode = g_settings.view_mode;
  static int anim_tick = 0;
  static int last_cursor = -1;

  if (cursor != last_cursor) {
    anim_tick = 0;
    last_cursor = cursor;
  }
  anim_tick++;

  gfx_fillrect(0, 0, GFX_W, GFX_H, COL_BG);
  gfx_fillrect(0, 0, GFX_W, HEADER_H, COL_HDR);

  char disp_path[MAX_PATH + 128];
  const char *clean_path = path;
  while (*clean_path == '/')
    clean_path++;

  char warn_buf[32] = "";
  if (g_protection_disabled) {
    strcpy(warn_buf, " [UNPROTECTED]");
  }

  if (clipboard_path[0] != '\0') {
    snprintf(disp_path, sizeof(disp_path), "/%s%s  [Clipboard: %s]", clean_path,
             warn_buf, strrchr(clipboard_path, '/') + 1);
  } else {
    snprintf(disp_path, sizeof(disp_path), "/%s%s", clean_path, warn_buf);
  }

  gfx_drawstr_clipped(4, (HEADER_H - GFX_FONT_H) / 2, disp_path, COL_HDR_FG,
                      COL_HDR, GFX_W - 8);

  if (view_mode == 0) {
    int has_scrollbar = (num_entries > ROWS_VISIBLE);
    int sep_x = GFX_W - 70 - (has_scrollbar ? 4 : 0);

    for (int i = 0; i < ROWS_VISIBLE; i++) {
      int idx = scroll + i;
      if (idx >= num_entries)
        break;

      int y = LIST_Y + i * ROW_H;
      int is_sel = (idx == cursor);

      uint16_t bg = is_sel ? COL_SEL_BG : COL_BG;
      uint16_t fg =
          is_sel ? COL_SEL_FG : (entries[idx].is_dir ? COL_DIR_FG : COL_FG);

      gfx_fillrect(0, y, GFX_W, ROW_H, bg);

      int text_x = 8;
      if (is_protected(entries[idx].fullpath)) {
        gfx_draw_lock(8, y + 1, fg, bg);
        text_x += 12;
      }

      char sz_str[32];
      if (entries[idx].is_dir) {
        strcpy(sz_str, "DIR");
      } else {
        format_size_short(entries[idx].size, sz_str, sizeof(sz_str));
      }

      int sz_w = strlen(sz_str) * GFX_CHAR_W;
      int sz_x = GFX_W - (has_scrollbar ? 4 : 0) - sz_w - 4;

      int max_name_w = sep_x - text_x - 4;
      int str_w = strlen(entries[idx].name) * GFX_CHAR_W;

      if (str_w <= max_name_w) {
        gfx_drawstr_clipped(text_x, y + 1, entries[idx].name, fg, bg,
                            max_name_w);
      } else {
        if (is_sel) {
          int max_scroll = str_w - max_name_w;
          int cycle = max_scroll * 2 + 60;
          int pos = anim_tick % cycle;
          int off_x = 0;

          if (pos < 30)
            off_x = 0;
          else if (pos < 30 + max_scroll)
            off_x = pos - 30;
          else if (pos < 60 + max_scroll)
            off_x = max_scroll;
          else
            off_x = max_scroll - (pos - 60 - max_scroll);

          gfx_set_clip(text_x, y + 1, max_name_w, GFX_FONT_H);
          gfx_drawstr(text_x - off_x, y + 1, entries[idx].name, fg, bg);
          gfx_clear_clip();
        } else {
          int max_chars = max_name_w / GFX_CHAR_W;
          char trunc[MAX_NAME];
          if (max_chars > 3) {
            strncpy(trunc, entries[idx].name, max_chars - 3);
            trunc[max_chars - 3] = '\0';
            strcat(trunc, "...");
          } else {
            strcpy(trunc, "...");
          }
          gfx_drawstr_clipped(text_x, y + 1, trunc, fg, bg, max_name_w);
        }
      }

      gfx_drawstr_clipped(sz_x, y + 1, sz_str, fg, bg, sz_w);
    }

    gfx_vline(sep_x, LIST_Y, LIST_H, COL_BORDER);

    if (has_scrollbar) {
      int bt = LIST_H;
      int bh = bt * ROWS_VISIBLE / num_entries;
      if (bh < 4)
        bh = 4;
      int ms = num_entries - ROWS_VISIBLE;
      int by = LIST_Y + (bt - bh) * scroll / (ms > 0 ? ms : 1);
      gfx_fillrect(GFX_W - 4, LIST_Y, 3, bt, g_default_theme.item_bg);
      gfx_fillrect(GFX_W - 4, by, 3, bh, COL_BORDER);
    }
  } else {
    int cell_w = (GFX_W - 4) / GRID_COLS;
    int cell_h = LIST_H / GRID_ROWS;

    for (int i = 0; i < GRID_ITEMS; i++) {
      int idx = scroll + i;
      if (idx >= num_entries)
        break;

      int col = i % GRID_COLS;
      int row = i / GRID_COLS;
      int x = col * cell_w;
      int y = LIST_Y + row * cell_h;
      int is_sel = (idx == cursor);

      uint16_t bg = is_sel ? COL_SEL_BG : COL_BG;
      uint16_t fg =
          is_sel ? COL_SEL_FG : (entries[idx].is_dir ? COL_DIR_FG : COL_FG);

      gfx_fillrect(x, y, cell_w, cell_h, bg);

      if (is_protected(entries[idx].fullpath)) {
        gfx_draw_lock(x + 4, y + 4, fg, bg);
      }

      int icon_x = x + (cell_w - 24) / 2;
      int icon_y = y + 8;

      if (entries[idx].is_dir) {
        gfx_fillrect(icon_x, icon_y + 4, 24, 16, fg);
        gfx_fillrect(icon_x, icon_y, 10, 4, fg);
      } else {
        gfx_fillrect(icon_x + 3, icon_y, 18, 22, fg);
        gfx_fillrect(icon_x + 5, icon_y + 2, 14, 18, bg);
        gfx_hline(icon_x + 7, icon_y + 6, 10, fg);
        gfx_hline(icon_x + 7, icon_y + 10, 10, fg);
        gfx_hline(icon_x + 7, icon_y + 14, 10, fg);
        gfx_hline(icon_x + 7, icon_y + 18, 10, fg);
      }

      int text_y = y + cell_h - GFX_FONT_H - 4;
      int max_tw = cell_w - 4;
      int str_w = strlen(entries[idx].name) * GFX_CHAR_W;

      if (str_w <= max_tw) {
        gfx_drawstr_clipped(x + 2, text_y, entries[idx].name, fg, bg, max_tw);
      } else {
        if (is_sel) {
          int max_scroll = str_w - max_tw;
          int cycle = max_scroll * 2 + 60;
          int pos = anim_tick % cycle;
          int off_x = 0;

          if (pos < 30)
            off_x = 0;
          else if (pos < 30 + max_scroll)
            off_x = pos - 30;
          else if (pos < 60 + max_scroll)
            off_x = max_scroll;
          else
            off_x = max_scroll - (pos - 60 - max_scroll);

          gfx_set_clip(x + 2, text_y, max_tw, GFX_FONT_H);
          gfx_drawstr(x + 2 - off_x, text_y, entries[idx].name, fg, bg);
          gfx_clear_clip();
        } else {
          int max_chars = max_tw / GFX_CHAR_W;
          char trunc[MAX_NAME];
          if (max_chars > 3) {
            strncpy(trunc, entries[idx].name, max_chars - 3);
            trunc[max_chars - 3] = '\0';
            strcat(trunc, "...");
          } else {
            strcpy(trunc, "...");
          }
          gfx_drawstr_clipped(x + 2, text_y, trunc, fg, bg, max_tw);
        }
      }
    }

    if (num_entries > GRID_ITEMS) {
      int rows_total = (num_entries + (GRID_COLS - 1)) / GRID_COLS;
      int bt = LIST_H;
      int bh = bt * GRID_ROWS / rows_total;
      if (bh < 4)
        bh = 4;
      int ms = rows_total - GRID_ROWS;
      int cur_scroll_row = scroll / GRID_COLS;
      int by = LIST_Y + (bt - bh) * cur_scroll_row / (ms > 0 ? ms : 1);

      gfx_fillrect(GFX_W - 4, LIST_Y, 3, bt, g_default_theme.item_bg);
      gfx_fillrect(GFX_W - 4, by, 3, bh, COL_BORDER);
    }
  }

  gfx_flip();
}

/* ------------------------------------------------------------------ */
/* Interactive Modals                                                 */
/* ------------------------------------------------------------------ */

static int manage_bookmarks(char *cur_path) {
  int sel = 0;
  int ret_action = 0;

  while (1) {
    char labels[10][64];
    const char *ptrs[10];
    for (int i = 0; i < 10; i++) {
      if (g_settings.bookmarks[i][0]) {
        snprintf(labels[i], 64, "[%d] %s", i, g_settings.bookmarks[i]);
      } else {
        snprintf(labels[i], 64, "[%d] (Empty)", i);
      }
      ptrs[i] = labels[i];
    }

    int choice =
        gfx_menu("Bookmarks", "Select a slot to interact with:", ptrs, 10, sel);
    if (choice == -1)
      break;
    sel = choice;

    const char *acts[] = {"Go to Bookmark", "Set to Current Folder",
                          "Clear Bookmark"};
    int act = gfx_popup_dropdown(20, 20, 200, acts, 3, 0, &g_default_theme);

    if (act == 0) {
      if (g_settings.bookmarks[sel][0]) {
        strncpy(cur_path, g_settings.bookmarks[sel], MAX_PATH - 1);
        ret_action = 1;
        break;
      } else {
        const char *m[] = {"This bookmark is empty."};
        gfx_window_alert("Error", m, 1, "OK", 0);
      }
    } else if (act == 1) {
      strncpy(g_settings.bookmarks[sel], cur_path, 511);
      settings_save();
    } else if (act == 2) {
      g_settings.bookmarks[sel][0] = '\0';
      settings_save();
    }
  }
  return ret_action;
}

static void show_settings(void) {
  int win_w = 230;
  int win_h = 210;
  GfxWindow win = {.x = (GFX_W - win_w) / 2,
                   .y = (GFX_H - win_h) / 2,
                   .w = win_w,
                   .h = win_h,
                   .title = "Settings",
                   .theme = &g_default_theme,
                   .children = NULL,
                   .num_children = 0,
                   .focused_idx = 2,
                   .scroll_y = 0,
                   .on_tick = NULL,
                   .user_data = NULL};

  int temp_theme = g_settings.theme > 2 ? 0 : g_settings.theme;
  int temp_view = g_settings.view_mode;
  int temp_sort = g_settings.sort_mode;
  int temp_desc = g_settings.sort_descending;
  int temp_dirs = g_settings.sort_dirs_first;
  int temp_hidden = g_settings.show_hidden_files;

  int t_bg = g_settings.ui_bg;
  int t_fg = g_settings.ui_fg;
  int t_bl = g_settings.ui_border_light;
  int t_bd = g_settings.ui_border_dark;
  int t_tb = g_settings.ui_title_bg;
  int t_tf = g_settings.ui_title_fg;
  int t_ac = g_settings.ui_accent;
  int t_at = g_settings.ui_accent_text;
  int t_ib = g_settings.ui_item_bg;

  const char *theme_opts[] = {"Dark", "Light", "Custom"};
  const char *view_opts[] = {"List", "Grid"};
  const char *sort_opts[] = {"Name", "Size", "Type"};

  const char *palette_names[32];
  for (int i = 0; i < g_palette_size && i < 32; i++) {
    palette_names[i] = g_palette[i].name;
  }

  GfxWidget *children[40];
  int n = 0;
  int cy = 10;

  children[n++] = widget_create_heading(10, cy, 200, 20, "Display Options");
  cy += 25;
  children[n++] = widget_create_label(10, cy, 80, 20, "View:");
  children[n++] =
      widget_create_dropdown(90, cy, 110, 20, &temp_view, view_opts, 2);
  cy += 25;
  children[n++] = widget_create_label(10, cy, 80, 20, "Sort by:");
  children[n++] =
      widget_create_dropdown(90, cy, 110, 20, &temp_sort, sort_opts, 3);
  cy += 25;
  children[n++] = widget_create_label(10, cy, 80, 20, "Reverse:");
  children[n++] = widget_create_toggle(90, cy, 110, 20, &temp_desc);
  cy += 25;
  children[n++] = widget_create_label(10, cy, 80, 20, "Dirs 1st:");
  children[n++] = widget_create_toggle(90, cy, 110, 20, &temp_dirs);
  cy += 25;
  children[n++] = widget_create_label(10, cy, 80, 20, "Hidden:");
  children[n++] = widget_create_toggle(90, cy, 110, 20, &temp_hidden);
  cy += 30;

  children[n++] = widget_create_heading(10, cy, 200, 20, "Theme Options");
  cy += 25;
  children[n++] = widget_create_label(10, cy, 80, 20, "Preset:");
  children[n++] =
      widget_create_dropdown(90, cy, 110, 20, &temp_theme, theme_opts, 3);
  cy += 30;

  children[n++] = widget_create_heading(10, cy, 200, 20, "Custom Colors");
  cy += 25;
  children[n++] = widget_create_label(10, cy, 80, 20, "UI BG:");
  children[n++] = widget_create_dropdown(90, cy, 110, 20, &t_bg, palette_names,
                                         g_palette_size);
  cy += 25;
  children[n++] = widget_create_label(10, cy, 80, 20, "UI FG:");
  children[n++] = widget_create_dropdown(90, cy, 110, 20, &t_fg, palette_names,
                                         g_palette_size);
  cy += 25;
  children[n++] = widget_create_label(10, cy, 80, 20, "Bord Lgt:");
  children[n++] = widget_create_dropdown(90, cy, 110, 20, &t_bl, palette_names,
                                         g_palette_size);
  cy += 25;
  children[n++] = widget_create_label(10, cy, 80, 20, "Bord Drk:");
  children[n++] = widget_create_dropdown(90, cy, 110, 20, &t_bd, palette_names,
                                         g_palette_size);
  cy += 25;
  children[n++] = widget_create_label(10, cy, 80, 20, "Title BG:");
  children[n++] = widget_create_dropdown(90, cy, 110, 20, &t_tb, palette_names,
                                         g_palette_size);
  cy += 25;
  children[n++] = widget_create_label(10, cy, 80, 20, "Title FG:");
  children[n++] = widget_create_dropdown(90, cy, 110, 20, &t_tf, palette_names,
                                         g_palette_size);
  cy += 25;
  children[n++] = widget_create_label(10, cy, 80, 20, "Accent:");
  children[n++] = widget_create_dropdown(90, cy, 110, 20, &t_ac, palette_names,
                                         g_palette_size);
  cy += 25;
  children[n++] = widget_create_label(10, cy, 80, 20, "Acc Txt:");
  children[n++] = widget_create_dropdown(90, cy, 110, 20, &t_at, palette_names,
                                         g_palette_size);
  cy += 25;
  children[n++] = widget_create_label(10, cy, 80, 20, "Item BG:");
  children[n++] = widget_create_dropdown(90, cy, 110, 20, &t_ib, palette_names,
                                         g_palette_size);
  cy += 30;

  GfxWidget *btn_ok = widget_create_button(65, cy, 100, 20, "Apply & Save");
  children[n++] = btn_ok;

  win.children = children;
  win.num_children = n;

  while (1) {
    int res = gfx_window_exec(&win);

    if (res == -1) {
      int changed =
          (temp_theme != g_settings.theme ||
           temp_view != g_settings.view_mode ||
           temp_sort != g_settings.sort_mode ||
           temp_desc != g_settings.sort_descending ||
           temp_dirs != g_settings.sort_dirs_first ||
           temp_hidden != g_settings.show_hidden_files ||
           t_bg != g_settings.ui_bg || t_fg != g_settings.ui_fg ||
           t_bl != g_settings.ui_border_light ||
           t_bd != g_settings.ui_border_dark ||
           t_tb != g_settings.ui_title_bg || t_tf != g_settings.ui_title_fg ||
           t_ac != g_settings.ui_accent || t_at != g_settings.ui_accent_text ||
           t_ib != g_settings.ui_item_bg);

      if (changed) {
        const char *m[] = {"You have unsaved changes.", "Do you want to save?"};
        int choice = gfx_window_confirm3("Unsaved Changes", m, 2, "Save",
                                         "Discard", "Cancel");
        if (choice == 2 || choice == -1) {
          continue;
        } else if (choice == 1) {
          break;
        } else if (choice == 0) {
          res = n - 1;
        }
      } else {
        break;
      }
    }

    if (res == n - 1) {
      int theme_changed = (temp_theme != g_settings.theme);

      g_settings.theme = temp_theme;
      g_settings.view_mode = temp_view;
      g_settings.sort_mode = temp_sort;
      g_settings.sort_descending = temp_desc;
      g_settings.sort_dirs_first = temp_dirs;
      g_settings.show_hidden_files = temp_hidden;

      if (temp_theme == 0)
        settings_theme_dark(&g_settings);
      else if (temp_theme == 1)
        settings_theme_light(&g_settings);
      else if (temp_theme == 2) {
        g_settings.ui_bg = t_bg;
        g_settings.ui_fg = t_fg;
        g_settings.ui_border_light = t_bl;
        g_settings.ui_border_dark = t_bd;
        g_settings.ui_title_bg = t_tb;
        g_settings.ui_title_fg = t_tf;
        g_settings.ui_accent = t_ac;
        g_settings.ui_accent_text = t_at;
        g_settings.ui_item_bg = t_ib;
        theme_changed = 1;
      }

      if (theme_changed)
        settings_apply_theme();
      settings_save();
      break;
    }
  }

  for (int i = 0; i < n; i++)
    free(children[i]);
}

/* ------------------------------------------------------------------ */
/* Main Application Loop                                              */
/* ------------------------------------------------------------------ */

int main(void) {
  settings_load();
  gfx_init();

  char cur_path[MAX_PATH];
  strncpy(cur_path, "/documents", MAX_PATH - 1);
  int cursor = 0, scroll = 0;

  load_dir(cur_path);
  render(cur_path, cursor, scroll);

  while (any_key_pressed()) {
    msleep(20);
    idle();
  }

  for (;;) {
    NavAction nav = gfx_poll_nav();
    int action = -1;

    if (isKeyPressed(KEY_NSPIRE_DOC) && isKeyPressed(KEY_NSPIRE_VAR) &&
        isKeyPressed(KEY_NSPIRE_EE) && isKeyPressed(KEY_NSPIRE_SPACE)) {

      while (any_key_pressed()) {
        msleep(20);
        idle();
      }

      if (!g_protection_disabled) {
        const char *m[] = {"WARNING: Modifying system files",
                           "can BRICK your calculator.", "Disable protection?"};
        if (gfx_window_confirm2("Danger", m, 3, "Disable", "Cancel") == 0) {
          g_protection_disabled = 1;
        }
      } else {
        const char *m[] = {"Re-enable system file protection?"};
        if (gfx_window_confirm2("Safety", m, 1, "Enable", "Cancel") == 0) {
          g_protection_disabled = 0;
        }
      }

      render(cur_path, cursor, scroll);
      continue;
    }

    if (isKeyPressed(KEY_NSPIRE_CTRL) && isKeyPressed(KEY_NSPIRE_B)) {
      int target = -1;
      int num_pressed = 0;

      while (isKeyPressed(KEY_NSPIRE_CTRL) || isKeyPressed(KEY_NSPIRE_B)) {
        if (isKeyPressed(KEY_NSPIRE_0)) {
          target = 0;
          num_pressed = 1;
        } else if (isKeyPressed(KEY_NSPIRE_1)) {
          target = 1;
          num_pressed = 1;
        } else if (isKeyPressed(KEY_NSPIRE_2)) {
          target = 2;
          num_pressed = 1;
        } else if (isKeyPressed(KEY_NSPIRE_3)) {
          target = 3;
          num_pressed = 1;
        } else if (isKeyPressed(KEY_NSPIRE_4)) {
          target = 4;
          num_pressed = 1;
        } else if (isKeyPressed(KEY_NSPIRE_5)) {
          target = 5;
          num_pressed = 1;
        } else if (isKeyPressed(KEY_NSPIRE_6)) {
          target = 6;
          num_pressed = 1;
        } else if (isKeyPressed(KEY_NSPIRE_7)) {
          target = 7;
          num_pressed = 1;
        } else if (isKeyPressed(KEY_NSPIRE_8)) {
          target = 8;
          num_pressed = 1;
        } else if (isKeyPressed(KEY_NSPIRE_9)) {
          target = 9;
          num_pressed = 1;
        }
        if (num_pressed)
          break;
        msleep(10);
        idle();
      }

      if (num_pressed) {
        if (target != -1 && g_settings.bookmarks[target][0] != '\0') {
          strncpy(cur_path, g_settings.bookmarks[target], MAX_PATH - 1);
          load_dir(cur_path);
          cursor = 0;
          scroll = 0;
        } else {
          const char *m[] = {"This bookmark is empty."};
          gfx_window_alert("Error", m, 1, "OK", 0);
        }
      } else {
        if (manage_bookmarks(cur_path)) {
          load_dir(cur_path);
          cursor = 0;
          scroll = 0;
        }
      }

      while (any_key_pressed()) {
        msleep(20);
        idle();
      }
      render(cur_path, cursor, scroll);
      continue;
    }

    char alpha = get_alpha_key();
    if (alpha != 0 && !isKeyPressed(KEY_NSPIRE_CTRL)) {
      int start_idx = 0;

      // If we are already on a file starting with this letter,
      // start searching from the NEXT file to cycle through them.
      if (num_entries > 0 &&
          tolower((unsigned char)entries[cursor].name[0]) == alpha) {
        start_idx = (cursor + 1) % num_entries;
      }

      int found = -1;
      for (int i = 0; i < num_entries; i++) {
        int idx = (start_idx + i) % num_entries;
        if (tolower((unsigned char)entries[idx].name[0]) == alpha) {
          found = idx;
          break;
        }
      }

      if (found != -1) {
        cursor = found;
        if (g_settings.view_mode == 0) {
          if (cursor < scroll)
            scroll = cursor;
          else if (cursor >= scroll + ROWS_VISIBLE)
            scroll = cursor - ROWS_VISIBLE + 1;
        } else {
          int cur_row = cursor / GRID_COLS;
          int scroll_row = scroll / GRID_COLS;
          if (cur_row < scroll_row)
            scroll = cur_row * GRID_COLS;
          else if (cur_row >= scroll_row + GRID_ROWS)
            scroll = (cur_row - GRID_ROWS + 1) * GRID_COLS;
        }
        render(cur_path, cursor, scroll);
      }

      while (any_key_pressed()) {
        msleep(20);
        idle();
      }
    }

    if (isKeyPressed(KEY_NSPIRE_MENU)) {
      const char *opts[] = {"Copy",      "Cut",     "Paste",
                            "Rename",    "Delete",  "New Folder",
                            "Bookmarks", "Details", "Settings"};
      action =
          gfx_popup_dropdown(0, HEADER_H, 110, opts, 9, 0, &g_default_theme);
      while (any_key_pressed()) {
        msleep(20);
        idle();
      }
    } else if (isKeyPressed(KEY_NSPIRE_DEL)) {
      action = 4;
      while (any_key_pressed()) {
        msleep(20);
        idle();
      }
    } else if (isKeyPressed(KEY_NSPIRE_CTRL)) {
      if (isKeyPressed(KEY_NSPIRE_C))
        action = 0;
      else if (isKeyPressed(KEY_NSPIRE_X))
        action = 1;
      else if (isKeyPressed(KEY_NSPIRE_P))
        action = 2;
      else if (isKeyPressed(KEY_NSPIRE_V))
        action = 2;
      else if (isKeyPressed(KEY_NSPIRE_N))
        action = 5;
      else if (isKeyPressed(KEY_NSPIRE_I) || isKeyPressed(KEY_NSPIRE_TRIG))
        action = 7;

      if (action != -1) {
        while (any_key_pressed()) {
          msleep(20);
          idle();
        }
      }
    }

    int needs_anim = 0;
    if (num_entries > 0) {
      if (g_settings.view_mode == 1) {
        int cell_w = (GFX_W - 4) / GRID_COLS;
        if ((int)strlen(entries[cursor].name) * GFX_CHAR_W > cell_w - 4) {
          needs_anim = 1;
        }
      } else {
        int has_scrollbar = (num_entries > ROWS_VISIBLE);
        int sep_x = GFX_W - 70 - (has_scrollbar ? 4 : 0);
        int text_x = 8;
        if (is_protected(entries[cursor].fullpath)) {
          text_x += 12;
        }
        int max_name_w = sep_x - text_x - 4;
        if ((int)strlen(entries[cursor].name) * GFX_CHAR_W > max_name_w) {
          needs_anim = 1;
        }
      }
    }

    if (nav == NAV_NONE && action == -1) {
      if (needs_anim) {
        msleep(25); // ~40 FPS animation speed
        idle();
        render(cur_path, cursor, scroll);
      } else {
        msleep(16);
        idle();
      }
      continue;
    }

    if (nav == NAV_ESC) {
      break;
    } else if (nav == NAV_TAB) {
      g_settings.view_mode = !g_settings.view_mode;
      settings_save();

      if (g_settings.view_mode == 1) {
        scroll = (cursor / GRID_COLS) * GRID_COLS;
      } else {
        if (cursor < scroll)
          scroll = cursor;
        if (cursor >= scroll + ROWS_VISIBLE)
          scroll = cursor - ROWS_VISIBLE + 1;
      }
    } else if (nav == NAV_UP) {
      if (g_settings.view_mode == 0) {
        if (cursor > 0) {
          cursor--;
          if (cursor < scroll)
            scroll = cursor;
        }
      } else {
        if (cursor >= GRID_COLS) {
          cursor -= GRID_COLS;
          if (cursor < scroll)
            scroll -= GRID_COLS;
        } else {
          cursor = 0;
          scroll = 0;
        }
      }
    } else if (nav == NAV_DOWN) {
      if (g_settings.view_mode == 0) {
        if (cursor < num_entries - 1) {
          cursor++;
          if (cursor >= scroll + ROWS_VISIBLE)
            scroll = cursor - ROWS_VISIBLE + 1;
        }
      } else {
        if (cursor + GRID_COLS < num_entries) {
          cursor += GRID_COLS;
          if (cursor >= scroll + GRID_ITEMS)
            scroll += GRID_COLS;
        } else {
          cursor = num_entries - 1;
          while (cursor >= scroll + GRID_ITEMS)
            scroll += GRID_COLS;
        }
      }
    } else if (nav == NAV_LEFT) {
      if (g_settings.view_mode == 1 && cursor > 0) {
        cursor--;
        if (cursor < scroll)
          scroll -= GRID_COLS;
      }
    } else if (nav == NAV_RIGHT) {
      if (g_settings.view_mode == 1 && cursor < num_entries - 1) {
        cursor++;
        if (cursor >= scroll + GRID_ITEMS)
          scroll += GRID_COLS;
      }
    } else if (nav == NAV_ENTER) {
      if (num_entries > 0 && entries[cursor].is_dir) {
        strncpy(cur_path, entries[cursor].fullpath, MAX_PATH - 1);
        cursor = 0;
        scroll = 0;
        load_dir(cur_path);
      }
    }

    if (action == 0 || action == 1) { // Copy / Cut
      if (strcmp(entries[cursor].name, "../  (parent)") != 0) {
        if (action == 1 && is_protected(entries[cursor].fullpath)) {
          const char *m[] = {"System files cannot be moved/cut."};
          gfx_window_alert("Restricted", m, 1, "OK", 1);
        } else {
          strncpy(clipboard_path, entries[cursor].fullpath, MAX_PATH - 1);
          clipboard_is_cut = (action == 1);
        }
      }
    } else if (action == 2) { // Paste
      if (clipboard_path[0] != '\0') {
        const char *fname = strrchr(clipboard_path, '/');
        fname = fname ? fname + 1 : clipboard_path;

        char dst_path[MAX_PATH * 2 + 64];
        if (strcmp(cur_path, "/") == 0) {
          snprintf(dst_path, sizeof(dst_path), "/%s", fname);
        } else {
          snprintf(dst_path, sizeof(dst_path), "%s/%s", cur_path, fname);
        }

        if (is_protected(dst_path)) {
          const char *m[] = {"Cannot paste outside /documents."};
          gfx_window_alert("Restricted", m, 1, "OK", 1);
        } else {
          int do_paste = 1;
          struct stat st_dst;

          if (stat(dst_path, &st_dst) == 0) {
            const char *m[] = {"Destination file already exists."};
            int choice = gfx_window_confirm3("File Exists", m, 1, "Overwrite",
                                             "Copy", "Cancel");

            if (choice == 0) {
              do_paste = 1;
            } else if (choice == 1) {
              char new_name[MAX_PATH + 32];
              const char *dot = strrchr(fname, '.');

              if (dot) {
                int len = dot - fname;
                snprintf(new_name, sizeof(new_name), "%.*s Copy%s", len, fname,
                         dot);
              } else {
                snprintf(new_name, sizeof(new_name), "%s Copy", fname);
              }

              if (gfx_input_filename("Paste as Copy",
                                     "Enter new name:", new_name, MAX_NAME)) {
                if (strcmp(cur_path, "/") == 0) {
                  snprintf(dst_path, sizeof(dst_path), "/%s", new_name);
                } else {
                  snprintf(dst_path, sizeof(dst_path), "%s/%s", cur_path,
                           new_name);
                }

                if (is_protected(dst_path)) {
                  const char *pm[] = {"Cannot paste outside /documents."};
                  gfx_window_alert("Restricted", pm, 1, "OK", 1);
                  do_paste = 0;
                }
              } else {
                do_paste = 0;
              }
            } else {
              do_paste = 0;
            }
          }

          if (do_paste) {
            struct stat st_src;
            stat(clipboard_path, &st_src);

            if (clipboard_is_cut) {
              rename(clipboard_path, dst_path);
              clipboard_path[0] = '\0';
            } else {
              if (S_ISDIR(st_src.st_mode)) {
                const char *m[] = {"Folder copying is not",
                                   "supported. Use Cut instead."};
                gfx_window_alert("Error", m, 2, "OK", 0);
              } else {
                cp_file(clipboard_path, dst_path);
              }
            }
            load_dir(cur_path);
          }
        }
      }
    } else if (action == 3) { // Rename
      if (strcmp(entries[cursor].name, "../  (parent)") != 0) {
        if (is_protected(entries[cursor].fullpath)) {
          const char *m[] = {"System files cannot be renamed."};
          gfx_window_alert("Restricted", m, 1, "OK", 1);
        } else {
          char new_name[MAX_NAME];
          strncpy(new_name, entries[cursor].name, MAX_NAME - 1);
          if (gfx_input_filename("Rename", "Enter new name:", new_name,
                                 MAX_NAME)) {
            char dst_path[MAX_PATH * 2 + 64];
            snprintf(dst_path, sizeof(dst_path), "%s/%s", cur_path, new_name);
            rename(entries[cursor].fullpath, dst_path);
            load_dir(cur_path);
          }
        }
      }
    } else if (action == 4) { // Delete
      if (strcmp(entries[cursor].name, "../  (parent)") != 0) {
        if (is_protected(entries[cursor].fullpath)) {
          const char *m[] = {"System files cannot be deleted."};
          gfx_window_alert("Restricted", m, 1, "OK", 1);
        } else {
          const char *m[] = {"Are you sure you want to delete:",
                             entries[cursor].name};
          if (gfx_window_confirm2("Confirm Delete", m, 2, "Delete", "Cancel") ==
              0) {
            rm_rf(entries[cursor].fullpath);
            cursor = 0;
            scroll = 0;
            load_dir(cur_path);
          }
        }
      }
    } else if (action == 5) { // New Folder
      char new_name[MAX_NAME] = "NewFolder";
      if (gfx_input_filename("New Folder", "Enter folder name:", new_name,
                             MAX_NAME)) {
        char dst_path[MAX_PATH * 2 + 64];
        if (strcmp(cur_path, "/") == 0) {
          snprintf(dst_path, sizeof(dst_path), "/%s", new_name);
        } else {
          snprintf(dst_path, sizeof(dst_path), "%s/%s", cur_path, new_name);
        }

        if (is_protected(dst_path)) {
          const char *m[] = {"Cannot create folders outside /documents."};
          gfx_window_alert("Restricted", m, 1, "OK", 1);
        } else {
          mkdir(dst_path, 0777);
          load_dir(cur_path);
        }
      }
    } else if (action == 6) { // Bookmarks Menu
      if (manage_bookmarks(cur_path)) {
        load_dir(cur_path);
        cursor = 0;
        scroll = 0;
      }
    } else if (action == 7) { // Details
      struct stat st;
      if (stat(entries[cursor].fullpath, &st) == 0) {
        char sz_buf[64], prog_buf[128];
        char line1[256], line2[256], line3[256], line4[256], line5[256];

        snprintf(line1, sizeof(line1), "Name: %s", entries[cursor].name);
        snprintf(line2, sizeof(line2), "Path: %s", entries[cursor].fullpath);

        if (entries[cursor].is_dir) {
          int fc = 0, dc = 0;
          count_dir_items(entries[cursor].fullpath, &fc, &dc);
          snprintf(line3, sizeof(line3), "Type: Directory");
          snprintf(line4, sizeof(line4), "Contains: %d files, %d folders", fc,
                   dc);
        } else {
          snprintf(line3, sizeof(line3), "Type: File");
          format_size_short(st.st_size, sz_buf, sizeof(sz_buf));
          snprintf(line4, sizeof(line4), "Size: %s", sz_buf);
        }

        int num_lines = 4;
        const char *lines[5] = {line1, line2, line3, line4, line5};

        if (!entries[cursor].is_dir) {
          get_assoc_program(entries[cursor].name, prog_buf, sizeof(prog_buf));
          if (prog_buf[0] != '\0') {
            snprintf(line5, sizeof(line5), "Opens with: %s", prog_buf);
          } else {
            snprintf(line5, sizeof(line5), "Opens with: Unknown");
          }
          num_lines = 5;
        }

        gfx_window_alert("Properties", lines, num_lines, "Close",
                         is_protected(entries[cursor].fullpath));
      } else {
        const char *m[] = {"Could not read file properties."};
        gfx_window_alert("Error", m, 1, "OK", 0);
      }
    } else if (action == 8) { // Settings Config Window
      show_settings();

      // Flush directory view in case the sort order changed
      load_dir(cur_path);
      cursor = 0;
      scroll = 0;
    }

    render(cur_path, cursor, scroll);
  }

  gfx_deinit();
  return 0;
}
