#pragma once
#include "esphome/components/display/display.h"
#include "esphome/components/sun/sun.h"
#include "esp_heap_caps.h"

class SweepCanvas : public esphome::display::Display {
  static constexpr int width = 360, rows = 12, count = width/rows;
  struct Strip {
    int left=width, right=-1;
    void include(int x) {
      left=std::min(left,x);
      right=std::max(right,x);
    }
  };
  Strip last[count], current[count];
  uint16_t *base=nullptr, *frame=nullptr, *packed=nullptr;
  bool caching=false;

  struct Foreground {
    int x,y,w,h;
  };
  std::vector<Foreground> foreground;

 public:
  enum class AircraftClass { normal, police, military, special };

  struct MapPalette {
    bool day;
    esphome::Color background, ink, aircraft, airport, grid, place, sweep;

    esphome::Color map_pixel(int detail) const {
      if(day) return esphome::Color(236-detail/3,243-detail/4,240-detail/5);
      return esphome::Color(6+detail/3,18+detail/2,25+detail/2);
    }
  };

  static const MapPalette &map_palette(size_t mode,esphome::sun::Sun *sun) {
    static const MapPalette day{true,{236,243,240},{20,39,57},{0,105,100},
                                {139,71,0},{120,149,156},{47,66,73},{15,120,63}};
    static const MapPalette night{false,{6,16,23},{220,235,242},{58,216,187},
                                  {255,174,75},{38,64,75},{160,184,189},{65,255,120}};
    if(mode==1) return day;
    if(mode==2) return night;
    auto timestamp=sun->get_time()->timestamp_now();
    if(timestamp<1577836800) return night;
    static time_t last_minute=-1;
    static bool daylight=false;
    if(timestamp/60!=last_minute) {
      last_minute=timestamp/60;
      daylight=sun->is_above_horizon();
    }
    return daylight ? day : night;
  }

