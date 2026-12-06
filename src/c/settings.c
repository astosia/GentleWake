#include <pebble.h>
#include "settings.h"
#ifndef PBL_PLATFORM_APLITE
#include "periodset.h"
#endif
#include "common.h"
#include "commonwin.h"
#include "alarmtime.h"

// Top-Level Settings Screen

#define NUM_MAIN_MENU_SECTIONS 5
#define NUM_ALARM_MENU_SECTIONS 1

#define NUM_MAIN_MENU_ALARM_ITEMS 1
#if ALARM_SOUND
#define NUM_MAIN_MENU_MISC_ITEMS 10
#else
#define NUM_MAIN_MENU_MISC_ITEMS 6
#endif
#define NUM_MAIN_MENU_SMART_ITEMS 4
#define NUM_MAIN_MENU_DST_ITEMS 2
#define NUM_MAIN_MENU_ABOUT_ITEMS 1
#define NUM_ALARM_MENU_ALARM_ITEMS 9

#define MAIN_MENU_ALARM_SECTION 0
#define MAIN_MENU_MISC_SECTION 1
#define MAIN_MENU_SMART_SECTION 2
#define MAIN_MENU_DST_SECTION 3
#define MAIN_MENU_ABOUT_SECTION 4

#define MAIN_MENU_ALARMS_ITEM 0

#define MAIN_MENU_SNOOZEDELAY_ITEM 0
#define MAIN_MENU_DYNAMICSNOOZE_ITEM 1
#define MAIN_MENU_EASYLIGHT_ITEM 2
#define MAIN_MENU_KONAMICODE_ITEM 3
#define MAIN_MENU_AUTOCLOSE_ITEM 4
#define MAIN_MENU_VIBEPATTERN_ITEM 5
#define MAIN_MENU_ALARMSOUND_ITEM 6
#define MAIN_MENU_SOUNDDELAY_ITEM 7
#define MAIN_MENU_SOUNDONLY_ITEM 8
#define MAIN_MENU_STARTVOLUME_ITEM 9

#define MAIN_MENU_SMARTALARM_ITEM 0
#define MAIN_MENU_SMARTPERIOD_ITEM 1
#define MAIN_MENU_MOVESENSITIVITY_ITEM 2
#define MAIN_MENU_GOOB_ITEM 3

#define MAIN_MENU_DSTDAYCHECK_ITEM 0
#define MAIN_MENU_DSTDAYHOUR_ITEM 1
#define MAIN_MENU_VERSION_ITEM 0

static enum menulevel_e {
  ML_Main,
  ML_Alarms
} s_menulevel = ML_Main;

static alarm *s_alarms;
static struct Settings_st *s_settings;
static SettingsClosedCallBack s_settings_closed;
static GFont s_header_font;

// "Extra Large" text: on the Time 2 and Round 2, the watch's Text Size setting "Larger" maps to
// the Extra Large content size. The firmware keeps third-party apps' standard menu rows at the
// platform default (Large), so for Extra Large the rows are drawn here with the system's
// Extra Large fonts and row heights instead (see draw_cell).
#if BIG_SCREEN
static bool s_extra_large = false;
static GFont s_xl_title_font;
static GFont s_xl_subtitle_font;
#define XL_FONT_HEIGHT 28                     // Gothic 28 line height
#define XL_HEADER_HEIGHT 38
#define XL_ROW_HEIGHT PBL_IF_RECT_ELSE(64, 85) // system Extra Large row heights
#define XL_ROUND_UNSELECTED_ROW_HEIGHT 52      // round: rows away from the centre show title only
#else
#define s_extra_large false
#endif
  
static Window *s_window;
static MenuLayer *settings_layer;

static void initialise_ui(void) {
  GRect bounds;
  Layer *root_layer = NULL;
  s_window = window_create_fullscreen(&root_layer, &bounds);
#if BIG_SCREEN
  s_extra_large = (preferred_content_size() == PreferredContentSizeExtraLarge);
  s_xl_title_font = fonts_get_system_font(FONT_KEY_GOTHIC_28_BOLD);
  s_xl_subtitle_font = fonts_get_system_font(FONT_KEY_GOTHIC_28);
#endif
  s_header_font = fonts_get_system_font(s_extra_large ? FONT_KEY_GOTHIC_28_BOLD :
                                        IF_BIG_ELSE(FONT_KEY_GOTHIC_24_BOLD, FONT_KEY_GOTHIC_14_BOLD));
  
  // settings_layer
  settings_layer = menu_layer_create(bounds);
  // Note: the menu's own click handling is deliberately not attached to the window
  // (no menu_layer_set_click_config_onto_window). All the menu buttons are handled by
  // click_config_provider() below, and attaching both makes each press move two rows
  // on newer firmware.
  IF_COLOR(menu_layer_set_normal_colors(settings_layer, GColorBlack, GColorWhite)); 
  IF_COLOR(menu_layer_set_highlight_colors(settings_layer, GColorBlueMoon, GColorWhite));
  layer_add_child(root_layer, (Layer *)settings_layer);
}

static void destroy_ui(void) {
  window_destroy(s_window);
  menu_layer_destroy(settings_layer);
#ifndef PBL_PLATFORM_APLITE
  unload_periodset();
#endif
  if (s_settings_closed != NULL) s_settings_closed();
}

// Set menu section count
static uint16_t menu_get_num_sections_callback(MenuLayer *menu_layer, void *data) {
  switch (s_menulevel) {
    case ML_Main:
      return NUM_MAIN_MENU_SECTIONS;
    case ML_Alarms:
      return NUM_ALARM_MENU_SECTIONS;
    default:
      return 0;
  }
}

