#pragma once
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esphome/core/time.h"
#include <strings.h>
#include <string_view>
#include "cJSON.h"
#include <mutex>
#include <atomic>
#include "esp32s3/rom/tjpgd.h"
#include <algorithm>
#include <cmath>

namespace flights {
struct Result {
  std::string data;
  int status=0;
  bool pending=false;
};
inline Result result;
inline std::mutex lock;
inline std::string endpoint;
inline double latitude, longitude;
inline std::atomic<int> radius_km{25};

inline std::string field(cJSON *item, const char *key) {
  const char *value=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(item,key));
  std::string text;
  if(value) for(;*value && text.size()<10;value++)
    if((*value>='A' && *value<='Z') || (*value>='0' && *value<='9')) text+=*value;
  return text;
}
inline std::string photo_hex(const char *value) {
  if (!value) return {};
  std::string hex(value);
  if (hex.size()!=6 || hex.find_first_not_of("0123456789abcdefABCDEF")!=std::string::npos) return {};
  return hex;
}
inline double number(cJSON *item,const char *key) {
  return cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(item,key));
}
inline bool is_helicopter(std::string_view type) {
  // Rotorcraft designators from the type classifications in Mictronics/readsb-protobuf.
  static constexpr std::string_view codes[]={
    "A109", "A119", "A129", "A139", "A149", "A169", "A189", "A2RT", "A600", "AC31",
    "AC33", "ALH", "ALO2", "ALO3", "ANST", "AS32", "AS3B", "AS50", "AS55", "AS65",
    "B06", "B06T", "B105", "B150", "B212", "B214", "B222", "B230", "B305", "B407",
    "B412", "B427", "B429", "B430", "B47G", "B47J", "B47T", "B505", "B525", "BABY",
    "BK17", "BRB2", "BSTP", "CH12", "CH14", "CH7", "CHIF", "COMU", "DJIN", "DRAG",
    "DYH2", "DYH3", "EC20", "EC25", "EC30", "EC35", "EC45", "EC55", "EC75", "EGL3",
    "EH10", "ELTO", "EN28", "EN48", "ES11", "EXEC", "EXEJ", "EXPL", "FH11", "FREL",
    "G2CA", "GAZL", "H12T", "H135", "H145", "H160", "H2", "H21", "H269", "H43A",
    "H43B", "H46", "H47", "H500", "H53", "H53S", "H60", "H64", "HSMT", "HUCO",
    "HX2", "IS2", "JAG2", "K126", "K209", "K226", "KA25", "KA26", "KA27", "KA50",
    "KA52", "KA62", "KH4", "KMAX", "LAMA", "LCH", "LR2T", "LYNX", "M74", "MD52",
    "MD60", "MH20", "MI10", "MI14", "MI2", "MI24", "MI26", "MI28", "MI34", "MI38",
    "MI4", "MI6", "MI8", "NA40", "NH90", "OH1", "PHIL", "PSW4", "PUMA", "R22",
    "R4", "R44", "R66", "RMOU", "RP1", "RVAL", "S274", "S278", "S285", "S330",
    "S360", "S434", "S51", "S52", "S55P", "S55T", "S58P", "S58T", "S61", "S61R",
    "S62", "S64", "S65C", "S76", "S92", "S97", "SB1", "SCOR", "SCOU", "SH09",
    "SH4", "SUCO", "SURN", "SYCA", "TIGR", "UH1", "UH12", "UH1Y", "UHEL", "ULTS",
    "V500", "W3", "WASP", "WESX", "WG30", "WZ10", "X2", "X3", "X49", "YNHL",
    "ZA6", "ZEFR",
  };
  return std::binary_search(std::begin(codes),std::end(codes),type);
}