  void draw_aircraft(int x, int y, bool helicopter, int track, esphome::Color color,
                     AircraftClass kind, bool day) {
    switch(kind) {
      case AircraftClass::police:
        color=day ? esphome::Color(0,64,150) : esphome::Color(95,180,255);
        circle(x,y,9,color);
        break;
      case AircraftClass::military:
        color=day ? esphome::Color(108,35,145) : esphome::Color(225,150,255);
        line(x,y-11,x+11,y,color);
        line(x+11,y,x,y+11,color);
        line(x,y+11,x-11,y,color);
        line(x-11,y,x,y-11,color);
        break;
      case AircraftClass::special:
        color=day ? esphome::Color(119,88,0) : esphome::Color(255,225,95);
        rectangle(x-9,y-9,19,19,color);
        break;
      case AircraftClass::normal:
        break;
    }
    if (helicopter) {
      // Side profile with a main rotor, tail boom, and skid.
      line(x-5,y-5,x+6,y-5,color);
      line(x+1,y-4,x+1,y-2,color);
      filled_circle(x+2,y,3,color);
      line(x-6,y-2,x,y,color);
      line(x-6,y-4,x-6,y-1,color);
      line(x,y+3,x,y+4,color);
      line(x-2,y+4,x+5,y+4,color);
    } else {
      // Top view with swept wings and a short tailplane.
      float radians=(track<0 ? 0 : track)*0.01745329252f;
      float c=cosf(radians), s=sinf(radians);
      auto px=[&](int dx,int dy) { return x+lroundf(dx*c-dy*s); };
      auto py=[&](int dx,int dy) { return y+lroundf(dx*s+dy*c); };
      auto triangle=[&](int ax,int ay,int bx,int by,int cx,int cy) {
        filled_triangle(px(ax,ay),py(ax,ay),px(bx,by),py(bx,by),px(cx,cy),py(cx,cy),color);
      };
      triangle(0,-7,-1,5,1,5);
      triangle(0,-3,-7,2,7,2);
      triangle(0,3,-3,6,3,6);
    }
  }
  void draw_airport(int x,int y,esphome::Color color) {
    filled_rectangle(x-2,y-4,5,9,color);
    for(int offset : {-2,0,2})
      draw_pixel_at(x,y+offset,esphome::Color(6,16,23));
  }
  int get_width_internal() override { return width; }
  int get_height_internal() override { return width; }
  esphome::display::DisplayType get_display_type() override {
    return esphome::display::DISPLAY_TYPE_COLOR;
  }
  void update() override {}
  bool ready() {
    if (!base) {
      base=(uint16_t*)heap_caps_malloc(width*width*4,MALLOC_CAP_SPIRAM);
      if (!base) return false;
      frame=base+width*width;
    }
    if (!packed) packed=(uint16_t*)heap_caps_malloc(width*rows*2,MALLOC_CAP_DMA);
    return packed!=nullptr;
  }
  int opacity=256;
  void begin_cache() {
    caching=true;
    foreground.clear();
  }
  void protect_cached_region(int x,int y,int w,int h) {
    foreground.push_back({x,y,w,h});
  }
  void draw_pixel_at(int x,int y,esphome::Color color) override {
    if ((unsigned)x>=width || (unsigned)y>=width) return;
    uint16_t rgb=((color.r&248)<<8)|((color.g&252)<<3)|(color.b>>3);
    int offset=y*width+x;
    if (caching) base[offset]=__builtin_bswap16(rgb);
    else {
      if(opacity<256) {
        uint16_t bg=__builtin_bswap16(frame[offset]);
        auto blend=[&](int mask) {
          return (((rgb&mask)*opacity+(bg&mask)*(256-opacity))>>8)&mask;
        };
        rgb=blend(0xf800)|blend(0x7e0)|blend(31);
      }
      frame[offset]=__builtin_bswap16(rgb);
      current[y/rows].include(x);
    }
  }
  void glow_pixel(int x, int y, int brightness, bool day) {
    // Tint the cached map so the trail stays visible on either palette.
    int offset=y*width+x;
    uint16_t rgb=__builtin_bswap16(base[offset]);
    int red=(rgb>>11)&31, green=(rgb>>5)&63, blue=rgb&31;
    if(day) {
      red=std::max(0,red-brightness/2);
      green=std::max(0,green-brightness/4);
      blue=std::max(0,blue-brightness/3);
    } else {
      green=std::min(63,green+brightness);
      blue=std::min(31,blue+brightness/5);
    }
    frame[offset]=__builtin_bswap16((red<<11)|(green<<5)|blue);
    current[y/rows].include(x);
  }

  void begin_frame(bool rebuild) {
    caching=false;
    for(int i=0;i<count;i++) {
      if(rebuild) last[i]={0,width-1};
      const auto &s=last[i];
      if(s.left>s.right) continue;
      for(int y=i*rows;y<(i+1)*rows;y++) {
        int pos=y*width+s.left;
        memcpy(frame+pos,base+pos,2*(s.right-s.left+1));
      }
    }
  }
  void flush(esphome::display::Display &panel) {
    using namespace esphome::display;
    for(int i=0;i<count;i++) {
      auto bounds=last[i];
      bounds.left=std::min(bounds.left,current[i].left);
      bounds.right=std::max(bounds.right,current[i].right);
      // Restore cached details wherever the animated layer drew over them.
      const auto &dirty=current[i];
      for(const auto &region : foreground) {
        int left=std::max(dirty.left,region.x);
        int right=std::min(dirty.right,region.x+region.w-1);
        if(left>right) continue;
        int bottom=std::min((i+1)*rows,region.y+region.h);
        for(int y=std::max(i*rows,region.y);y<bottom;y++) {
          int pos=y*width+left;
          memcpy(frame+pos,base+pos,2*(right-left+1));
        }
      }
      last[i]=current[i];
      current[i]={};
      if(bounds.right<bounds.left) continue;
      int w=bounds.right-bounds.left+1;
      for(int row=0;row<rows;row++)
        memcpy(packed+row*w,frame+(i*rows+row)*width+bounds.left,w*2);
      panel.draw_pixels_at(bounds.left,i*rows,w,rows,(uint8_t*)packed,
                           COLOR_ORDER_RGB,COLOR_BITNESS_565,true,0,0,0);
    }
  }
};