// Set menu section item counts
static uint16_t menu_get_num_rows_callback(MenuLayer *menu_layer, uint16_t section_index, void *data) {
  switch (s_menulevel) {
    case ML_Main:
      switch (section_index) {
        case MAIN_MENU_ALARM_SECTION:
          return NUM_MAIN_MENU_ALARM_ITEMS;
        case MAIN_MENU_MISC_SECTION:
          return NUM_MAIN_MENU_MISC_ITEMS;
        case MAIN_MENU_SMART_SECTION:
          return NUM_MAIN_MENU_SMART_ITEMS;
        case MAIN_MENU_DST_SECTION:
          return NUM_MAIN_MENU_DST_ITEMS;
        case MAIN_MENU_ABOUT_SECTION:
          return NUM_MAIN_MENU_ABOUT_ITEMS;
        default:
          return 0;
      }
    case ML_Alarms:
      return NUM_ALARM_MENU_ALARM_ITEMS;
    default:
      return 0;
  }
}

// Set default menu item height
static int16_t menu_get_header_height_callback(MenuLayer *menu_layer, uint16_t section_index, void *data) {
  switch (s_menulevel) {
    case ML_Main:
      switch (section_index) {
        case MAIN_MENU_ALARM_SECTION:
          return 0;
        default:
#if BIG_SCREEN
          if (s_extra_large) return XL_HEADER_HEIGHT;
#endif
          return IF_BIG_ELSE(34, MENU_CELL_BASIC_HEADER_HEIGHT);
      }
    case ML_Alarms:
      return 0;
    default:
      return 0;
  }
}

// Draw menu section headers
static void menu_draw_header_callback(GContext* ctx, const Layer *cell_layer, uint16_t section_index, void *data) {
  switch (s_menulevel) {
    case ML_Main:
      graphics_context_set_fill_color(ctx, COLOR_FALLBACK(GColorLightGray, GColorWhite));
      graphics_context_set_text_color(ctx, GColorBlack);
      graphics_fill_rect(ctx, layer_get_bounds(cell_layer), 0, GCornerNone);
      switch (section_index) {
        case MAIN_MENU_ALARM_SECTION:
          menu_cell_basic_header_draw(ctx, cell_layer, NULL);
          break;
        case MAIN_MENU_MISC_SECTION:
          graphics_draw_text(ctx, "Misc Settings", s_header_font, layer_get_bounds(cell_layer), 
                             GTextOverflowModeTrailingEllipsis, PBL_IF_RECT_ELSE(GTextAlignmentLeft, GTextAlignmentCenter), NULL);
          //menu_cell_basic_header_draw(ctx, cell_layer, "Misc Settings");
          break;
        case MAIN_MENU_SMART_SECTION:
          graphics_draw_text(ctx, "Smart Alarm", s_header_font, layer_get_bounds(cell_layer), 
                             GTextOverflowModeTrailingEllipsis, PBL_IF_RECT_ELSE(GTextAlignmentLeft, GTextAlignmentCenter), NULL);
          //menu_cell_basic_header_draw(ctx, cell_layer, "Smart Alarm");
          break;
        case MAIN_MENU_DST_SECTION:
          graphics_draw_text(ctx, "DST Check", s_header_font, layer_get_bounds(cell_layer), 
                             GTextOverflowModeTrailingEllipsis, PBL_IF_RECT_ELSE(GTextAlignmentLeft, GTextAlignmentCenter), NULL);
          //menu_cell_basic_header_draw(ctx, cell_layer, "DST Check");
          break;
        case MAIN_MENU_ABOUT_SECTION:
          graphics_draw_text(ctx, "About", s_header_font, layer_get_bounds(cell_layer), 
                             GTextOverflowModeTrailingEllipsis, PBL_IF_RECT_ELSE(GTextAlignmentLeft, GTextAlignmentCenter), NULL);
          //menu_cell_basic_header_draw(ctx, cell_layer, "About");
          break;
      }
      break;
    case ML_Alarms:
      // No headers for alarm menu
      menu_cell_basic_header_draw(ctx, cell_layer, NULL);;
      break;
  }
}


// Indicates if alarm times or on/off are mixed between days
static bool is_alarms_mixed() {
  for (uint8_t i = 0; i <= 5; i++) {
    if (s_alarms[i].enabled != s_alarms[i+1].enabled ||
        (s_alarms[i+1].enabled && 
         (s_alarms[i].hour != s_alarms[i+1].hour ||
          s_alarms[i].minute != s_alarms[i+1].minute))) {
      return true;
    }
  }
  
  return false;
}

// Draw menu items
#if SYSTEM_VIBES
// Samples of the Gentle Wake patterns: one buzz each of the pattern's short, medium and long
// lengths, so you can feel how it builds up over the alarm (from vibe_segments_orig and
// vibe_segments_strong in gentlewake.c)
static const uint32_t s_gentle_sample[] = {150, 700, 300, 700, 600};
static const uint32_t s_nsg_sample[] = {300, 400, 450, 400, 600};

// Plays a short sample of a vibration pattern (the first few seconds, for system patterns)
static void preview_vibe_pattern(uint8_t pattern) {
  static uint32_t s_preview[40];
  VibePattern pat;
  
  vibes_cancel();
  switch (pattern) {
    case VP_Gentle:
    case VP_NSG2Snooze:   // NSG After 2 Snoozes starts out with the gentle pattern
      pat.durations = s_gentle_sample;
      pat.num_segments = ARRAY_LENGTH(s_gentle_sample);
      break;
    case VP_NSG:
      pat.durations = s_nsg_sample;
      pat.num_segments = ARRAY_LENGTH(s_nsg_sample);
      break;
    default:
      if (pattern >= VP_COUNT) return;
      pat.durations = s_preview;
      pat.num_segments = sys_vibe_get(pattern - VP_SysFirst, s_preview, ARRAY_LENGTH(s_preview), 3000, NULL, NULL);
      break;
  }
  if (pat.num_segments > 0) vibes_enqueue_custom_pattern(pat);
}
#endif

