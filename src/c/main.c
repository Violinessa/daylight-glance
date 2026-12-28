#include <pebble.h>
#include <math.h>

static Window *s_window;
static Layer *s_canvas;
static char s_time[12], s_date[24];
static char s_temp[12] = "--", s_high[12] = "--", s_low[12] = "--";
static char s_sunrise[12] = "--:--", s_sunset[12] = "--:--";
static char s_weather[24] = "Weather loading";
static char s_agenda1[48] = "Calendar not connected";
static char s_agenda2[48] = "Open setup notes";
static int s_battery = 0, s_steps = 0;
static bool s_solar_valid;
static int s_solar_noon, s_solar_state, s_day_of_year = -1;
static double s_latitude, s_declination;
static time_t s_weather_updated_at;
static GColor s_solar_arc_colors[144];
static const int STEP_GOAL = 10000;

static void text(GContext *ctx, const char *value, GRect rect, const char *font, GTextAlignment align) {
  graphics_context_set_text_color(ctx, GColorBlack);
  graphics_draw_text(ctx, value, fonts_get_system_font(font), rect,
                     GTextOverflowModeTrailingEllipsis, align, NULL);
}
static void rule(GContext *ctx, int y) {
  graphics_context_set_stroke_color(ctx, GColorLightGray);
  graphics_draw_line(ctx, GPoint(17,y), GPoint(183,y));
}
static void draw_bar(GContext *ctx, int x, int y, int h, int percent, GColor color) {
  percent = percent < 0 ? 0 : (percent > 100 ? 100 : percent);
  graphics_context_set_stroke_color(ctx, GColorDarkGray);
  graphics_context_set_stroke_width(ctx, 1);
  graphics_draw_rect(ctx, GRect(x,y,7,h));
  graphics_context_set_fill_color(ctx, color);
  int fill = (h-2)*percent/100;
  graphics_fill_rect(ctx, GRect(x+1,y+h-1-fill,5,fill), 0, GCornerNone);
}
static double solar_altitude(int minute) {
  const double radians = 0.017453292519943295;
  double lat = s_latitude * radians;
  double dec = s_declination * radians;
  double hour_angle = (minute - s_solar_noon) * 0.25 * radians;
  double sine = sin(lat) * sin(dec) + cos(lat) * cos(dec) * cos(hour_angle);
  if (sine > 1.0) sine = 1.0;
  if (sine < -1.0) sine = -1.0;
  return asin(sine) / radians;
}
static GPoint solar_arc_point(int minute) {
  int x = 19 + 162 * minute / 1440;
  double fraction = (double)minute / 1440.0;
  int y = 33 - (int)lround(11.0 * sin(3.141592653589793 * fraction));
  return GPoint(x, y);
}
static GColor solar_color(int minute, double altitude) {
  if (altitude < -6.0) return GColorCadetBlue;
  if (altitude < 0.0) return minute < s_solar_noon ? GColorRajah : GColorLavenderIndigo;
  return GColorChromeYellow;
}
static void rebuild_solar_arc(void) {
  if (!s_solar_valid) return;
  for (int i = 0; i < 144; i++) {
    int middle = i * 10 + 5;
    s_solar_arc_colors[i] = solar_color(middle, solar_altitude(middle));
  }
}
static void draw_solar_arc(GContext *ctx, int current_minute) {
  if (!s_solar_valid) {
    graphics_context_set_stroke_color(ctx, GColorLightGray);
    graphics_context_set_stroke_width(ctx, 3);
    graphics_draw_line(ctx, solar_arc_point(0), solar_arc_point(1440));
    graphics_context_set_stroke_width(ctx, 1);
    return;
  }

  graphics_context_set_stroke_width(ctx, 3);
  // Ten-minute samples retain short civil-twilight bands at this display scale.
  for (int i = 0; i < 144; i++) {
    int minute = i * 10;
    graphics_context_set_stroke_color(ctx, s_solar_arc_colors[i]);
    graphics_draw_line(ctx, solar_arc_point(minute), solar_arc_point(minute + 10));
  }
  graphics_context_set_stroke_width(ctx, 1);

  GPoint marker = solar_arc_point(current_minute);
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_context_set_stroke_color(ctx, GColorBlack);
  graphics_fill_circle(ctx, marker, 3);
  graphics_draw_circle(ctx, marker, 3);
}
static int solar_progress(double altitude) {
  double peak = solar_altitude(s_solar_noon);
  double span = peak + 6.0;
  if (span <= 0.0 || altitude <= -6.0) return 0;
  double progress = (altitude + 6.0) * 100.0 / span;
  if (progress > 100.0) progress = 100.0;
  return (int)lround(progress);
}
static void request_solar_refresh(void) {
  DictionaryIterator *iter;
  if (app_message_outbox_begin(&iter) != APP_MSG_OK) {
    APP_LOG(APP_LOG_LEVEL_WARNING, "Could not start solar refresh request");
    return;
  }
  if (dict_write_uint8(iter, MESSAGE_KEY_Refresh, 1) != DICT_OK) {
    APP_LOG(APP_LOG_LEVEL_WARNING, "Could not encode solar refresh request");
    return;
  }
  if (app_message_outbox_send() != APP_MSG_OK) APP_LOG(APP_LOG_LEVEL_WARNING, "Solar refresh request failed");
}
static void canvas_update(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_rect(ctx,b,0,GCornerNone);
  draw_bar(ctx,4,38,139,s_steps*100/STEP_GOAL,GColorCobaltBlue);
  time_t now = time(NULL);
  struct tm *t = localtime(&now);
  int current_minute = t ? t->tm_hour * 60 + t->tm_min : 0;
  double altitude = s_solar_valid ? solar_altitude(current_minute) : -90.0;
  GColor solar_bar = s_solar_valid ? solar_color(current_minute, altitude) : GColorLightGray;
  draw_bar(ctx,189,38,139,s_solar_valid ? solar_progress(altitude) : 0,solar_bar);
  text(ctx,"ST",GRect(0,22,16,16),FONT_KEY_GOTHIC_14,GTextAlignmentCenter);
  text(ctx,"SUN",GRect(184,22,16,16),FONT_KEY_GOTHIC_14,GTextAlignmentCenter);
  text(ctx,s_date,GRect(18,2,132,20),FONT_KEY_GOTHIC_14_BOLD,GTextAlignmentLeft);
  char battery[12]; snprintf(battery,sizeof(battery),"%d%%",s_battery);
  text(ctx,battery,GRect(151,2,32,20),FONT_KEY_GOTHIC_14,GTextAlignmentRight);
  draw_solar_arc(ctx,current_minute);
  text(ctx,s_time,GRect(17,34,166,54),FONT_KEY_BITHAM_42_BOLD,GTextAlignmentCenter);
  rule(ctx,88);
  char weatherline[48]; snprintf(weatherline,sizeof(weatherline),"%s  H:%s L:%s",s_temp,s_high,s_low);
  text(ctx,weatherline,GRect(18,91,165,27),FONT_KEY_GOTHIC_24_BOLD,GTextAlignmentCenter);
  text(ctx,s_weather,GRect(18,117,165,19),FONT_KEY_GOTHIC_14,GTextAlignmentCenter);
  char solar[40];
  if (s_solar_state == 1) snprintf(solar,sizeof(solar),"Midnight sun");
  else if (s_solar_state == 2) snprintf(solar,sizeof(solar),"Polar night");
  else snprintf(solar,sizeof(solar),"Rise %s  Set %s",s_sunrise,s_sunset);
  text(ctx,solar,GRect(18,135,165,23),FONT_KEY_GOTHIC_18,GTextAlignmentCenter);
  rule(ctx,158);
  text(ctx,s_agenda1,GRect(18,163,165,22),FONT_KEY_GOTHIC_18,GTextAlignmentLeft);
  text(ctx,s_agenda2,GRect(18,184,165,22),FONT_KEY_GOTHIC_18,GTextAlignmentLeft);
  rule(ctx,207);
  char steps[36]; snprintf(steps,sizeof(steps),"Steps %d / %d",s_steps,STEP_GOAL);
  text(ctx,steps,GRect(18,208,165,20),FONT_KEY_GOTHIC_18_BOLD,GTextAlignmentCenter);
}
static void update_clock(void) {
  time_t now = time(NULL);
  struct tm *t = localtime(&now);
  strftime(s_time,sizeof(s_time),clock_is_24h_style()?"%H:%M":"%I:%M",t);
  if (!clock_is_24h_style() && s_time[0]=='0') memmove(s_time,s_time+1,strlen(s_time));
  strftime(s_date,sizeof(s_date),"%a, %b %e",t);
  layer_mark_dirty(s_canvas);
}
static void tick(struct tm *t, TimeUnits units) {
  time_t now = time(NULL);
  if (t->tm_yday != s_day_of_year) {
    s_day_of_year = t->tm_yday;
    s_solar_valid = false;
    s_solar_state = 0;
    snprintf(s_sunrise, sizeof(s_sunrise), "--:--");
    snprintf(s_sunset, sizeof(s_sunset), "--:--");
    snprintf(s_weather, sizeof(s_weather), "Weather stale");
    request_solar_refresh();
  }
  if (s_weather_updated_at > 0 && now - s_weather_updated_at > 1800 &&
      strcmp(s_weather, "Weather stale") != 0) {
    snprintf(s_weather, sizeof(s_weather), "Weather stale");
  }
  update_clock();
}
static void battery(BatteryChargeState state) { s_battery=state.charge_percent; layer_mark_dirty(s_canvas); }
static void health(HealthEventType event, void *context) {
  if (health_service_metric_accessible(HealthMetricStepCount, time_start_of_today(), time(NULL)) == HealthServiceAccessibilityMaskAvailable) {
    s_steps=(int)health_service_sum_today(HealthMetricStepCount);
    layer_mark_dirty(s_canvas);
  }
}
static void inbox(DictionaryIterator *iter, void *context) {
  Tuple *tuple;
  if ((tuple=dict_find(iter,MESSAGE_KEY_Temperature))) snprintf(s_temp,sizeof(s_temp),"%s",tuple->value->cstring);
  if ((tuple=dict_find(iter,MESSAGE_KEY_High))) snprintf(s_high,sizeof(s_high),"%s",tuple->value->cstring);
  if ((tuple=dict_find(iter,MESSAGE_KEY_Low))) snprintf(s_low,sizeof(s_low),"%s",tuple->value->cstring);
  if ((tuple=dict_find(iter,MESSAGE_KEY_Sunrise))) snprintf(s_sunrise,sizeof(s_sunrise),"%s",tuple->value->cstring);
  if ((tuple=dict_find(iter,MESSAGE_KEY_Sunset))) snprintf(s_sunset,sizeof(s_sunset),"%s",tuple->value->cstring);
  if ((tuple=dict_find(iter,MESSAGE_KEY_WeatherStatus))) snprintf(s_weather,sizeof(s_weather),"%s",tuple->value->cstring);
  if ((tuple=dict_find(iter,MESSAGE_KEY_AgendaOne))) snprintf(s_agenda1,sizeof(s_agenda1),"%s",tuple->value->cstring);
  if ((tuple=dict_find(iter,MESSAGE_KEY_AgendaTwo))) snprintf(s_agenda2,sizeof(s_agenda2),"%s",tuple->value->cstring);
  if ((tuple=dict_find(iter,MESSAGE_KEY_SolarLatitude))) s_latitude=tuple->value->int32/10000.0;
  if ((tuple=dict_find(iter,MESSAGE_KEY_SolarDeclination))) s_declination=tuple->value->int32/10000.0;
  if ((tuple=dict_find(iter,MESSAGE_KEY_SolarNoon))) s_solar_noon=tuple->value->int32;
  if ((tuple=dict_find(iter,MESSAGE_KEY_SolarState))) s_solar_state=tuple->value->int32;
  if ((tuple=dict_find(iter,MESSAGE_KEY_SolarValid))) s_solar_valid=tuple->value->int16 != 0;
  if ((tuple=dict_find(iter,MESSAGE_KEY_WeatherUpdatedAt))) s_weather_updated_at=tuple->value->int32;
  rebuild_solar_arc();
  layer_mark_dirty(s_canvas);
}
static void init(void) {
  s_window=window_create();
  window_set_background_color(s_window,GColorWhite);
  s_canvas=layer_create(GRect(0,0,200,228));
  layer_set_update_proc(s_canvas,canvas_update);
  layer_add_child(window_get_root_layer(s_window),s_canvas);
  window_stack_push(s_window,true);
  tick_timer_service_subscribe(MINUTE_UNIT,tick);
  time_t now = time(NULL);
  struct tm *today = localtime(&now);
  if (today) s_day_of_year = today->tm_yday;
  battery_state_service_subscribe(battery);
  battery(battery_state_service_peek());
  health_service_events_subscribe(health,NULL);
  health(HealthEventSignificantUpdate,NULL);
  app_message_register_inbox_received(inbox);
  app_message_open(512,128);
  update_clock();
}
static void deinit(void) {
  health_service_events_unsubscribe();
  battery_state_service_unsubscribe();
  tick_timer_service_unsubscribe();
  layer_destroy(s_canvas);
  window_destroy(s_window);
}
int main(void) { init(); app_event_loop(); deinit(); }
