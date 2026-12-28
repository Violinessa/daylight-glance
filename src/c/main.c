#include <pebble.h>

static Window *s_window;
static Layer *s_canvas;
static char s_time[12], s_date[24];
static char s_temp[12] = "--", s_high[12] = "--", s_low[12] = "--";
static char s_sunrise[12] = "--:--", s_sunset[12] = "--:--";
static char s_weather[24] = "Weather loading";
static char s_agenda1[48] = "Calendar not connected";
static char s_agenda2[48] = "Open setup notes";
static int s_battery = 0, s_steps = 0;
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
  graphics_draw_rect(ctx, GRect(x,y,7,h));
  graphics_context_set_fill_color(ctx, color);
  int fill = (h-2)*percent/100;
  graphics_fill_rect(ctx, GRect(x+1,y+h-1-fill,5,fill), 0, GCornerNone);
}
static int daylight_percent(void) {
  // Approximate progress across the civil day until solar times are parsed on-watch.
  time_t now = time(NULL);
  struct tm *t = localtime(&now);
  return (t->tm_hour*60+t->tm_min)*100/1440;
}
static void canvas_update(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_rect(ctx,b,0,GCornerNone);
  draw_bar(ctx,4,38,139,s_steps*100/STEP_GOAL,GColorCobaltBlue);
  draw_bar(ctx,189,38,139,daylight_percent(),GColorChromeYellow);
  text(ctx,"ST",GRect(0,22,16,16),FONT_KEY_GOTHIC_14,GTextAlignmentCenter);
  text(ctx,"SUN",GRect(184,22,16,16),FONT_KEY_GOTHIC_14,GTextAlignmentCenter);
  text(ctx,s_date,GRect(18,4,145,25),FONT_KEY_GOTHIC_18_BOLD,GTextAlignmentLeft);
  char battery[12]; snprintf(battery,sizeof(battery),"%d%%",s_battery);
  text(ctx,battery,GRect(151,4,32,24),FONT_KEY_GOTHIC_18,GTextAlignmentRight);
  text(ctx,s_time,GRect(17,30,166,60),FONT_KEY_BITHAM_42_BOLD,GTextAlignmentCenter);
  rule(ctx,88);
  char weatherline[48]; snprintf(weatherline,sizeof(weatherline),"%s  H:%s L:%s",s_temp,s_high,s_low);
  text(ctx,weatherline,GRect(18,91,165,27),FONT_KEY_GOTHIC_24_BOLD,GTextAlignmentCenter);
  text(ctx,s_weather,GRect(18,117,165,19),FONT_KEY_GOTHIC_14,GTextAlignmentCenter);
  char solar[40]; snprintf(solar,sizeof(solar),"Rise %s  Set %s",s_sunrise,s_sunset);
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
static void tick(struct tm *t, TimeUnits units) { update_clock(); }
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
