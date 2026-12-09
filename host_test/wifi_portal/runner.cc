bool captive_alias(const std::string& route) {
 for (const std::string pattern : captive) {
  if (pattern.back() == '*') {
   if (route.compare(0, pattern.size() - 1, pattern, 0, pattern.size() - 1) == 0) return true;
  } else if (route == pattern) {
   return true;
  }
 }
 return false;
}

int main(){
 std::string line;
 while(std::getline(std::cin,line)){
  cJSON* in=cJSON_Parse(line.c_str());if(!in)return 2;
  auto str=[&](const char*k){auto*v=cJSON_GetObjectItemCaseSensitive(in,k);return cJSON_IsString(v)?std::string(v->valuestring):std::string();};
  const auto uri=str("uri"),body=str("body");httpd_req_t req{uri.c_str(),body.size(),body};
  req.headers["Origin"]=str("origin");req.headers["Referer"]=str("referer");
  const auto route=uri.substr(0,uri.find('?'));
  if(route=="/__reset"){
   db.clear();pending.clear();s_settings={};s_connected=false;s_submission_saved=false;s_portal_accepts_submission=true;s_portal_cancelled=false;handoff=false;s_events=0;fail_commit=false;s_scan_records.clear();s_portal_notice=PortalNotice::Waiting;
   for(const char*name:{"Test Wi-Fi","Open Wi-Fi","<img src=x onerror=alert(1)>"}){wifi_ap_record_t ap;strcpy(reinterpret_cast<char*>(ap.ssid),name);ap.authmode=!strcmp(name,"Open Wi-Fi")?0:3;s_scan_records.push_back(ap);}
   wifi_settings::Load(s_settings);send_json(&req,"{}");
  }else if(route=="/__state"){
   cJSON*out=cJSON_CreateObject();cJSON_AddNumberToObject(out,"count",s_settings.networks.size());cJSON_AddBoolToObject(out,"handoff",handoff);cJSON_AddBoolToObject(out,"exited",s_events&PROVISIONED_BIT);cJSON_AddNumberToObject(out,"tx_power",tx_power);cJSON_AddNumberToObject(out,"power_save",power_save);portal_json(&req,out);
  }else if(route=="/__fail_commit"){fail_commit=body=="true";send_json(&req,"{}");}
  else if(route=="/__clear_scan"){s_scan_records.clear();send_json(&req,"{}");}
  else if(route=="/__captive_language"){i18n_set_lang(body.c_str());send_json(&req,"{}");}
  else if(route=="/__exit_before_commit"){s_portal_accepts_submission=false;send_json(&req,"{}");}
  else if(route=="/__seed_old_wifi"){db["ssid"]="Old network";db["pass"]="fixture";send_json(&req,"{}");}
  else if(route=="/__reload"){s_settings={};send_json(&req,wifi_settings::Load(s_settings)?"{}":"{\"error\":true}");}
  else if(route=="/scan")portal_scan(&req);
  else if(route=="/submit")portal_submit(&req);
  else if(route=="/saved/list")portal_saved_list(&req);
  else if(route=="/saved/delete")portal_saved_delete(&req);
  else if(route=="/saved/set_default")portal_saved_default(&req);
  else if(route=="/advanced/config")portal_advanced_config(&req);
  else if(route=="/advanced/submit")portal_advanced_submit(&req);
  else if(route=="/exit")portal_exit(&req);
  else if(captive_alias(route))portal_captive(&req);
  else{req.status=404;req.output="not found";}
  cJSON*out=cJSON_CreateObject();cJSON_AddNumberToObject(out,"status",req.status);cJSON_AddStringToObject(out,"body",req.output.c_str());cJSON*headers=cJSON_AddObjectToObject(out,"headers");for(auto &[k,v]:req.response_headers)cJSON_AddStringToObject(headers,k.c_str(),v.c_str());
  char*reply=cJSON_PrintUnformatted(out);std::cout<<reply<<std::endl;cJSON_free(reply);cJSON_Delete(out);cJSON_Delete(in);
 }
}
