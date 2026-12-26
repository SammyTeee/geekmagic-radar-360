#pragma once
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "cJSON.h"
#include <mutex>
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

inline std::string field(cJSON *item, const char *key) {
  const char *value=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(item,key));
  std::string text;
  if(value) for(;*value && text.size()<10;value++)
    if((*value>='A' && *value<='Z') || (*value>='0' && *value<='9')) text+=*value;
  return text;
}
inline double number(cJSON *item,const char *key) {
  return cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(item,key));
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
    if(!std::isfinite(dist) || dist>27.8 || number(item,"seen_pos")>45) continue;
    if(cJSON_IsString(cJSON_GetObjectItemCaseSensitive(item,"alt_baro"))) continue;
    auto call=field(item,"flight");
    if(call.empty()) call=field(item,"r");
    if(call.empty()) call=field(item,"hex");
    if(call.empty()) call="UNKNOWN";
    auto kind=field(item,"t");
    if(field(item,"category")=="A7") kind="HELI "+kind;
    double alt=number(item,"alt_baro"), speed=number(item,"gs");
    char row[128], feet[24]="--", knots[24]="--";
    if(std::isfinite(alt)) snprintf(feet,sizeof feet,"%.0f",alt);
    if(std::isfinite(speed)) snprintf(knots,sizeof knots,"%.0f",speed);
    snprintf(row,sizeof row,"%ld,%ld,%s,%s|%.1f km   %s ft   %s kt",
             lround(dx*106.2),lround(dy*106.2),call.c_str(),kind.c_str(),dist,feet,knots);
    planes.emplace_back(dist,row);
  }
  cJSON_Delete(root);
  std::sort(planes.begin(),planes.end());
  for(size_t i=0;i<planes.size() && i<12;i++) {
    if(i) data+=';';
    data+=planes[i].second;
  }
  return true;
}
inline esp_err_t receive(esp_http_client_event_t *event) {
  if(event->event_id==HTTP_EVENT_ON_DATA) {
    auto &body=*static_cast<std::string*>(event->user_data);
    if(body.size()+event->data_len>65536) return ESP_FAIL;
    body.append(static_cast<char*>(event->data),event->data_len);
  }
  return ESP_OK;
}
inline void run(void *) {
  for(;;) {
    std::string body, data;
    esp_http_client_config_t config{};
    config.url=endpoint.c_str();
    config.crt_bundle_attach=esp_crt_bundle_attach;
    config.timeout_ms=8000;
    config.user_agent="SamRadar360/1.0";
    config.event_handler=receive;
    config.user_data=&body;
    auto client=esp_http_client_init(&config);
    int status=-1;
    if(client) {
      if(esp_http_client_perform(client)==ESP_OK) status=esp_http_client_get_status_code(client);
      esp_http_client_cleanup(client);
    }
    if(status==200 && !decode(body,data)) status=-2;
    {
      std::lock_guard<std::mutex> guard(lock);
      result={std::move(data),status,true};
    }
    vTaskDelay(pdMS_TO_TICKS(status==200?10000:60000));
  }
}
}