#if ALARM_SOUND
#define PREVIEW_MS 3000   // length of the sound sample played when changing a sound setting

// Name shown in the menu for each alarm sound option
static const char* alarm_sound_name(uint8_t sound) {
  switch (sound) {
    case AS_Off:   return "Off (vibrate only)";
    case AS_Chime: return "Chime";
    case AS_Beeps: return "Beeps";
    default:       return (sound < AS_Count) ? sys_tone_name(sound - AS_SysFirst) : "???";
  }
}

// Sound Delay options, in seconds
static const uint8_t SOUND_DELAY_OPTIONS[] = {0, 15, 30, 45, 60, 120, 180};

// The Sound Delay option after the current one (back to Off after the last)
static uint8_t next_sound_delay(uint8_t current) {
  for (uint8_t i = 0; i < ARRAY_LENGTH(SOUND_DELAY_OPTIONS); i++)
    if (SOUND_DELAY_OPTIONS[i] > current) return SOUND_DELAY_OPTIONS[i];
  return 0;
}

// Name shown in the menu for each "Vibrate With Sound" option
static const char* vibe_with_sound_name(uint8_t option) {
  switch (option) {
    case VWS_UntilSound: return "Until sound starts";
    case VWS_Never:      return "Never (sound only)";
    default:             return "Always";
  }
}

static uint8_t start_volume(void) {
  return s_settings->sound_start_volume ? s_settings->sound_start_volume : DEFAULT_START_VOLUME;
}

// Stops the speaker if it is playing (stopping it when idle can make it pop)
static void stop_preview(void) {
  if (speaker_get_status() != SpeakerStatusIdle) speaker_stop();
}

// Plays a short sample of the chosen alarm sound at the starting volume
// (nothing if the sound is off or the speaker is muted)
static void preview_alarm_sound(void) {
  stop_preview();
  uint8_t sound = s_settings->alarm_sound;
  if (sound == AS_Off || sound >= AS_Count || speaker_is_muted()) return;
  
  if (sound == AS_Chime) {
    speaker_play_tone(659, 300, start_volume(), SpeakerWaveformSine);     // E5, soft
  } else if (sound == AS_Beeps) {
    speaker_play_tone(1047, 200, start_volume(), SpeakerWaveformSquare);  // C6 beep
  } else {
    const SpeakerNote *notes;
    uint16_t count = sys_tone_get(sound - AS_SysFirst, &notes, PREVIEW_MS);
    speaker_play_notes(notes, count, start_volume());
  }
}
#endif

#if BIG_SCREEN
// Returns the first of the fonts (largest first) in which text fits on one line of the given
// width, so long items shrink to fit instead of being cut off with "..."
static GFont fit_font(const char *text, const GFont *fonts, uint8_t num_fonts, int16_t width) {
  for (uint8_t i = 0; i < num_fonts - 1; i++) {
    GSize size = graphics_text_layout_get_content_size(text, fonts[i], GRect(0, 0, 1000, 100),
                                                       GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft);
    if (size.w <= width) return fonts[i];
  }
  return fonts[num_fonts - 1];
}

// Draws one line of a row, shrinking the font if needed. The text keeps the same vertical
// centre whatever font is used.
static void draw_cell_line(GContext *ctx, const char *text, bool bold, GRect box, GTextAlignment alignment) {
  // Gothic 28, 24 and 18, with how far each smaller size moves down to stay centred
  const GFont fonts[] = {
    bold ? s_xl_title_font : s_xl_subtitle_font,
    fonts_get_system_font(bold ? FONT_KEY_GOTHIC_24_BOLD : FONT_KEY_GOTHIC_24),
    fonts_get_system_font(bold ? FONT_KEY_GOTHIC_18_BOLD : FONT_KEY_GOTHIC_18),
  };
  static const int8_t nudge_down[] = {0, 2, 5};
  
  GFont font = fit_font(text, fonts, ARRAY_LENGTH(fonts), box.size.w);
  for (uint8_t i = 0; i < ARRAY_LENGTH(fonts); i++)
    if (font == fonts[i]) box.origin.y += nudge_down[i];
  graphics_draw_text(ctx, text, font, box, GTextOverflowModeTrailingEllipsis, alignment, NULL);
}

// Draws a menu row at the Extra Large size, laid out like the firmware's standard rows
static void draw_cell_extra_large(GContext *ctx, const Layer *cell_layer, const char *title, const char *subtitle) {
  GRect bounds = layer_get_bounds(cell_layer);
#ifdef PBL_RECT
  // Title over subtitle, left-aligned with a 10px inset, centred vertically
  int16_t full_height = XL_FONT_HEIGHT + (subtitle ? XL_FONT_HEIGHT : 0) + 10;
  GRect box = GRect(10, (bounds.size.h - full_height) / 2, bounds.size.w - 14, XL_FONT_HEIGHT + 4);
  if (title) draw_cell_line(ctx, title, true, box, GTextAlignmentLeft);
  if (subtitle) {
    box.origin.y += XL_FONT_HEIGHT;
    draw_cell_line(ctx, subtitle, false, box, GTextAlignmentLeft);
  }
#else
  // Round: centred text. As in the system menus, only the selected (centre) row shows its subtitle.
  // Text is fitted to a width inside the circle's edge (rows above and below the centre are narrower).
  bool show_subtitle = subtitle && menu_cell_layer_is_highlighted(cell_layer);
  int16_t full_height = XL_FONT_HEIGHT + (show_subtitle ? XL_FONT_HEIGHT : 0);
  // (Gothic leaves space above its letters, so nudge up a little to look centred)
  GRect box = GRect(20, ((bounds.size.h - full_height) / 2) - 4, bounds.size.w - 40, XL_FONT_HEIGHT + 4);
  if (title) draw_cell_line(ctx, title, true, box, GTextAlignmentCenter);
  if (show_subtitle) {
    box.origin.y += XL_FONT_HEIGHT;
    draw_cell_line(ctx, subtitle, false, box, GTextAlignmentCenter);
  }
#endif
}

