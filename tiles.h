#pragma once
#include <pngle.h>
#include <atomic>
#include <cmath>
#include <esp_heap_caps.h>
#include "flight_feed.h"
#include "airports.h"

namespace tiles {
// The network task owns the cache. A completed tile is immutable until reboot.
struct Tile {
  int z,x,y;
  uint8_t *pixels;
  uint32_t retry=0;
};
inline std::vector<Tile> cache;
inline std::atomic<int> requested{0};
inline std::atomic<unsigned> revision{0};
inline std::atomic<uint8_t*> layers[12]{};
inline constexpr double ranges[]={0.5,1,5.0/3,2.5,5,10,15,20,25,30,40,50};
inline void pixel(pngle_t *decoder,uint32_t x,uint32_t y,uint32_t w,uint32_t h,const uint8_t rgba[4]) {
  auto *out=static_cast<uint8_t*>(pngle_get_user_data(decoder));
  if(x<256 && y<256) out[y*256+x]=(77*rgba[0]+150*rgba[1]+29*rgba[2])>>8;
}
inline bool download(Tile &tile) {
  char url[128];
  snprintf(url,sizeof url,"https://tile.openstreetmap.org/%d/%d/%d.png",tile.z,tile.x,tile.y);
  std::string bytes;
  if(flights::get(url,bytes)!=200 || bytes.size()<32) return false;
  auto *output=static_cast<uint8_t*>(heap_caps_calloc(65536,1,MALLOC_CAP_SPIRAM));
  auto *decoder=pngle_new();
  bool ok=false;
  if(output && decoder) {
    pngle_set_user_data(decoder,output);
    pngle_set_draw_callback(decoder,pixel);
    int consumed=pngle_feed(decoder,bytes.data(),bytes.size());
    ok=consumed==int(bytes.size()) && pngle_get_width(decoder)==256 && pngle_get_height(decoder)==256;
  }
  if(decoder) pngle_destroy(decoder);
  if(ok) tile.pixels=output;
  else heap_caps_free(output);
  return ok;
}
template<typename Canvas,typename Font>
void draw_airports(Canvas &canvas,float km,Font *font,esphome::Color color,esphome::Color background) {
  using esphome::display::TextAlign;
  constexpr double radians=0.0174532925199433;
  constexpr double earth_km=6378.137;
  double lat=flights::latitude*radians;
  double cos_lat=cos(lat);
  double center_y=asinh(tan(lat));
  double pixels_per_radian=177*earth_km*cos_lat/km;
  int32_t min_lat=floor((flights::latitude-km/(earth_km*radians))*100000);
  int32_t max_lat=ceil((flights::latitude+km/(earth_km*radians))*100000);
  auto end=std::end(airports::records);
  auto first=std::lower_bound(std::begin(airports::records),end,min_lat,
      [](const airports::Airport &airport,int32_t limit) { return airport.latitude<limit; });
  struct Marker { int x,y; const char *code; };
  struct Bounds {
    int l,t,r,b;
    bool overlaps(const Bounds &other) const {
      return l<other.r && other.l<r && t<other.b && other.t<b;
    }
  };
  std::vector<Marker> markers;
  const Bounds map_credit{75,29,285,49};
  const Bounds zoom_label{76,298,284,322};
  for(auto airport=first;airport!=end && airport->latitude<=max_lat;++airport) {
    double airport_lat=airport->latitude*0.00001*radians;
    double lon_delta=std::remainder(airport->longitude*0.00001-flights::longitude,360.0);
    int x=lround(lon_delta*radians*pixels_per_radian);
    int y=lround((center_y-asinh(tan(airport_lat)))*pixels_per_radian);
    if(std::abs(x)>168 || std::abs(y)>168 || x*x+y*y>168*168) continue;
    x+=180;
    y+=180;
    if(Bounds{x-3,y-5,x+3,y+5}.overlaps(map_credit)) continue;
    canvas.draw_airport(x,y,color);
    markers.push_back({x,y,airport->code});
  }

  // Prefer short airport codes, then airports closest to the radar centre.
  auto placement_priority=[](const Marker &marker) {
    int x=marker.x-180, y=marker.y-180;
    return std::pair{strlen(marker.code)!=3,x*x+y*y};
  };
  std::stable_sort(markers.begin(),markers.end(),[&](const Marker &a,const Marker &b) {
    return placement_priority(a)<placement_priority(b);
  });
  std::vector<Bounds> labels;
  for(const auto &marker : markers) {
    if(!marker.code[0] || labels.size()==12) continue;
    int w,h,l,t;
    canvas.get_text_bounds(180,180,marker.code,font,TextAlign::CENTER,&l,&t,&w,&h);
    int dx=w/2+8, dy=h/2+8;
    int inward_x=marker.x<180 ? 1 : -1;
    int inward_y=marker.y<180 ? 1 : -1;
    const std::pair<int,int> offsets[]={
      {0,inward_y*dy}, {inward_x*dx,0}, {inward_x*dx,inward_y*dy},
      {0,-inward_y*dy}, {-inward_x*dx,0}, {inward_x*dx,-inward_y*dy},
      {-inward_x*dx,inward_y*dy}, {-inward_x*dx,-inward_y*dy},
    };
    for(const auto &[ox,oy] : offsets) {
      int x=marker.x+ox, y=marker.y+oy;
      canvas.get_text_bounds(x,y,marker.code,font,TextAlign::CENTER,&l,&t,&w,&h);
      Bounds box{l-2,t-1,l+w+2,t+h+1};
      int edge_x=std::max(std::abs(box.l-180),std::abs(box.r-180));
      int edge_y=std::max(std::abs(box.t-180),std::abs(box.b-180));
      if(edge_x*edge_x+edge_y*edge_y>174*174 || box.overlaps(map_credit) || box.overlaps(zoom_label)) continue;
      if(std::any_of(labels.begin(),labels.end(),[&](const Bounds &other) {
        return box.overlaps(other);
      })) continue;
      if(std::any_of(markers.begin(),markers.end(),[&](const Marker &other) {
        return box.overlaps({other.x-3,other.y-5,other.x+3,other.y+5});
      })) continue;
      labels.push_back(box);
      canvas.filled_rectangle(box.l,box.t,box.r-box.l,box.b-box.t,background);
      canvas.print(x,y,font,color,TextAlign::CENTER,marker.code);
      canvas.protect_cached_region(box.l,box.t,box.r-box.l,box.b-box.t);
      break;
    }
  }
}

inline void update() {
  int slot=requested.load();
  if(slot<0 || slot>=12 || layers[slot].load()) return;
  double lat=flights::latitude*0.0174532925199433;
  double metres=ranges[slot]*1000;
  double circumference=40075016.686*cos(lat);
  int z=std::clamp(int(round(log2(177*circumference/(256*metres)))),1,18);
  int n=1<<z;
  double cx=(flights::longitude+180)/360*n*256;
  double cy=(1-asinh(tan(lat))/M_PI)*n*128;
  double step=metres*n*256/(177*circumference);
  int left=floor((cx-180*step)/256), top=floor((cy-180*step)/256);
  int right=floor((cx+179*step)/256), bottom=floor((cy+179*step)/256);
  uint8_t *grid[4][4]{};
  if(right-left>=4 || bottom-top>=4) return;
  for(int y=top;y<=bottom;y++) for(int x=left;x<=right;x++) {
    int tx=(x+n)%n, ty=std::clamp(y,0,n-1);
    auto found=std::find_if(cache.begin(),cache.end(),[&](const Tile &t){
      return t.z==z && t.x==tx && t.y==ty;
    });
    if(found==cache.end()) {
      cache.push_back({z,tx,ty,nullptr});
      found=cache.end()-1;
    }
    if(!found->pixels) {
      if(found->retry && int32_t(esphome::millis()-found->retry)<0) return;
      if(!download(*found)) found->retry=esphome::millis()+120000;
      return;
    }
    grid[y-top][x-left]=found->pixels;
  }
  auto *layer=static_cast<uint8_t*>(heap_caps_malloc(360*360,MALLOC_CAP_SPIRAM));
  if(!layer) return;
  for(int y=0;y<360;y++) for(int x=0;x<360;x++) {
    int px=floor(cx+(x-180)*step)-left*256;
    int py=floor(cy+(y-180)*step)-top*256;
    layer[y*360+x]=grid[py/256][px/256][(py%256)*256+px%256];
  }
  layers[slot].store(layer);
  ++revision;
}
}
