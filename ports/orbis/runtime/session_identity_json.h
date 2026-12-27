#pragma once
#include "session.h"
#include "json_reader.h"
#include <map>
#include <set>
#include <limits>

namespace cordial {
class SessionJson : private JsonReader {
public:
 explicit SessionJson(const std::string& input):JsonReader(input){}
 bool parse(SessionIdentity& result){
  if(s.size()>16384||!take('{'))return false;
  std::map<std::string,Value> fields;
  if(!take('}')){for(;;){std::string key;Value v;if(!string(key)||fields.count(key)||!take(':')||!value(v,0))return false;fields.emplace(key,std::move(v));if(take('}'))break;if(!take(','))return false;}}
  ws();if(p!=s.size())return false;
  auto integer=[&](const char* key,uint64_t max,uint64_t& n){auto it=fields.find(key);if(it==fields.end())return false;auto& v=it->second;if(v.type<'0'||v.type>'9'||v.text.empty())return false;n=0;for(char c:v.text){if(c<'0'||c>'9'||n>(max-(c-'0'))/10)return false;n=n*10+c-'0';}return true;};
  SessionIdentity id;uint64_t uid,member;
  if(!integer("userId",INT64_MAX,uid)||!uid||!integer("membershipType",INT32_MAX,member))return false;
  id.id=uid;id.membership=member;
  auto boolean=[&](const char* key,bool optional,bool& dest){auto it=fields.find(key);if(it==fields.end())return optional;auto& v=it->second;if(v.type!='t'&&v.type!='f')return false;dest=v.text=="true";return true;};
  if(!boolean("isUnder13",false,id.under13)||!boolean("hasRobloxSubscription",true,id.subscription))return false;
  const char* keys[]={"username","displayName","countryCode"};std::string* dest[]={&id.username,&id.display,&id.country};
  for(unsigned i=0;i<3;++i){auto it=fields.find(keys[i]);if(it==fields.end())continue;auto& v=it->second;if(v.type!='"'||v.text.size()>4096||v.text.find('\0')!=std::string::npos)return false;*dest[i]=v.text;}
  if(id.username.empty())return false;result=std::move(id);return true;
 }
};
}
