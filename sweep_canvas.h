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
  struct LabelBounds { int left, top, right, bottom; };
  std::vector<LabelBounds> cached_labels, frame_labels;

  static bool overlaps(const LabelBounds &a,const LabelBounds &b) {
    return a.left<=b.right && b.left<=a.right && a.top<=b.bottom && b.top<=a.bottom;
  }

 public:
  void reserve_marker(int x,int y) {
    frame_labels.push_back({x-9,y-9,x+9,y+9});
  }

  template<typename Font>
  bool reserve_label(int x,int y,Font *font,esphome::display::TextAlign align,const char *text) {
    int left,top,w,h;
    get_text_bounds(x,y,text,font,align,&left,&top,&w,&h);
    LabelBounds box{left-4,top-2,left+w+4,top+h+2};
    int edge_x=std::max(abs(box.left-180),abs(box.right-180));
    int edge_y=std::max(abs(box.top-180),abs(box.bottom-180));
    if(edge_x*edge_x+edge_y*edge_y>172*172) return false;
    auto &labels=caching ? cached_labels : frame_labels;
    for(const auto &used : labels)
      if(overlaps(box,used)) return false;
    for(const auto &region : foreground)
      if(overlaps(box,{region.x,region.y,region.x+region.w-1,region.y+region.h-1})) return false;
    labels.push_back(box);
    return true;
  }

  template<typename Font>
  bool draw_label(int x,int y,Font *font,esphome::Color color,
                  esphome::display::TextAlign align,const char *text) {
    if(!reserve_label(x,y,font,align,text)) return false;
    print(x,y,font,color,align,text);
    return true;
  }

  template<typename Font>
  void draw_callsign(int x,int y,Font *font,esphome::Color color,const char *text) {
    using esphome::display::TextAlign;
    const int side=x>228 ? -1 : 1;
    const auto preferred=side>0 ? TextAlign::CENTER_LEFT : TextAlign::CENTER_RIGHT;
    const auto opposite=side>0 ? TextAlign::CENTER_RIGHT : TextAlign::CENTER_LEFT;
    if(draw_label(x+13*side,y,font,color,preferred,text)) return;
    if(draw_label(x-13*side,y,font,color,opposite,text)) return;
    if(draw_label(x,y-12,font,color,TextAlign::BOTTOM_CENTER,text)) return;
    if(draw_label(x,y+12,font,color,TextAlign::TOP_CENTER,text)) return;
    for(int offset : {-16,16}) {
      if(draw_label(x+13*side,y+offset,font,color,preferred,text)) return;
      if(draw_label(x-13*side,y+offset,font,color,opposite,text)) return;
    }
  }

  enum class AircraftClass { normal, police, military, special };

  struct AircraftMarker {
    int x,y,track,speed;
    bool helicopter,selected;
    AircraftClass kind;
    std::string call,identity;
  };

  struct MapPalette {
    bool day;
    esphome::Color background, ink, aircraft, airport, grid, place, sweep;

    esphome::Color map_pixel(int detail) const {
      if(day) return esphome::Color(236-detail/3,243-detail/4,240-detail/5);
      return esphome::Color(6+detail/3,18+detail/2,25+detail/2);
    }
  };

  static const MapPalette &map_palette(size_t mode,esphome::sun::Sun *sun) {
    static const MapPalette day{true,{236,243,240},{0,0,0},{0,105,100},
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
                     AircraftClass kind, bool day, int size=1, bool mirror=false) {
    switch(kind) {
      case AircraftClass::police:
        color=day ? esphome::Color(0,64,150) : esphome::Color(95,180,255);
        circle(x,y,9*size,color);
        break;
      case AircraftClass::military:
        color=day ? esphome::Color(108,35,145) : esphome::Color(225,150,255);
        line(x,y-11*size,x+11*size,y,color);
        line(x+11*size,y,x,y+11*size,color);
        line(x,y+11*size,x-11*size,y,color);
        line(x-11*size,y,x,y-11*size,color);
        break;
      case AircraftClass::special:
        color=day ? esphome::Color(119,88,0) : esphome::Color(255,225,95);
        rectangle(x-9*size,y-9*size,18*size+1,18*size+1,color);
        break;
      case AircraftClass::normal:
        break;
    }
    if (helicopter) {
      // Side profile with a main rotor, tail boom, and skid.
      int side=mirror ? -size : size;
      filled_rectangle(x+(mirror ? -6 : -5)*size,y-5*size,11*size+1,size,color);
      filled_rectangle(x+(mirror ? -2 : 1)*size,y-4*size,size,2*size+1,color);
      filled_circle(x+2*side,y,3*size,color);
      line(x-6*side,y-2*size,x,y,color);
      line(x-6*side,y-4*size,x-6*side,y-size,color);
      line(x,y+3*size,x,y+4*size,color);
      filled_rectangle(x+(mirror ? -5 : -2)*size,y+4*size,7*size+1,size,color);
    } else {
      // Top view with swept wings and a short tailplane.
      float radians=(track<0 ? 0 : track)*0.01745329252f;
      float c=cosf(radians), s=sinf(radians);
      auto px=[&](int dx,int dy) { return x+lroundf(size*(dx*c-dy*s)); };
      auto py=[&](int dx,int dy) { return y+lroundf(size*(dx*s+dy*c)); };
      auto triangle=[&](int ax,int ay,int bx,int by,int cx,int cy) {
        filled_triangle(px(ax,ay),py(ax,ay),px(bx,by),py(bx,by),px(cx,cy),py(cx,cy),color);
      };
      triangle(0,-7,-1,5,1,5);
      triangle(0,-3,-7,2,7,2);
      triangle(0,3,-3,6,3,6);
    }
  }
 private:
  // The last reported aircraft inside the displayed radius.
  std::vector<std::string> visible_aircraft;
  uint32_t observed_stamp=0, flyby_start=0;
  int observed_zoom=-1;
  size_t observed_mode=0;
  bool have_alerted=false, flyby_active=false;
  AircraftMarker flyby_aircraft{};

 public:
  void reset_flyby() {
    observed_zoom=-1;
    flyby_active=false;
  }

  void update_flyby(const std::vector<AircraftMarker> &markers,float scale,int zoom,
                    uint32_t stamp,size_t mode,bool tracking,bool has_selection,uint32_t now) {
    if(!tracking || mode==0) {
      reset_flyby();
      return;
    }
    bool baseline=zoom!=observed_zoom || mode!=observed_mode;
    if(baseline || has_selection) flyby_active=false;
    if(!baseline && stamp==observed_stamp) return;
    observed_zoom=zoom;
    observed_mode=mode;
    observed_stamp=stamp;

    bool may_alert=!baseline && !has_selection && (!have_alerted || now-flyby_start>=30000);
    std::vector<std::string> current_aircraft;
    current_aircraft.reserve(markers.size());
    for(const auto &plane : markers) {
      if(hypotf(plane.x,plane.y)*scale>177) continue;
      current_aircraft.push_back(plane.identity);
      if(!may_alert || (mode==2 && plane.kind==AircraftClass::normal) ||
         std::find(visible_aircraft.begin(),visible_aircraft.end(),plane.identity)!=visible_aircraft.end())
        continue;
      flyby_aircraft=plane;
      flyby_start=now;
      flyby_active=have_alerted=true;
      may_alert=false;
    }
    visible_aircraft=std::move(current_aircraft);
  }

  template<typename Font>
  void draw_flyby(Font *font,const MapPalette &palette,uint32_t now) {
    if(!flyby_active) return;
    constexpr uint32_t duration=1200;
    uint32_t elapsed=now-flyby_start;
    if(elapsed>=duration) {
      flyby_active=false;
      return;
    }
    float progress=float(elapsed)/duration;
    bool west=flyby_aircraft.track>180;
    int x=74+lroundf(212*(west ? 1-progress : progress));
    int y=86-lroundf(22*sinf(progress*3.14159265f));
    int fade=std::min<int>(elapsed,duration-elapsed);
    opacity=std::min(256,fade*256/160);
    draw_aircraft(x,y,flyby_aircraft.helicopter,west ? 270 : 90,palette.aircraft,
                  flyby_aircraft.kind,palette.day,3,west);
    using esphome::display::TextAlign;
    int label_y=y+31, left,top,w,h;
    get_text_bounds(x,label_y,flyby_aircraft.call.c_str(),font,TextAlign::CENTER,&left,&top,&w,&h);
    if(reserve_label(x,label_y,font,TextAlign::CENTER,flyby_aircraft.call.c_str())) {
      filled_rectangle(left-4,top-1,w+8,h+2,palette.background);
      print(x,label_y,font,palette.ink,TextAlign::CENTER,flyby_aircraft.call.c_str());
    }
    opacity=256;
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
    cached_labels.clear();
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
    frame_labels=cached_labels;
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
