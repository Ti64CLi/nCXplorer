#ifndef SETTINGS_H
#define SETTINGS_H

#include <stdint.h>

/* ------------------------------------------------------------------ */
/* Named colour table (used by the colour picker)                     */
/* ------------------------------------------------------------------ */
typedef struct {
  const char *name;
  uint16_t value; /* RGB565 */
} NamedColour;

extern const NamedColour g_palette[];
extern const int g_palette_size;

/* ------------------------------------------------------------------ */
/* Master Configuration Struct                                        */
/* ------------------------------------------------------------------ */
typedef struct {
  /* 0 = Dark, 1 = Light, 2 = Custom */
  int theme;

  int view_mode;       /* 0 = List, 1 = Grid */
  int sort_mode;       /* 0 = Name, 1 = Size, 2 = Type */
  int sort_descending; /* 0 = Ascending, 1 = Descending */
  int sort_dirs_first; /* 0 = Mixed, 1 = Dirs First */

  int show_hidden_files; /* 0 = Hide, 1 = Show */

  int ui_bg;
  int ui_fg;
  int ui_border_light;
  int ui_border_dark;
  int ui_title_bg;
  int ui_title_fg;
  int ui_accent;
  int ui_accent_text;
  int ui_item_bg; /* Window shade / Gutters / Current line highlight */

  char bookmarks[10][512];

} NCXplorerSettings;

extern NCXplorerSettings g_settings;

/* ------------------------------------------------------------------ */
/* API                                                                */
/* ------------------------------------------------------------------ */
void settings_defaults(NCXplorerSettings *s);
void settings_theme_light(NCXplorerSettings *s);
void settings_theme_dark(NCXplorerSettings *s);

void settings_load(void);
void settings_save(void);

uint16_t settings_col(int idx);
void settings_apply_theme(void);

#endif /* SETTINGS_H */