// Row heights for Extra Large (only used when s_extra_large)
static int16_t menu_get_cell_height_callback(MenuLayer *menu_layer, MenuIndex *cell_index, void *data) {
#ifdef PBL_ROUND
  if (!menu_layer_is_index_selected(menu_layer, cell_index)) return XL_ROUND_UNSELECTED_ROW_HEIGHT;
#endif
  return XL_ROW_HEIGHT;
}
#endif

// Draws a menu row: the standard system row, or an Extra Large one if the watch's Text Size is "Larger"
static void draw_cell(GContext *ctx, const Layer *cell_layer, const char *title, const char *subtitle, GBitmap *icon) {
#if BIG_SCREEN
  if (s_extra_large) {
    draw_cell_extra_large(ctx, cell_layer, title, subtitle);
    return;
  }
#endif
  menu_cell_basic_draw(ctx, cell_layer, title, subtitle, icon);
}

static void menu_draw_row_callback(GContext* ctx, const Layer *cell_layer, MenuIndex *cell_index, void *data) {
  char alarm_summary[16];
  bool is_mixed = false;
  bool all_off = true;
  int first_day = -1;
  int last_day = -1;
  char first_day_str[4];
  char last_day_str[4];
  char alarm_str[8];
  char snooze_str[15];
  char monitor_str[15];
  char dst_check_hour_str[8];
  char autoclose_str[18];
  char goob_str[27];
  
  char daystr[10];
  char alarmtimestr[8];
  char alarmstr[30];
  
  switch (s_menulevel) {
    case ML_Main:
      switch (cell_index->section) {
        case MAIN_MENU_ALARM_SECTION:
          switch (cell_index->row) {
            case MAIN_MENU_ALARMS_ITEM:
              // Alarms sub-menu
            
              // Determine if all alarms are off
              for (uint8_t i = 0; i <= 6; i++) {
                if (s_alarms[i].enabled) {
                  all_off = false;
                  break;
                }
              }
              if (all_off) {
                strncpy(alarm_summary, "All Off", sizeof(alarm_summary));
              } else {
                // Check if alarm times or on/off are mixed
                for (uint8_t i = 0; i <= 6; i++) {
                  if (s_alarms[i].enabled) {
                    if (first_day == -1) {
                      first_day = i;
                    } else if (s_alarms[i].hour != s_alarms[first_day].hour ||
                               s_alarms[i].minute != s_alarms[first_day].minute) {
                      is_mixed = true;
                      break;
                    }
                  }
                }
                if (is_mixed) {
                  strncpy(alarm_summary, "Mixed", sizeof(alarm_summary));
                } else {
                  // Else get the stretch of enabled alarm times and summarize it
                  first_day = -1;
                  for (uint8_t i = 0; i <= 6; i++) {
                    if (s_alarms[i].enabled && first_day == -1)
                      first_day = i;
                    if (first_day != -1 && last_day == -1 && !s_alarms[i].enabled)
                      last_day = i-1;
                  }
                  if (last_day == -1)
                    last_day = 6;
                  daynameshort(first_day, first_day_str, sizeof(first_day_str));
                  gen_alarm_str(&s_alarms[first_day], alarm_str, sizeof(alarm_str));
                  if (first_day == last_day)
                    snprintf(alarm_summary, sizeof(alarm_summary), "%s %s", first_day_str, alarm_str);
                  else {
                    daynameshort(last_day, last_day_str, sizeof(last_day_str));
                    // Show summary e.g. "Mon-Fri 7:00"
                    snprintf(alarm_summary, sizeof(alarm_summary), "%s-%s %s", first_day_str, last_day_str, alarm_str);
                  }
                }
              }
              draw_cell(ctx, cell_layer, "Set Alarms", alarm_summary, NULL);
              break;
          }
          break;
        
        case MAIN_MENU_MISC_SECTION:
          switch (cell_index->row) {
            case MAIN_MENU_SNOOZEDELAY_ITEM:
              // Set snooze time
              snprintf(snooze_str, sizeof(snooze_str), "%d minute(s)", s_settings->snooze_delay);
              draw_cell(ctx, cell_layer, "Max Snooze Delay", snooze_str, NULL);
              break;
    
            case MAIN_MENU_DYNAMICSNOOZE_ITEM:
              // Enable/Disable Dynamic Snooze
              draw_cell(ctx, cell_layer, "Dynamic Snooze", s_settings->dynamic_snooze ? "ON: Halves delay" : "OFF", NULL);
              break;
            
            case MAIN_MENU_EASYLIGHT_ITEM:
              // Enable/Disable Easy Light
              draw_cell(ctx, cell_layer, "Easy Light", s_settings->easy_light ? "ON: Hold up on alarm" : "OFF", NULL);
              break;
            
            case MAIN_MENU_KONAMICODE_ITEM:
              // Enable/Disable Konami Code
              draw_cell(ctx, cell_layer, "Stop Alarm", s_settings->konamic_code_on ? "Konami Code" : "Double click", NULL);
              break;
            
            case MAIN_MENU_VIBEPATTERN_ITEM:
              // Change the vibration level
              switch (s_settings->vibe_pattern) {
                case VP_Gentle:
                  draw_cell(ctx, cell_layer, "Vibration Pattern", "Gentle (Original)", NULL);
                  break;
                case VP_NSG:
                  draw_cell(ctx, cell_layer, "Vibration Pattern", "Not-So-Gentle (NSG)", NULL);
                  break;
                case VP_NSG2Snooze:
                  draw_cell(ctx, cell_layer, "Vibration Pattern", "NSG After 2 Snoozes", NULL);
                  break;
                default:
#if SYSTEM_VIBES
                  if (s_settings->vibe_pattern < VP_COUNT) {
                    draw_cell(ctx, cell_layer, "Vibration Pattern", 
                                         sys_vibe_name(s_settings->vibe_pattern - VP_SysFirst), NULL);
                    break;
                  }
#endif
                  draw_cell(ctx, cell_layer, "Vibration Pattern", "???", NULL);
                  break;
              }
              break;
            case MAIN_MENU_AUTOCLOSE_ITEM:
              // Show Auto-Close setting
              switch (s_settings->autoclose_timeout) {
                case 0:
                  strcpy(autoclose_str, "OFF");
                  break;
                case 1:
                  strcpy(autoclose_str, "After 1 Minute");
                  break;
                default:
                  snprintf(autoclose_str, sizeof(autoclose_str), "After %d Minutes", s_settings->autoclose_timeout);
                  break;
              }
              draw_cell(ctx, cell_layer, "Auto Close", autoclose_str, NULL);
              break;
#if ALARM_SOUND
            case MAIN_MENU_ALARMSOUND_ITEM:
              // Show the alarm sound setting
              draw_cell(ctx, cell_layer, "Alarm Sound", alarm_sound_name(s_settings->alarm_sound), NULL);
              break;
            case MAIN_MENU_SOUNDDELAY_ITEM: {
              // Seconds of vibration only before the sound starts (staged wake-up)
              char delay_str[24];
              if (s_settings->vibe_with_sound == VWS_Never && s_settings->sound_delay > 0)
                strcpy(delay_str, "Off (vibe: Never)");
              else if (s_settings->sound_delay == 0)
                strcpy(delay_str, "Off - sound at once");
              else if (s_settings->sound_delay < 60)
                snprintf(delay_str, sizeof(delay_str), "Vibe %d sec first", s_settings->sound_delay);
              else
                snprintf(delay_str, sizeof(delay_str), "Vibe %d min first", s_settings->sound_delay / 60);
              draw_cell(ctx, cell_layer, "Sound Delay", delay_str, NULL);
              break;
            }
            case MAIN_MENU_SOUNDONLY_ITEM:
              // Whether to vibrate as well as playing the sound
              draw_cell(ctx, cell_layer, "Vibe With Sound", 
                                   vibe_with_sound_name(s_settings->vibe_with_sound), NULL);
              break;
            case MAIN_MENU_STARTVOLUME_ITEM: {
              // Volume the alarm sound starts at (it rises to 100%). Apps' sounds are scaled by the
              // watch's own speaker volume, so this is a percentage of that.
              char volume_str[24];
              snprintf(volume_str, sizeof(volume_str), "%d%% of watch vol", start_volume());
              draw_cell(ctx, cell_layer, "Starting Volume", volume_str, NULL);
              break;
            }
#endif
          }
          break;
    
        case MAIN_MENU_SMART_SECTION:
          switch (cell_index->row) {
            case MAIN_MENU_SMARTALARM_ITEM:
              // Enable/Disable Smart Alarm
              draw_cell(ctx, cell_layer, "Smart Alarm", s_settings->smart_alarm ? "ON: Alarm on stirring" : "OFF", NULL);
              break;
            
            case MAIN_MENU_SMARTPERIOD_ITEM:
              // Set single day alarm
              snprintf(monitor_str, sizeof(monitor_str), "%d minute(s)", s_settings->monitor_period);
              draw_cell(ctx, cell_layer, "Monitor Period", monitor_str, NULL);
              break;
            
            case MAIN_MENU_MOVESENSITIVITY_ITEM:
              // Adjust Smart Alarm movement sensitivity
              switch (s_settings->sensitivity) {
                case MS_LOW:
                  draw_cell(ctx, cell_layer, "Sensitivity", "Low", NULL);
                  break;
                case MS_MEDIUM:
                  draw_cell(ctx, cell_layer, "Sensitivity", "Medium", NULL);
                  break;
                case MS_HIGH:
                  draw_cell(ctx, cell_layer, "Sensitivity", "High", NULL);
                  break;
                default:
                  draw_cell(ctx, cell_layer, "Sensitivity", "???", NULL);
                  break;
              }
              break;
            case MAIN_MENU_GOOB_ITEM:
              // Get Out Of Bed Setting
              switch (s_settings->goob_mode) {
                case GM_Off:
                  strcpy(goob_str, "Off");
                  break;
                case GM_AfterAlarm:
                  snprintf(goob_str, sizeof(goob_str), "%d min. after alarm start", s_settings->goob_monitor_period);
                  break;
                case GM_AfterStop:
                  snprintf(goob_str, sizeof(goob_str), "%d min. after stop alarm", s_settings->goob_monitor_period);
                  break;
              }
              draw_cell(ctx, cell_layer, "Get out of Bed Alm", goob_str, NULL);
              break;
          }
          break;
        
        case MAIN_MENU_DST_SECTION:
          switch (cell_index->row) {
            case MAIN_MENU_DSTDAYCHECK_ITEM:
              switch (s_settings->dst_check_day) {
                case 0:
                  draw_cell(ctx, cell_layer, "DST Check Day", "OFF", NULL);
                  break;
                case TUESDAY:
                  draw_cell(ctx, cell_layer, "DST Check Day", "Tuesday", NULL);
                  break;
                case FRIDAY:
                  draw_cell(ctx, cell_layer, "DST Check Day", "Friday", NULL);
                  break;
                default:
                  draw_cell(ctx, cell_layer, "DST Check Day", "Sunday", NULL);
                  break;
              }
              break;
            
            case MAIN_MENU_DSTDAYHOUR_ITEM:
              snprintf(dst_check_hour_str, sizeof(dst_check_hour_str), "%d AM", s_settings->dst_check_hour);
              draw_cell(ctx, cell_layer, "DST Check Hour", dst_check_hour_str, NULL);
              break;
          }
          break;
        
        case MAIN_MENU_ABOUT_SECTION:
          switch (cell_index->row) {
            case MAIN_MENU_VERSION_ITEM:
              draw_cell(ctx, cell_layer, "Version", VERSION, NULL);
              break;
          }
          break;
      }
      break;
    
    
    case ML_Alarms:
      switch (cell_index->row) {
        case 0:
          // Set One-Time alarm
          gen_alarm_str(&(s_settings->one_time_alarm), alarmtimestr, sizeof(alarmtimestr));
          if (s_settings->one_time_alarm.enabled)
            snprintf(alarmstr, sizeof(alarmstr), "%s: Hold = off", alarmtimestr);     //10:00AM: Hold = off, shortened to fit on one line at larger size
          else
            snprintf(alarmstr, sizeof(alarmstr), "%s: Hold to turn on", alarmtimestr);//OFF: Hold to turn on
      
          draw_cell(ctx, cell_layer, "One-Time Alarm", alarmstr, NULL);
          break;
    
        case 1:
          // Set alarm time for all days
          if (is_alarms_mixed()) {
            strncpy(alarmstr, "Mixed: Hold = off", sizeof(alarmstr));
          } else {
            gen_alarm_str(&s_alarms[0], alarmtimestr, sizeof(alarmtimestr));
            if (s_alarms[0].enabled)
              snprintf(alarmstr, sizeof(alarmstr), "%s: Hold = off", alarmtimestr);
            else
              snprintf(alarmstr, sizeof(alarmstr), "%s: Hold to turn on", alarmtimestr);
          }
      
          draw_cell(ctx, cell_layer, "All Days", alarmstr, NULL);
          break;
    
        default:
          // Set single day alarm
          dayname(cell_index->row-2, daystr, sizeof(daystr));
          gen_alarm_str(&s_alarms[cell_index->row-2], alarmtimestr, sizeof(alarmtimestr));
          if (s_alarms[cell_index->row-2].enabled)
            snprintf(alarmstr, sizeof(alarmstr), "%s: Hold = off", alarmtimestr);
          else
            snprintf(alarmstr, sizeof(alarmstr), "%s: Hold to turn on", alarmtimestr);
          draw_cell(ctx, cell_layer, daystr, alarmstr, NULL);
          break;
      }
      break;
  }
  
  
}

