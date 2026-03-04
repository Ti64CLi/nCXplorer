#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gfx.h"
#include "settings.h"

#define SETTINGS_FILE "/documents/nCXplorer.cfg"

/* ================================================================
 * Colour palette
 * ================================================================ */
const NamedColour g_palette[] = {{"Black", GFX_COL_BLACK},
                                 {"Dark Grey", 0x2104u},
                                 {"Mid Grey", 0x4208u},
                                 {"Grey", GFX_COL_GREY},
                                 {"Light Grey", GFX_COL_LIGHT_GREY},
                                 {"White", GFX_COL_WHITE},
                                 {"Dark Blue", GFX_COL_DARK_BLUE},
                                 {"Blue", 0x001Fu},
                                 {"Light Blue", 0x567Fu},
                                 {"Cyan", 0x07FFu},
                                 {"Teal", 0x03EFu},
                                 {"Dark Green", 0x0320u},
                                 {"Green", GFX_COL_GREEN},
                                 {"Light Green", 0x47E0u},
                                 {"Yellow", 0xFFE0u},
                                 {"Amber", 0xFD00u},
                                 {"Orange", GFX_COL_ORANGE},
                                 {"Red", GFX_COL_RED},
                                 {"Pink", 0xFC1Fu},
                                 {"Magenta", 0xF81Fu},
                                 {"Purple", 0x801Fu},
                                 {"Dim BG", 0x0861u}};

const int g_palette_size = sizeof(g_palette) / sizeof(NamedColour);
NCXplorerSettings g_settings;

uint16_t settings_col(int idx) {
  if (idx < 0 || idx >= g_palette_size)
    return 0;
  return g_palette[idx].value;
}

void settings_apply_theme(void) {
  g_default_theme.bg = settings_col(g_settings.ui_bg);
  g_default_theme.fg = settings_col(g_settings.ui_fg);
  g_default_theme.border_light = settings_col(g_settings.ui_border_light);
  g_default_theme.border_dark = settings_col(g_settings.ui_border_dark);
  g_default_theme.title_bg = settings_col(g_settings.ui_title_bg);
  g_default_theme.title_fg = settings_col(g_settings.ui_title_fg);
  g_default_theme.accent = settings_col(g_settings.ui_accent);
  g_default_theme.accent_text = settings_col(g_settings.ui_accent_text);
  g_default_theme.item_bg = settings_col(g_settings.ui_item_bg);
}

void settings_defaults(NCXplorerSettings *s) {
  s->view_mode = 0;
  s->sort_mode = 0;
  s->sort_descending = 0;
  s->sort_dirs_first = 1;
  s->show_hidden_files = 0;

  for (int i = 0; i < 10; i++)
    s->bookmarks[i][0] = '\0';
  strcpy(s->bookmarks[0], "/documents");

  settings_theme_dark(s);
}

void settings_theme_dark(NCXplorerSettings *s) {
  s->theme = 0;
  s->ui_bg = 0;
  s->ui_fg = 5;
  s->ui_border_light = 4;
  s->ui_border_dark = 6;
  s->ui_title_bg = 6;
  s->ui_title_fg = 5;
  s->ui_accent = 12;
  s->ui_accent_text = 0;
  s->ui_item_bg = 1;
}

void settings_theme_light(NCXplorerSettings *s) {
  s->theme = 1;
  s->ui_bg = 5;
  s->ui_fg = 0;
  s->ui_border_light = 3;
  s->ui_border_dark = 1;
  s->ui_title_bg = 4;
  s->ui_title_fg = 0;
  s->ui_accent = 12;
  s->ui_accent_text = 5;
  s->ui_item_bg = 4;
}