inline bool decode(const std::string &body,std::string &data) {
  cJSON *root=cJSON_Parse(body.c_str());
  auto list=cJSON_GetObjectItemCaseSensitive(root,"ac");
  if(!cJSON_IsArray(list)) { cJSON_Delete(root); return false; }
  std::vector<std::pair<double,std::string>> planes;
  cJSON *item;
  cJSON_ArrayForEach(item,list) {
    double dx=(number(item,"lon")-longitude)*111.12*cos(latitude*0.01745329252);
    double dy=(latitude-number(item,"lat"))*111.12;
    double dist=hypot(dx,dy);
    if(!std::isfinite(dist) || dist>radius_km.load() || number(item,"seen_pos")>45) continue;
    if(cJSON_IsString(cJSON_GetObjectItemCaseSensitive(item,"alt_baro"))) continue;
    auto call=field(item,"flight");
    if(call.empty()) call=field(item,"r");
    if(call.empty()) call=field(item,"hex");
    if(call.empty()) call="UNKNOWN";
    auto kind=field(item,"t");
    if(field(item,"category")=="A7" || is_helicopter(kind)) kind="HELI "+kind;
    auto flags=cJSON_GetObjectItemCaseSensitive(item,"dbFlags");
    int db_flags=cJSON_IsNumber(flags) ? flags->valueint : 0;
    if(call.rfind("UKP",0)==0 && call.size()>3 && call[3]>='0' && call[3]<='9')
      kind="P:"+kind;
    else if(db_flags&1)
      kind="M:"+kind;
    else if(db_flags&2)
      kind="S:"+kind;
    double alt=number(item,"alt_baro"), speed=number(item,"gs");
    char row[128], feet[24]="--", knots[24]="--";
    if(std::isfinite(alt)) snprintf(feet,sizeof feet,"%.0f",alt);
    if(std::isfinite(speed) && speed>=0) snprintf(knots,sizeof knots,"%.0f",speed);
    double track=number(item,"track");
    int degrees=std::isfinite(track) && track>=0 && track<=360 ? lround(track)%360 : -1;
    int motion_speed=std::isfinite(speed) && speed>=0 && speed<=1500 ? lround(speed) : 0;
    snprintf(row,sizeof row,"%ld,%ld,%s,@%d,%d,%s|%.1f km   %s ft   %s kt",
             lround(dx*106.2),lround(dy*106.2),call.c_str(),degrees,motion_speed,kind.c_str(),dist,feet,knots);
    auto hex=photo_hex(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(item,"hex")));
    planes.emplace_back(dist,std::string(row)+"|"+hex);
  }
  cJSON_Delete(root);
  std::sort(planes.begin(),planes.end());
  for(size_t i=0;i<planes.size() && i<12;i++) {
    if(i) data+=';';
    data+=planes[i].second;
  }
  return true;
}
struct PollHeaders {
  std::string retry_after, date;

  static time_t parse_date(const char *text) {
    std::tm parsed{};
    const char *end=strptime(text,"%a, %d %b %Y %H:%M:%S GMT",&parsed);
    if(!end || *end || parsed.tm_year<70) return 0;
    auto utc=esphome::ESPTime::from_c_tm(&parsed,0);
    utc.recalc_timestamp_utc(false);
    return utc.timestamp;
  }

  uint64_t retry_delay_ms() const {
    const char *value=retry_after.c_str();
    if(*value>='0' && *value<='9') {
      char *end;
      unsigned long seconds=strtoul(value,&end,10);
      if(!*end) return uint64_t(seconds)*1000;
    }
    time_t then=parse_date(value);
    time_t now=parse_date(date.c_str());
    if(!now) {
      now=std::time(nullptr);
      // Ignore an unset local clock until SNTP has synchronized.
      if(now<1577836800) return 0;
    }
    return then>now ? uint64_t(then-now)*1000 : 0;
  }
};

struct HttpRequest {
  std::string &body;
  PollHeaders *headers;
};

inline esp_err_t receive(esp_http_client_event_t *event) {
  auto &request=*static_cast<HttpRequest*>(event->user_data);
  if(event->event_id==HTTP_EVENT_ON_DATA) {
    if(request.body.size()+event->data_len>65536) return ESP_FAIL;
    request.body.append(static_cast<char*>(event->data),event->data_len);
  } else if(event->event_id==HTTP_EVENT_ON_HEADER && request.headers &&
            event->header_key && event->header_value) {
    if(strcasecmp(event->header_key,"Retry-After")==0)
      request.headers->retry_after=event->header_value;
    else if(strcasecmp(event->header_key,"Date")==0)
      request.headers->date=event->header_value;
  }
  return ESP_OK;
}

inline int get(const std::string &url,std::string &body,PollHeaders *headers=nullptr) {
  HttpRequest request{body,headers};
  esp_http_client_config_t config{};
  config.url=url.c_str();
  config.crt_bundle_attach=esp_crt_bundle_attach;
  config.timeout_ms=5000;
  config.user_agent="RD03FlightRadar/1.0";
  config.event_handler=receive;
  config.user_data=&request;
  config.disable_auto_redirect=true;
  auto client=esp_http_client_init(&config);
  if(!client) return -1;
  int status=-1;
  if(esp_http_client_perform(client)==ESP_OK) status=esp_http_client_get_status_code(client);
  esp_http_client_cleanup(client);
  return status;
}