#ifndef PBL_PLATFORM_APLITE
static void snoozedelay_set(uint8_t minutes) {
  s_settings->snooze_delay = minutes;
  layer_mark_dirty(menu_layer_get_layer(settings_layer));
}

static void monitorperiod_set(uint8_t minutes) {
  s_settings->monitor_period = minutes;
  layer_mark_dirty(menu_layer_get_layer(settings_layer));
}
#endif


// Call back from AlarmTime screen to set alarm
static void alarm_set(int8_t day, uint8_t hour, uint8_t minute) {
  switch (day) {
    case -2:
      // Set One-Time alarm
      s_settings->one_time_alarm.enabled = true;
      s_settings->one_time_alarm.hour = hour;
      s_settings->one_time_alarm.minute = minute;
      break;
    case -1:
      // Set all days the same
      for (uint8_t i = 0; i <= 6; i++) {
        s_alarms[i].enabled = true;
        s_alarms[i].hour = hour;
        s_alarms[i].minute = minute;
      }
      break;
    default:
      // Set individual day
      s_alarms[day].enabled = true;
      s_alarms[day].hour = hour;
      s_alarms[day].minute = minute;
      break;
  }
  layer_mark_dirty(menu_layer_get_layer(settings_layer));
}

// Process menu item select clicks
static void menu_select_callback(MenuLayer *menu_layer, MenuIndex *cell_index, void *data) {
  
  switch (s_menulevel) {
    case ML_Main:
      switch (cell_index->section) {
        case MAIN_MENU_ALARM_SECTION:
          switch (cell_index->row) {
            case MAIN_MENU_ALARMS_ITEM:
    #ifndef PBL_PLATFORM_APLITE
              unload_periodset();
    #endif
              s_menulevel = ML_Alarms;
              menu_layer_reload_data(settings_layer);
              break;
          }
          break;
        
        case MAIN_MENU_MISC_SECTION:
          switch (cell_index->row) {
            case MAIN_MENU_SNOOZEDELAY_ITEM:
    #ifdef PBL_PLATFORM_APLITE
              // Save memory on Aplite watches by just incrementing in the menu
              s_settings->snooze_delay++;
              if (s_settings->snooze_delay > 20) s_settings->snooze_delay = 3;
    #else
              show_periodset("Snooze Delay", s_settings->snooze_delay, 3, 20, snoozedelay_set);
    #endif
              break;
            case MAIN_MENU_DYNAMICSNOOZE_ITEM:
              s_settings->dynamic_snooze = !s_settings->dynamic_snooze;
              break;
            case MAIN_MENU_EASYLIGHT_ITEM:
              s_settings->easy_light = !s_settings->easy_light;
              break;
            case MAIN_MENU_KONAMICODE_ITEM:
              s_settings->konamic_code_on = !s_settings->konamic_code_on;
              break;
            case MAIN_MENU_VIBEPATTERN_ITEM:
              s_settings->vibe_pattern = (s_settings->vibe_pattern + 1) % VP_COUNT;
#if SYSTEM_VIBES
              // Give a short sample of the system patterns
              preview_vibe_pattern(s_settings->vibe_pattern);
#endif
              break;
            case MAIN_MENU_AUTOCLOSE_ITEM:
              s_settings->autoclose_timeout = (s_settings->autoclose_timeout + 1) % 11;
              break;
#if ALARM_SOUND
            case MAIN_MENU_ALARMSOUND_ITEM:
              // Cycle through the sound options and play a short preview of the new one
              s_settings->alarm_sound = (s_settings->alarm_sound + 1) % AS_Count;
              preview_alarm_sound();
              break;
            case MAIN_MENU_SOUNDDELAY_ITEM:
              // Move to the next option (Off, 15/30/45 seconds, 1/2/3 minutes)
              s_settings->sound_delay = next_sound_delay(s_settings->sound_delay);
              break;
            case MAIN_MENU_SOUNDONLY_ITEM:
              // Cycle Always, Until sound, Never
              s_settings->vibe_with_sound = (s_settings->vibe_with_sound + 1) % VWS_Count;
              break;
            case MAIN_MENU_STARTVOLUME_ITEM:
              // Cycle 10%, 20% ... 100%, and play the sound at the new volume
              s_settings->sound_start_volume = (start_volume() >= 100) ? 10 : start_volume() + 10;
              preview_alarm_sound();
              break;
#endif
          }
          break;
        
        case MAIN_MENU_SMART_SECTION:
          switch (cell_index->row) {
            case MAIN_MENU_SMARTALARM_ITEM:
              s_settings->smart_alarm = !s_settings->smart_alarm;
              break;
            case MAIN_MENU_SMARTPERIOD_ITEM:
    #ifdef PBL_PLATFORM_APLITE
              s_settings->monitor_period += 5;
              if (s_settings->monitor_period > 60) s_settings->monitor_period = 5;
    #else
              show_periodset("Smart Alarm Monitor Period", s_settings->monitor_period, 5, 60, monitorperiod_set);
    #endif
              break;
            case MAIN_MENU_MOVESENSITIVITY_ITEM:
              s_settings->sensitivity = (s_settings->sensitivity == MS_HIGH ? MS_LOW : s_settings->sensitivity + 1);
              break;
            case MAIN_MENU_GOOB_ITEM:
              if (s_settings->goob_mode == GM_AfterStop && s_settings->goob_monitor_period == 30) {
                s_settings->goob_mode = GM_Off;
                s_settings->goob_monitor_period = 5;
              } else if (s_settings->goob_mode == GM_Off) {
                s_settings->goob_mode = GM_AfterAlarm;
                s_settings->goob_monitor_period = 5;
              } else if (s_settings->goob_mode == GM_AfterAlarm) {
                s_settings->goob_mode = GM_AfterStop;
              } else {
                s_settings->goob_mode = GM_AfterAlarm;
                s_settings->goob_monitor_period += 5;
              }
              break;
          }
          break;
        
        case MAIN_MENU_DST_SECTION:
          switch (cell_index->row) {
            case MAIN_MENU_DSTDAYCHECK_ITEM:
              // Cycle DST check day between Sunday, Tuesday, Friday, and OFF
              switch (s_settings->dst_check_day) {
                case SUNDAY:
                  s_settings->dst_check_day = TUESDAY;
                  break;
                case TUESDAY:
                  s_settings->dst_check_day = FRIDAY;
                  break;
                case FRIDAY:
                  s_settings->dst_check_day = 0;
                  break;
                default:
                  s_settings->dst_check_day = SUNDAY;
                  break;
              }
              break;
            case MAIN_MENU_DSTDAYHOUR_ITEM:
              // Cycle DST check hour between 3AM and 9AM
              s_settings->dst_check_hour++;
              if (s_settings->dst_check_hour > 9) s_settings->dst_check_hour = 3;
              break;
          }
          break;
      }
      break;
    
    
    case ML_Alarms:
      switch (cell_index->row) {
        case 0:
          // One-Time Alarm
          show_alarmtime(-2, 
                         s_settings->one_time_alarm.enabled ? s_settings->one_time_alarm.hour : 7,
                         s_settings->one_time_alarm.enabled ? s_settings->one_time_alarm.minute : 0,
                         alarm_set);
          break;
        case 1:
          // All-Days setting
          if (is_alarms_mixed())
            show_alarmtime(-1, 7, 0, alarm_set);
          else
            show_alarmtime(-1, 
                           s_alarms[0].enabled ? s_alarms[0].hour : 7, 
                           s_alarms[0].enabled ? s_alarms[0].minute : 0, 
                           alarm_set);
      
          break;
        default:
          // Individual day alarms
          show_alarmtime(cell_index->row-2, 
                         s_alarms[cell_index->row-2].enabled ? s_alarms[cell_index->row-2].hour : 7, 
                         s_alarms[cell_index->row-2].enabled ? s_alarms[cell_index->row-2].minute : 0, 
                         alarm_set);
          break;
      }
      break;
  }
  
  layer_mark_dirty(menu_layer_get_layer(settings_layer));
}