void settings_load(void) {
  settings_defaults(&g_settings);
  FILE *f = fopen(SETTINGS_FILE, "r");
  if (f) {
    char line[1024];
    while (fgets(line, sizeof(line), f)) {
      char *eq = strchr(line, '=');
      if (eq) {
        *eq = '\0';
        char *k = line;
        char *v = eq + 1;

        char *nl = strchr(v, '\n');
        if (nl)
          *nl = '\0';
        nl = strchr(v, '\r');
        if (nl)
          *nl = '\0';

        int vi = atoi(v);

        if (!strcmp(k, "theme"))
          g_settings.theme = vi;
        else if (!strcmp(k, "view_mode"))
          g_settings.view_mode = vi;
        else if (!strcmp(k, "sort_mode"))
          g_settings.sort_mode = vi;
        else if (!strcmp(k, "sort_descending"))
          g_settings.sort_descending = vi;
        else if (!strcmp(k, "sort_dirs_first"))
          g_settings.sort_dirs_first = vi;
        else if (!strcmp(k, "show_hidden_files"))
          g_settings.show_hidden_files = vi;

        else if (!strcmp(k, "ui_bg"))
          g_settings.ui_bg = vi;
        else if (!strcmp(k, "ui_fg"))
          g_settings.ui_fg = vi;
        else if (!strcmp(k, "ui_border_light"))
          g_settings.ui_border_light = vi;
        else if (!strcmp(k, "ui_border_dark"))
          g_settings.ui_border_dark = vi;
        else if (!strcmp(k, "ui_title_bg"))
          g_settings.ui_title_bg = vi;
        else if (!strcmp(k, "ui_title_fg"))
          g_settings.ui_title_fg = vi;
        else if (!strcmp(k, "ui_accent"))
          g_settings.ui_accent = vi;
        else if (!strcmp(k, "ui_accent_text"))
          g_settings.ui_accent_text = vi;
        else if (!strcmp(k, "ui_item_bg"))
          g_settings.ui_item_bg = vi;

        else if (!strncmp(k, "bookmark_", 9)) {
          int b_idx = atoi(k + 9);
          if (b_idx >= 0 && b_idx < 10) {
            strncpy(g_settings.bookmarks[b_idx], v, 511);
          }
        }
      }
    }
    fclose(f);
  }

  if (g_settings.theme == 0)
    settings_theme_dark(&g_settings);
  else if (g_settings.theme == 1)
    settings_theme_light(&g_settings);
  settings_apply_theme();
}

void settings_save(void) {
  FILE *f = fopen(SETTINGS_FILE, "w");
  if (!f)
    return;
  fprintf(f, "theme=%d\n", g_settings.theme);

  fprintf(f, "view_mode=%d\n", g_settings.view_mode);
  fprintf(f, "sort_mode=%d\n", g_settings.sort_mode);
  fprintf(f, "sort_descending=%d\n", g_settings.sort_descending);
  fprintf(f, "sort_dirs_first=%d\n", g_settings.sort_dirs_first);
  fprintf(f, "show_hidden_files=%d\n", g_settings.show_hidden_files);

  fprintf(f, "ui_bg=%d\n", g_settings.ui_bg);
  fprintf(f, "ui_fg=%d\n", g_settings.ui_fg);
  fprintf(f, "ui_border_light=%d\n", g_settings.ui_border_light);
  fprintf(f, "ui_border_dark=%d\n", g_settings.ui_border_dark);
  fprintf(f, "ui_title_bg=%d\n", g_settings.ui_title_bg);
  fprintf(f, "ui_title_fg=%d\n", g_settings.ui_title_fg);
  fprintf(f, "ui_accent=%d\n", g_settings.ui_accent);
  fprintf(f, "ui_accent_text=%d\n", g_settings.ui_accent_text);
  fprintf(f, "ui_item_bg=%d\n", g_settings.ui_item_bg);

  for (int i = 0; i < 10; i++) {
    if (g_settings.bookmarks[i][0] != '\0') {
      fprintf(f, "bookmark_%d=%s\n", i, g_settings.bookmarks[i]);
    }
  }

  fclose(f);
}