struct Photo {
  std::string hex,credit;
  int width=0,height=0;
  std::vector<uint8_t> rgb;
};
inline Photo photo;
inline std::string wanted, loading_hex, selected_call, route_call, photo_status;
struct Route { std::string from, to; };
inline Route route;
inline Route lookup_route(const std::string &call) {
  std::string body;
  if(get("https://api.adsbdb.com/v0/callsign/"+call,body)!=200) return {};
  auto root=cJSON_Parse(body.c_str());
  auto info=cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(root,"response"),"flightroute");
  auto airport=[&](const char *key) {
    auto item=cJSON_GetObjectItemCaseSensitive(info,key);
    const char *name=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(item,"name"));
    return name ? std::string(name) : std::string{};
  };
  auto from=airport("origin"), to=airport("destination");
  cJSON_Delete(root);
  return {std::move(from),std::move(to)};
}
inline std::atomic<unsigned> generation{0};
struct Reader {
  const std::string &bytes;
  Photo &image;
  size_t pos=0;
};
inline UINT read_jpeg(JDEC *decoder,BYTE *out,UINT size) {
  auto &r=*static_cast<Reader*>(decoder->device);
  size=std::min<size_t>(size,r.bytes.size()-r.pos);
  if(out) memcpy(out,r.bytes.data()+r.pos,size);
  r.pos+=size;
  return size;
}
inline UINT draw_block(JDEC *decoder,void *src,JRECT *rect) {
  auto &img=static_cast<Reader*>(decoder->device)->image;
  if(rect->right>=img.width || rect->bottom>=img.height || rect->right<rect->left) return 0;
  size_t length=3*(rect->right-rect->left+1);
  auto *pixels=static_cast<uint8_t*>(src);
  for(int y=rect->top;y<=rect->bottom;y++) {
    memcpy(img.rgb.data()+3*(y*img.width+rect->left),pixels,length);
    pixels+=length;
  }
  return 1;
}
inline bool fetch_photo(Photo &img) {
  std::string json,jpeg,url;
  if(get("https://airport-data.com/api/ac_thumb.json?m="+img.hex+"&n=1",json)!=200) return false;
  auto root=cJSON_Parse(json.c_str());
  auto first=cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(root,"data"),0);
  auto src=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(first,"image"));
  auto author=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(first,"photographer"));
  if(src) url=src;
  if(author) img.credit=author;
  cJSON_Delete(root);
  if(url.rfind("https://airport-data.com/images/aircraft/thumbnails/",0)!=0) return false;
  {
    std::lock_guard<std::mutex> guard(lock);
    if(wanted!=img.hex) return false;
    loading_hex=img.hex;
    ++generation;
  }
  if(get(url,jpeg)!=200) return false;
  Reader reader{jpeg,img};
  std::vector<uint8_t> work(5000);
  JDEC decoder{};
  if(jd_prepare(&decoder,read_jpeg,work.data(),work.size(),&reader)!=JDR_OK) return false;
  if(!decoder.width || !decoder.height || decoder.width>200 || decoder.height>130) return false;
  img.width=decoder.width;
  img.height=decoder.height;
  img.rgb.resize(img.width*img.height*3);
  return jd_decomp(&decoder,draw_block,0)==JDR_OK;
}
// Keep feed text on one line and avoid missing-glyph warnings on the device.
template<typename Font>
std::string display_text(const std::string &text,Font *font) {
  std::string clean;
  for(size_t i=0;i<text.size() && i<512;) {
    uint32_t first=static_cast<uint8_t>(text[i]);
    size_t count=1;
    uint32_t codepoint=first;
    if(first>=0xc2 && first<=0xf4) {
      count=first<0xe0 ? 2 : first<0xf0 ? 3 : 4;
      codepoint=first & (0x7f >> count);
    }
    bool valid=first<0x80 || (count>1 && i+count<=text.size());
    for(size_t j=1;valid && j<count;j++) {
      auto byte=static_cast<uint8_t>(text[i+j]);
      valid=(byte&0xc0)==0x80;
      codepoint=(codepoint<<6)|(byte&0x3f);
    }
    if(count>1 && (codepoint<(count==2 ? 0x80u : count==3 ? 0x800u : 0x10000u) ||
                   codepoint>0x10ffff || (codepoint>=0xd800 && codepoint<=0xdfff)))
      valid=false;
    if(valid && (codepoint<=0x20 || codepoint==0x7f || codepoint==0xa0)) {
      if(!clean.empty() && clean.back()!=' ') clean+=' ';
    } else if(valid && font->find_glyph(codepoint)) {
      clean.append(text,i,count);
    } else {
      clean+='?';
    }
    i+=valid ? count : 1;
  }
  if(!clean.empty() && clean.back()==' ') clean.pop_back();
  return clean;
}

template<typename Canvas,typename Font>
void detail_line(Canvas &canvas,int y,int max_width,Font *font,esphome::Color color,
                 const std::string &text) {
  using esphome::display::TextAlign;
  auto line=display_text(text,font);
  auto width=[&](const std::string &value) {
    int left,top,w,h;
    canvas.get_text_bounds(180,y,value.c_str(),font,TextAlign::CENTER,&left,&top,&w,&h);
    return w;
  };
  if(width(line)>max_width) {
    do {
      size_t end=line.size()-1;
      while(end && (static_cast<uint8_t>(line[end])&0xc0)==0x80) --end;
      line.resize(end);
    } while(!line.empty() && width(line+"...")>max_width);
    line+="...";
  }
  canvas.print(180,y,font,color,TextAlign::CENTER,line.c_str());
}

