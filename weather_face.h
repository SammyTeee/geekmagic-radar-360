#pragma once
#include "flight_feed.h"
#include "sweep_canvas.h"

namespace weather_face {
struct Conditions {
  double temperature, wind, direction, gusts;
  uint32_t updated;
};
inline std::atomic<bool> visible{false};
inline bool use_live_tiles=true;
inline std::mutex lock;
inline Conditions latest{};

inline void update() {
  static uint32_t last_attempt=0;
  const uint32_t now=esphome::millis();
  uint32_t interval;
  {
    std::lock_guard<std::mutex> guard(lock);
    interval=latest.updated && now-latest.updated<900000 ? 900000 : 60000;
  }
  if(!visible.load() || (last_attempt && now-last_attempt<interval)) return;
  last_attempt=now;
  char url[256];
  snprintf(url,sizeof url,"https://api.open-meteo.com/v1/forecast?latitude=%.2f&longitude=%.2f"
           "&current=temperature_2m,wind_speed_10m,wind_direction_10m,wind_gusts_10m&wind_speed_unit=mph",
           flights::latitude,flights::longitude);
  std::string body;
  if(flights::get(url,body)!=200) return;
  auto *root=cJSON_Parse(body.c_str());
  auto *current=cJSON_GetObjectItemCaseSensitive(root,"current");
  Conditions next{flights::number(current,"temperature_2m"),flights::number(current,"wind_speed_10m"),
                  flights::number(current,"wind_direction_10m"),flights::number(current,"wind_gusts_10m"),
                  esphome::millis()};
  cJSON_Delete(root);
  if(!std::isfinite(next.temperature) || !std::isfinite(next.wind) ||
     !std::isfinite(next.direction) || !std::isfinite(next.gusts)) return;
  std::lock_guard<std::mutex> guard(lock);
  latest=next;
}

inline void draw(esphome::display::Display &panel,SweepCanvas &canvas,
                 esphome::display::BaseFont *temperature_font,
                 esphome::display::BaseFont *small,const SweepCanvas::MapPalette &palette,bool entering) {
  using esphome::display::TextAlign;
  Conditions current;
  {
    std::lock_guard<std::mutex> guard(lock);
    current=latest;
  }
  static uint32_t previous=0;
  static bool previous_day=false, previous_stale=false;
  const bool stale=current.updated && esphome::millis()-current.updated>1800000;
  if(!entering && current.updated==previous && palette.day==previous_day && stale==previous_stale) return;
  previous=current.updated;
  previous_day=palette.day;
  previous_stale=stale;
  const bool cached=canvas.ready();
  auto &face=cached ? static_cast<esphome::display::Display &>(canvas) : panel;
  if(cached) canvas.begin_cache();
  face.fill(palette.background);
  face.circle(180,180,156,palette.grid);
  for(int tick=0;tick<36;++tick) {
    const float angle=tick*0.174532925f;
    const float x=sinf(angle), y=-cosf(angle);
    const int inner=tick%9==0 ? 145 : 151;
    face.line(180+lroundf(inner*x),180+lroundf(inner*y),
              180+lroundf(156*x),180+lroundf(156*y),palette.grid);
  }
  face.print(180,51,small,palette.ink,TextAlign::CENTER,"N");
  face.print(309,180,small,palette.ink,TextAlign::CENTER,"E");
  face.print(180,309,small,palette.ink,TextAlign::CENTER,"S");
  face.print(51,180,small,palette.ink,TextAlign::CENTER,"W");
  if(current.updated) {
    const float angle=current.direction*0.0174532925f;
    const float x=sinf(angle),y=-cosf(angle);
    if(current.wind>=1) {
      face.filled_triangle(180+lroundf(172*x),180+lroundf(172*y),
                           180+lroundf(149*x-9*y),180+lroundf(149*y+9*x),
                           180+lroundf(149*x+9*y),180+lroundf(149*y-9*x),palette.aircraft);
    }
    face.printf(180,148,temperature_font,palette.ink,TextAlign::CENTER,"%.0f°",current.temperature);
    face.printf(180,204,small,palette.ink,TextAlign::CENTER,"Wind %.0f mph",current.wind);
    face.printf(180,230,small,palette.ink,TextAlign::CENTER,"Gusts %.0f mph",current.gusts);
    if(stale) face.print(180,260,small,palette.ink,TextAlign::CENTER,"Last reading");
  } else {
    face.print(180,180,small,palette.ink,TextAlign::CENTER,"Waiting for weather");
  }
  if(cached) {
    canvas.begin_frame(true);
    canvas.flush(panel);
  }
}
}