// Process menu item long select clicks (Toggles alarms on/off)
static void menu_longselect_callback(MenuLayer *menu_layer, MenuIndex *cell_index, void *data) {
  
  switch (s_menulevel) {
    case ML_Main:
      // No long select on main menu
      break;
    
    case ML_Alarms:
      switch (cell_index->row) {
        case 0:
          // One-Time Alarm
          if (s_settings->one_time_alarm.enabled) {
            s_settings->one_time_alarm.enabled = false;  
          } else {
            s_settings->one_time_alarm.enabled = true;
            s_settings->one_time_alarm.hour = 7;
            s_settings->one_time_alarm.minute = 0;
          }
          break;
        case 1:
          // All-Days Setting
          if (is_alarms_mixed()) {
            for (uint8_t i = 0; i <= 6; i++)
              s_alarms[i].enabled = false;
          } else {
            for (uint8_t i = 0; i <= 6; i++) {
              if (s_alarms[i].enabled) {
                s_alarms[i].enabled = false;
              } else {
                s_alarms[i].enabled = true;
                s_alarms[i].hour = 7;
                s_alarms[i].minute = 0;
              }
            }
          }
          break;
        default:
          // Individual day alarms
          if (s_alarms[cell_index->row-2].enabled) {
            s_alarms[cell_index->row-2].enabled = false;
          } else {
            s_alarms[cell_index->row-2].enabled = true;
            s_alarms[cell_index->row-2].hour = 7;
            s_alarms[cell_index->row-2].minute = 0;
          }
          break;
      }
      layer_mark_dirty(menu_layer_get_layer(settings_layer));
      break;
  }
}

