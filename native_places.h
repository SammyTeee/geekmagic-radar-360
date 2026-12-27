#pragma once
#include "native-map-data.h"
#include "sweep_canvas.h"
#include "flight_feed.h"

#define RADAR_NATIVE_PLACES
namespace native_places {
constexpr double rad=M_PI/180.0;
inline double dx,dy;
struct Label { int x,y; const char *text; };
inline std::vector<Label> visible;

inline bool in_area() {
  const double km_per_rad=6378.137*cos(local_map_data::lat*rad);
  dx=std::remainder(flights::longitude-local_map_data::lon,360.0)*rad*km_per_rad;
  dy=(asinh(tan(local_map_data::lat*rad))-asinh(tan(flights::latitude*rad)))*km_per_rad;
  return hypot(dx,dy)<0.25;
}

inline void background(SweepCanvas &canvas,const SweepCanvas::MapPalette &palette,float km) {
  using namespace local_map_data;
  constexpr float extents[]={5.f/3,5,10,25,50};
  const unsigned char *layers[]={layer0,layer1,layer2,layer3,layer4};
  int i=0;
  while(i<4 && extents[i]<km) ++i;
  int xs[360],ys[360];
  for(int p=0;p<360;++p) {
    const float offset=(p-180)*km/177;
    xs[p]=std::clamp(180+int(lround((dx+offset)*180/extents[i])),0,359);
    ys[p]=std::clamp(180+int(lround((dy+offset)*180/extents[i])),0,359);
  }
  for(int y=0;y<360;++y) for(int x=0;x<360;++x)
    canvas.draw_pixel_at(x,y,palette.map_pixel(255-layers[i][360*ys[y]+xs[x]]));
  visible.clear();
  for(const auto &place : map_places) {
    if(!place.name) break;
    if(place.airport) continue;  // Airport codes have their own native layer.
    int x=lround((place.x-dx)*177/km), y=lround((place.y-dy)*177/km);
    if(x*x+y*y<=168*168) visible.push_back({180+x,180+y,place.name});
  }
}

template<typename Font>
void draw(SweepCanvas &canvas,Font *font,esphome::Color color,int limit) {
  using esphome::display::TextAlign;
  for(const auto &place : visible) {
    if(canvas.draw_label(place.x,place.y+3,font,color,TextAlign::TOP_CENTER,place.text) ||
       canvas.draw_label(place.x,place.y-3,font,color,TextAlign::BOTTOM_CENTER,place.text))
      if(--limit==0) break;
  }
}
}
