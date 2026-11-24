#pragma once
#include "session.h"
#include <map>
#include <set>
#include <limits>

namespace cordial {
// Bounded JSON reader for the platform's login notification. No diagnostics
// include its input. Unknown fields are validated and skipped, including objects.
class SessionJson {
 const std::string& s; size_t p=0;
 void ws(){while(p<s.size()&&(s[p]==' '||s[p]=='\n'||s[p]=='\r'||s[p]=='\t'))++p;}
 bool take(char c){ws();if(p==s.size()||s[p]!=c)return false;++p;return true;}
 bool hex(unsigned& v){v=0;for(int i=0;i<4;++i){if(p==s.size())return false;char c=s[p++];unsigned x=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:16;if(x==16)return false;v=(v<<4)|x;}return true;}
 static void utf8(std::string& out,unsigned c){
  if(c<128)out+=char(c);
  else if(c<2048){out+=char(0xc0|(c>>6));out+=char(0x80|(c&63));}
  else if(c<65536){out+=char(0xe0|(c>>12));out+=char(0x80|((c>>6)&63));out+=char(0x80|(c&63));}
  else{out+=char(0xf0|(c>>18));out+=char(0x80|((c>>12)&63));out+=char(0x80|((c>>6)&63));out+=char(0x80|(c&63));}
 }
 bool string(std::string& out){
  out.clear();if(!take('"'))return false;
  while(p<s.size()){
   unsigned char c=s[p++];if(c=='"')return true;if(c<32)return false;
   if(c!='\\'){out+=char(c);continue;}
   if(p==s.size())return false;c=s[p++];
   switch(c){
    case '"':case '\\':case '/':out+=char(c);break;
    case 'b':out+='\b';break;case 'f':out+='\f';break;case 'n':out+='\n';break;case 'r':out+='\r';break;case 't':out+='\t';break;
    case 'u':{unsigned u;if(!hex(u))return false;
     if(u>=0xd800&&u<=0xdbff){if(p+2>s.size()||s[p++]!='\\'||s[p++]!='u')return false;unsigned lo;if(!hex(lo)||lo<0xdc00||lo>0xdfff)return false;u=0x10000+((u-0xd800)<<10)+(lo-0xdc00);}
     else if(u>=0xdc00&&u<=0xdfff)return false;
     utf8(out,u);break;}
    default:return false;
   }
  }return false;
 }
 struct Value {char type=0;std::string text;};
 bool value(Value& out,unsigned depth){
  if(depth>16)return false;ws();if(p==s.size())return false;out.type=s[p];
  if(s[p]=='"')return string(out.text);
  if(s[p]=='{'||s[p]=='['){char close=s[p++]=='{'?'}':']';if(take(close))return true;
   do{if(close=='}'){std::string key;if(!string(key)||!take(':'))return false;}Value ignored;if(!value(ignored,depth+1))return false;if(take(close))return true;}while(take(','));return false;}
  for(const char* literal:{"true","false","null"})if(s.compare(p,std::char_traits<char>::length(literal),literal)==0){out.text=literal;p+=out.text.size();return true;}
  size_t begin=p;if(s[p]=='-')++p;if(p==s.size())return false;
  if(s[p]=='0')++p;else{if(s[p]<'1'||s[p]>'9')return false;while(p<s.size()&&s[p]>='0'&&s[p]<='9')++p;}
  if(p<s.size()&&s[p]=='.'){++p;size_t b=p;while(p<s.size()&&s[p]>='0'&&s[p]<='9')++p;if(b==p)return false;}
  if(p<s.size()&&(s[p]=='e'||s[p]=='E')){++p;if(p<s.size()&&(s[p]=='+'||s[p]=='-'))++p;size_t b=p;while(p<s.size()&&s[p]>='0'&&s[p]<='9')++p;if(b==p)return false;}
  out.text=s.substr(begin,p-begin);return true;
 }
public:
 explicit SessionJson(const std::string& input):s(input){}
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