static void back_click_handler(ClickRecognizerRef recognizer, void *context) {
  switch (s_menulevel) {
    case ML_Main:
      hide_settings();
      break;
    case ML_Alarms:
      s_menulevel = ML_Main;
      menu_layer_reload_data(settings_layer);
      MenuIndex idx = {.section = MAIN_MENU_ALARM_SECTION, .row = MAIN_MENU_ALARMS_ITEM};
      menu_layer_set_selected_index(settings_layer, idx, MenuRowAlignCenter, false);
      layer_mark_dirty(menu_layer_get_layer(settings_layer));
      break;
  }
}

static void select_click_handler(ClickRecognizerRef recognizer, void *context) {
  MenuIndex idx = menu_layer_get_selected_index(settings_layer);
  menu_select_callback(settings_layer, &idx, NULL);
}

static void longselect_click_handler(ClickRecognizerRef recognizer, void *context) {
  MenuIndex idx = menu_layer_get_selected_index(settings_layer);
  menu_longselect_callback(settings_layer, &idx, NULL);
}

// Aplite scrolls the menu without animation, as the scroll animation needs memory it doesn't have
#ifdef PBL_PLATFORM_APLITE
#define SCROLL_ANIMATED false
#else
#define SCROLL_ANIMATED true
#endif