enum class PhotoState { pending, absent, visible };
template<typename Canvas,typename Font>
PhotoState show_photo(Canvas &canvas,const std::string &hex, const std::string &call, Font *font) {
  std::lock_guard<std::mutex> guard(lock);
  wanted=hex;
  selected_call=call;
  bool has_route=!call.empty() && route_call==call && (!route.from.empty() || !route.to.empty());
  if(has_route) {
    canvas.filled_rectangle(42,201,276,41,esphome::Color(6,16,23));
    canvas.protect_cached_region(42,201,276,41);
    detail_line(canvas,211,260,font,esphome::Color(100,240,215),
                "From "+(route.from.empty()?std::string("Unknown"):route.from));
    detail_line(canvas,231,260,font,esphome::Color(100,240,215),
                "To "+(route.to.empty()?std::string("Unknown"):route.to));
  }
  if(!call.empty()) photo_status=call+" / "+(hex.empty()?"No ID":photo.hex!=hex?"Checking":photo.rgb.empty()?"No image":"Drawn")+(has_route?" / "+route.from+" to "+route.to:"");
  if(!hex.empty() && loading_hex==hex) {
    canvas.filled_rectangle(107,118,146,24,esphome::Color(6,16,23));
    canvas.protect_cached_region(107,118,146,24);
    canvas.print(180,130,font,esphome::Color(230,245,255),esphome::display::TextAlign::CENTER,"Loading photo...");
    return PhotoState::pending;
  }
  if(hex.size()!=6) return PhotoState::absent;
  if(photo.hex!=hex) return PhotoState::pending;
  if(photo.rgb.empty()) return PhotoState::absent;
  int left=180-photo.width/2, top=172-photo.height;
  canvas.rectangle(left-1,top-1,photo.width+2,photo.height+2,esphome::Color(0,0,0));
  const uint8_t *pixel=photo.rgb.data();
  for(int y=0;y<photo.height;y++) {
    for(int x=0;x<photo.width;x++,pixel+=3)
      canvas.draw_pixel_at(left+x,top+y,esphome::Color(pixel[0],pixel[1],pixel[2]));
  }
  canvas.protect_cached_region(left-1,top-1,photo.width+2,photo.height+2);
  canvas.filled_rectangle(42,176,276,23,esphome::Color(6,16,23));
  canvas.protect_cached_region(42,176,276,23);
  detail_line(canvas,187,260,font,esphome::Color(230,245,255),
              photo.credit.empty()?"Airport-Data":"Airport-Data / "+photo.credit);
  return PhotoState::visible;
}
inline void (*background)()=nullptr;
inline void run(void *) {
  uint64_t delay_ms=esp_random()%20001;
  uint32_t backoff_ms=60000;
  for(;;) {
    int64_t next_poll=esp_timer_get_time()+delay_ms*1000;
    while(esp_timer_get_time()<next_poll) {
      vTaskDelay(pdMS_TO_TICKS(250));
      if(background) background();
      Photo next;
      std::string call;
      {
        std::lock_guard<std::mutex> guard(lock);
        if(wanted.size()==6 && wanted!=photo.hex) next.hex=wanted;
        else if(!selected_call.empty() && selected_call!=route_call) call=selected_call;
        else continue;
      }
      if(!call.empty()) {
        auto match=lookup_route(call);
        std::lock_guard<std::mutex> guard(lock);
        route_call=call;
        route=std::move(match);
        ++generation;
        continue;
      }
      if(!fetch_photo(next)) next.rgb.clear();
      std::lock_guard<std::mutex> guard(lock);
      loading_hex.clear();
      if(!next.rgb.empty() || wanted==next.hex) photo=std::move(next);
      ++generation;
    }
    std::string body,data;
    auto url=endpoint.substr(0,endpoint.rfind('/')+1)+(radius_km.load()==50?"28":"14");
    PollHeaders headers;
    int status=get(url,body,&headers);
    if(status==200 && !decode(body,data)) status=-2;
    if(status==429) {
      delay_ms=std::max<uint64_t>(backoff_ms,headers.retry_delay_ms())+esp_random()%5001;
      backoff_ms=std::min<uint32_t>(backoff_ms*2,900000);
    } else if(status==200) {
      delay_ms=15000+esp_random()%5001;
      backoff_ms=60000;
    } else {
      delay_ms=60000+esp_random()%5001;
    }
    {
      std::lock_guard<std::mutex> guard(lock);
      result={std::move(data),status,true};
    }
  }
}
}
