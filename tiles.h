#pragma once
#include <pngle.h>
#include <atomic>
#include <cmath>
#include <esp_heap_caps.h>
#include "flight_feed.h"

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