static void up_click_handler(ClickRecognizerRef recognizer, void *context) {
  menu_layer_set_selected_next(settings_layer, true, MenuRowAlignCenter, SCROLL_ANIMATED);
}

static void down_click_handler(ClickRecognizerRef recognizer, void *context) {
  menu_layer_set_selected_next(settings_layer, false, MenuRowAlignCenter, SCROLL_ANIMATED);
}

static void click_config_provider(void *context) {
  window_single_click_subscribe(BUTTON_ID_BACK, back_click_handler);
  // Have to reimplement the menu up/down/select clicks in order to override window back click as well.
  // The repeating subscriptions also handle single presses, so Up/Down are only subscribed once.
  window_single_click_subscribe(BUTTON_ID_SELECT, select_click_handler);
  window_long_click_subscribe(BUTTON_ID_SELECT, 1000, longselect_click_handler, NULL);
  window_single_repeating_click_subscribe(BUTTON_ID_UP, 250, up_click_handler);
  window_single_repeating_click_subscribe(BUTTON_ID_DOWN, 250, down_click_handler);
}

static void handle_window_unload(Window* window) {
#if ALARM_SOUND
  // Don't let a sound preview carry on after leaving Settings
  stop_preview();
#endif
  destroy_ui();
}

void show_settings(alarm *alarms, struct Settings_st *settings, SettingsClosedCallBack settings_closed) {
  initialise_ui();
  window_set_window_handlers(s_window, (WindowHandlers) {
    .unload = handle_window_unload,
  });
  
  s_alarms = alarms;
  s_settings = settings;
  s_settings_closed = settings_closed;
  
  // Set all the callbacks for the menu layer
  menu_layer_set_callbacks(settings_layer, NULL, (MenuLayerCallbacks){
    .get_num_sections = menu_get_num_sections_callback,
    .get_num_rows = menu_get_num_rows_callback,
    .get_header_height = menu_get_header_height_callback,
    .draw_header = menu_draw_header_callback,
    .draw_row = menu_draw_row_callback,
#if BIG_SCREEN
    .get_cell_height = s_extra_large ? menu_get_cell_height_callback : NULL,
#endif
  });
  
  window_set_click_config_provider(s_window, click_config_provider);
  
  window_stack_push(s_window, true);
}

void hide_settings(void) {
  window_stack_remove(s_window, true);
}