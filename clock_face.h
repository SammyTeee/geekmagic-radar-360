#pragma once
#include "sweep_canvas.h"
#include "esphome/core/time.h"
#include <sys/time.h>

inline void draw_radar_clock(esphome::display::Display &panel, SweepCanvas &canvas,
                            esphome::display::BaseFont *large,
                            esphome::display::BaseFont *small, bool entering) {
  using esphome::Color;
  using esphome::ESPTime;
  using esphome::display::TextAlign;
  const Color ink(220,235,242), teal(58,216,187), amber(255,174,75), grid(38,64,75);
  bool cached=canvas.ready();
  auto &face=cached ? static_cast<esphome::display::Display &>(canvas) : panel;
  bool redraw=entering || !cached;
  constexpr int center=180;
  constexpr float turn=6.2831853f;
  auto radial_line = [&](float fraction, int inner, int outer, Color color) {
    float angle=fraction*turn-turn/4;
    float x=cosf(angle), y=sinf(angle);
    face.line(center+lroundf(inner*x),center+lroundf(inner*y),
              center+lroundf(outer*x),center+lroundf(outer*y),color);
  };
  if (redraw) {
    if (cached) canvas.begin_cache();
    face.fill(Color(6,16,23));
    for (int tick=0; tick<60; ++tick) {
      bool hour=tick%5==0;
      radial_line(tick/60.0f,hour?147:156,164,hour?ink:grid);
    }
    face.print(center,57,large,ink,TextAlign::CENTER,"12");
    face.print(303,center,large,ink,TextAlign::CENTER,"3");
    face.print(center,303,large,ink,TextAlign::CENTER,"6");
    face.print(57,center,large,ink,TextAlign::CENTER,"9");
  }
  if (cached) canvas.begin_frame(redraw);

  struct timeval now{};
  gettimeofday(&now,nullptr);
  const auto local=ESPTime::from_epoch_local(now.tv_sec);
  if (local.is_valid()) {
    float seconds=local.second+now.tv_usec/1000000.0f;
    float minutes=local.minute+seconds/60.0f;
    radial_line(((local.hour%12)+minutes/60.0f)/12.0f,0,75,ink);
    radial_line(minutes/60.0f,0,108,teal);
    radial_line(seconds/60.0f,-16,137,amber);
    face.filled_circle(center,center,4,amber);
  } else {
    face.print(center,center,small,ink,TextAlign::CENTER,"Syncing time");
  }
  if (cached) canvas.flush(panel);
}
