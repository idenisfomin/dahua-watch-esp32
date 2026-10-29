#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <MD5Builder.h>
#include <time.h>
#include "telegram_ca.h"

// Dahua Guard C3: detect and optionally delete unexpected Dahua accounts.
 // Destructive action DISABLED by default. USB allowlist & explicit arming required.
 // userManager.deleteUser({name}) was previously verified on this recorder.
// Credentials stored in NVS are NOT encrypted; keep physical access restricted.
static Preferences store;
static String ssid, wifiPass, host, account, dahuaPass, tgToken, tgChat;
static uint16_t dahuaPort = 8088;
static uint32_t intervalMs = 30000;
static String sessionId;
static uint32_t rpcId = 0;
static uint32_t lastPollMs = 0;
static uint32_t lastCursorSavedMs = 0;
static bool wasOnline = false;
static uint64_t seen[128] = {};
static uint8_t seenPos = 0;
static String lastDeviceTime;
static String knownUsers;
static time_t incidentUntil = 0;
static String adminRecent[8];
static time_t adminRecentAt[8] = {};
static uint8_t recentPos = 0;
static String serialBuffer;
static String guardAllow = ",admin,";
static String guardPrevious;
static String guardPending;
static bool guardArmed = false;
static String guardFailedName;
static uint32_t guardLastFailedMs=0;

static bool validName(const String &name) {
  if (name.isEmpty() || name.length()>31) return false;
  for (unsigned i=0;i<name.length();i++) {
    char c=name[i];
    if (!((c>='0' && c<='9')||(c>='a'&&c<='z')||
          (c>='A'&&c<='Z')||c=='_'||c=='-'||c=='.')) return false;
  }
  return true;
}
static bool systemUser(const String &name) {
  return name.equalsIgnoreCase("admin") || name.equalsIgnoreCase("default") ||
         name.equalsIgnoreCase("888888") || name.equalsIgnoreCase("666666") ||
         name.equalsIgnoreCase(account);
}
static bool allowedName(const String &name) {
  return systemUser(name) || guardAllow.indexOf(","+name+",")>=0;
}


static String md5upper(const String &s) {
  MD5Builder md5;
  md5.begin();
  md5.add(s);
  md5.calculate();
  String h = md5.toString();
  h.toUpperCase();
  return h;
}

static time_t parseDeviceTime(const String &s) {
  int yr=0,mon=0,day=0,h=0,m=0,sec=0;
  if (sscanf(s.c_str(), "%d-%d-%d %d:%d:%d", &yr,&mon,&day,&h,&m,&sec) != 6) return 0;
  struct tm t={};
  t.tm_year=yr-1900; t.tm_mon=mon-1; t.tm_mday=day;
  t.tm_hour=h; t.tm_min=m; t.tm_sec=sec; t.tm_isdst=-1;
  return mktime(&t);
}
static String formatDeviceTime(time_t x) {
  struct tm *v=gmtime(&x);
  if (!v) return "";
  char s[24];
  snprintf(s,sizeof(s),"%04d-%02d-%02d %02d:%02d:%02d",
           v->tm_year+1900,v->tm_mon+1,v->tm_mday,v->tm_hour,v->tm_min,v->tm_sec);
  return String(s);
}
static uint64_t hashEvent(const String &s) {
  uint64_t h=14695981039346656037ULL;
  for (size_t i=0;i<s.length();i++) {h^=(uint8_t)s[i];h*=1099511628211ULL;}
  return h;
}
static bool isSeen(uint64_t h) {
  for (uint64_t v:seen) if (v==h) return true;
  return false;
}
static void remember(uint64_t h) {
  seen[seenPos++ % 128] = h;
  store.putBytes("seen",seen,sizeof(seen));
  store.putUChar("seenpos",seenPos);
}

static void wifiConnect() {
  if (ssid.length()==0) return;
  if (WiFi.status()==WL_CONNECTED) return;
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.begin(ssid.c_str(),wifiPass.c_str());
}
static bool ensureTime() {
  if (time(nullptr)>1760000000) return true;
  configTime(0,0,"time.cloudflare.com","pool.ntp.org");
  for (int i=0;i<10 && time(nullptr)<=1760000000;i++) delay(300);
  return time(nullptr)>1760000000;
}
static bool telegram(const String &message) {
  if (tgToken.isEmpty()||tgChat.isEmpty()) {
    Serial.println("[telegram] not configured; event remains in serial diagnostics");
    return false;
  }
  if (!ensureTime()) { Serial.println("[telegram] TLS time invalid"); return false; }
  WiFiClientSecure client;
  client.setCACert(TELEGRAM_ROOT_CA); // do not use setInsecure()
  HTTPClient h;
  h.setConnectTimeout(6500);
  h.setTimeout(9000);
  String url="https://api.telegram.org/bot"+tgToken+"/sendMessage";
  if (!h.begin(client,url)) return false;
  h.addHeader("Content-Type","application/json");
  JsonDocument body;
  body["chat_id"]=tgChat;
  body["text"]=message.substring(0,3500);
  body["disable_web_page_preview"]=true;
  String payload; serializeJson(body,payload);
  int code=h.POST(payload);
  bool ok=false;
  if (code==200) {
    JsonDocument reply;
    if (deserializeJson(reply,h.getStream())==DeserializationError::Ok) ok=reply["ok"].as<bool>();
  }
  h.end();
  if (!ok) Serial.printf("[telegram] not delivered; HTTP status %d\n",code);
  return ok;
}

// RPC2 read-only client: supports the "Default" two-step Dahua challenge.
static bool rpc(const String &method, JsonDocument &params, JsonDocument &out,
                bool loginPath=false, bool authenticated=true) {
  if (WiFi.status()!=WL_CONNECTED) return false;
  WiFiClient client;
  HTTPClient h;
  String url="http://"+host+":"+String(dahuaPort)+(loginPath?"/RPC2_Login":"/RPC2");
  h.setConnectTimeout(3500);
  h.setTimeout(8000);
  if (!h.begin(client,url)) return false;
  h.addHeader("Content-Type","application/json");
  JsonDocument req;
  req["method"]=method;
  req["params"]=params.as<JsonVariantConst>();
  req["id"]=++rpcId;
  if (authenticated && !sessionId.isEmpty()) req["session"]=sessionId;
  String payload;
  serializeJson(req,payload);
  int code=h.POST(payload);
  bool ok=false;
  if (code==200) {
    DeserializationError err=deserializeJson(out,h.getStream());
    ok=(err==DeserializationError::Ok);
    if (!ok) Serial.printf("[rpc] JSON error %s from %s\n",err.c_str(),method.c_str());
  } else {
    Serial.printf("[rpc] %s HTTP status %d\n",method.c_str(),code);
  }
  h.end();
  return ok;
}
static bool login() {
  sessionId="";
  if (account.isEmpty()||dahuaPass.isEmpty()) return false;
  JsonDocument q,r;
  q["userName"]=account; q["password"]=""; q["clientType"]="Dahua3.0-Web3.0";
  if (!rpc("global.login",q,r,true,false)) return false;
  if (r["error"]["code"].as<int>()!=268632079 ||
      String(r["params"]["encryption"].as<const char*>())!="Default") {
    Serial.println("[auth] unsupported Dahua challenge type");return false;
  }
  sessionId=r["session"].as<String>();
  String random=r["params"]["random"].as<String>();
  String realm=r["params"]["realm"].as<String>();
  String proof=md5upper(account+":"+random+":"+md5upper(account+":"+realm+":"+dahuaPass));
  q.clear();r.clear();
  q["userName"]=account; q["password"]=proof;
  q["clientType"]="Dahua3.0-Web3.0";
  q["authorityType"]="Default";q["passwordType"]="Default";
  bool ok=rpc("global.login",q,r,true,true) && r["result"].as<bool>();
  proof="";
  if (!ok) {
    long authCode=(long)r["error"]["code"].as<int>();
    sessionId="";
    Serial.printf("[auth] login failed; device error code %ld\n",authCode);
  }
  return ok;
}
static void logout() {
  if (sessionId.isEmpty()) return;
  JsonDocument q,r;
  rpc("global.logout",q,r);
  sessionId="";
}
static bool getDeviceTime(String &deviceTime) {
  JsonDocument q,r;
  if (!rpc("global.getCurrentTime",q,r) || !r["result"].as<bool>()) return false;
  deviceTime=r["params"]["time"].as<String>();
  return parseDeviceTime(deviceTime)>0;
}
static String extractName(const String &detail) {
  int p=detail.indexOf("Пользователь:");
  if (p<0) p=detail.indexOf("User:");
  if (p<0) return "?";
  int colon=detail.indexOf(':',p);
  int e=detail.indexOf('\n',colon+1);
  if (e<0) e=detail.length();
  String n=detail.substring(colon+1,e);n.trim();
  return n.substring(0,60);
}
static void recordRecentAdmin(const String &when,const String &type) {
  adminRecent[recentPos]=when+" "+type;
  adminRecentAt[recentPos]=parseDeviceTime(when);
  recentPos=(recentPos+1)%8;
}
static String adminContext(time_t createdAt) {
  String s;
  for (int i=0;i<8;i++) {
    int idx=(recentPos+i)%8;
    if (adminRecentAt[idx]>0 && createdAt>=adminRecentAt[idx] &&
        createdAt-adminRecentAt[idx]<=3600) s+="\n• "+adminRecent[idx];
  }
  return s;
}
static void handleEvent(JsonVariantConst item) {
  const String when=item["Time"]|String("");
  const String type=item["Type"]|String("");
  const String user=item["User"]|String("");
  const String detail=item["Detail"]|String("");
  if (when.isEmpty()||type.isEmpty()) return;
  bool added=type.indexOf("Добав. пользов.")>=0;
  bool deleted=type.indexOf("Удаление пользователя")>=0;
  bool changed=type.indexOf("Изменить польз.")>=0 || type.indexOf("Изменить группу")>=0;
  bool pwd=type.indexOf("Изменить пароль")>=0;
  bool saved=type=="Сохранение";
  bool loginEvent=type=="Пользователь вошел";
  bool logoutEvent=type=="Пользователь вышел";
  bool adminChange=(user=="admin" && (added||deleted||changed||pwd||saved));
  time_t eventTime=parseDeviceTime(when);

  if (adminChange) recordRecentAdmin(when,type);
  bool noteworthy=added||deleted||changed||pwd||saved||loginEvent||logoutEvent;
  if (!noteworthy) return;
  uint64_t id=hashEvent(when+"|"+type+"|"+user+"|"+detail);
  if (isSeen(id)) return;
  String message;
  if (added) {
    incidentUntil=max(incidentUntil,eventTime+7200);
    store.putULong64("incident",(uint64_t)incidentUntil);
    message="DAHUA: USER CREATED\nTime: "+when+"\nLogged actor: "+user+
        "\nNew account: "+extractName(detail)+"\nAdmin activity in prior 60 min:"+adminContext(eventTime);
  } else if (deleted||changed||pwd) {
    message="DAHUA: ACCOUNT/SECURITY CHANGE\nTime: "+when+"\nEvent: "+type+
      "\nLogged actor: "+user+"\nDetails: "+detail.substring(0,220);
  } else if (loginEvent && user!="admin" && user!="default") {
    message="DAHUA: NON-ADMIN LOGIN\nTime: "+when+"\nAccount: "+user+
      "\nReported details: "+detail.substring(0,200);
  } else if (saved && (eventTime<=incidentUntil && eventTime>incidentUntil-7200)) {
    message="DAHUA: CONFIG AFTER NEW ACCOUNT\nTime: "+when+"\nLogged actor: "+user+
       "\nDetails: "+detail.substring(0,220);
  } else if (saved && user!="admin" && user!="default") {
    message="DAHUA: CONFIG CHANGE BY "+user+"\nTime: "+when+"\n"+
       detail.substring(0,220);
  }
  // Ignore ordinary admin logins and routine settings changes outside an incident.
  if (message.isEmpty()) return;
  if (telegram(message)) {
    remember(id);
    Serial.println("[ALERT] delivered "+type+" "+when);
  } else {
    Serial.println("[ALERT not delivered] "+type+" "+when);
  }
}
static String namesCsv(JsonArrayConst users) {
  String names=",";
  for (JsonVariantConst user : users) {
    String n=user["Name"]|String("");
    if (!n.isEmpty() && names.indexOf(","+n+",")<0) names+=n+",";
  }
  return names;
}
static bool guardGetUsers(JsonDocument &result) {
  JsonDocument q;
  if (!rpc("userManager.getUserInfoAll",q,result) ||
      !result["result"].as<bool>() ||
      !result["params"]["users"].is<JsonArray>()) {
    Serial.println("[guard] user snapshot failed");
    return false;
  }
  return true;
}
static String guardNames(JsonArrayConst users) {
  String names=",";
  for (JsonVariantConst user : users) {
    String n=user["Name"]|String("");
    if (!n.isEmpty() && names.indexOf(","+n+",")<0) names+=n+",";
  }
  return names;
}
static void guardNotify(const String &message) {
  if (telegram(message)) return;
  // Keep a bounded queue in NVS across reboots, without duplicate alerts.
  if (guardPending.length()+message.length()+2<2800) {
    if (!guardPending.isEmpty())guardPending+="\n\n";
    guardPending+=message;
    store.putString("guard_pending",guardPending);
  } else Serial.println("[guard] ALERT QUEUE FULL; inspect USB logs");
}
static void guardFlushPending() {
  if (guardPending.isEmpty())return;
  if (telegram("DAHUA GUARD: delayed notifications\n"+guardPending)) {
    guardPending="";
    store.remove("guard_pending");
  }
}
static bool guardDeleteVerified(const String &name) {
  if (!guardArmed || allowedName(name) || !validName(name))return false;
  // Recheck account membership immediately before destructive action.
  JsonDocument before;
  if (!guardGetUsers(before))return false;
  bool found=false;
  for (JsonVariantConst user:before["params"]["users"].as<JsonArrayConst>()) {
    if (String(user["Name"]|String(""))==name)found=true;
  }
  if (!found)return true;
  JsonDocument params,result;
  params["name"]=name;
  if (!rpc("userManager.deleteUser",params,result) || !result["result"].as<bool>()) {
    Serial.printf("[guard] deletion failed for %s, code %ld\n",
      name.c_str(),(long)result["error"]["code"].as<int>());
    return false;
  }
  JsonDocument after;
  if (!guardGetUsers(after))return false;
  for (JsonVariantConst user:after["params"]["users"].as<JsonArrayConst>()) {
    if (String(user["Name"]|String(""))==name)return false;
  }
  return true;
}
static void checkUsers() {
  JsonDocument r;
  if (!guardGetUsers(r))return;
  JsonArrayConst users=r["params"]["users"].as<JsonArrayConst>();
  String now=guardNames(users);
  if (now==",")return;
  bool removal=false;
  for (JsonVariantConst item:users) {
    String name=item["Name"]|String("");
    if (name.isEmpty() || allowedName(name))continue;
    bool isNew=guardPrevious.indexOf(","+name+",")<0;
    bool canRetry=guardFailedName!=name || (uint32_t)(millis()-guardLastFailedMs)>300000UL;
    if (!isNew && (!guardArmed || !canRetry))continue;
    String group=item["Group"]|String("unknown");
    String action;
    if (!guardArmed) action="ALERT ONLY: auto-delete is disabled.";
    else if(!validName(name))action="NOT DELETED: unsafe username format.";
    else if(!canRetry)action="Deletion cooldown active.";
    else {
      bool deleted=guardDeleteVerified(name);
      if(deleted){removal=true;action="DELETED: disappearance verified on Dahua.";}
      else {
        guardFailedName=name;
        guardLastFailedMs=millis();
        action="DELETE FAILED or could not verify. Investigate immediately.";
      }
    }
    guardNotify("DAHUA GUARD\nUnknown account: "+name+
      "\nGroup: "+group+"\n"+action+
      "\nDevice: "+host);
    Serial.println("[guard] "+name+" => "+action);
  }
  if(removal) {
    JsonDocument after;
    if(guardGetUsers(after))now=guardNames(after["params"]["users"].as<JsonArrayConst>());
  }
  if(now!=guardPrevious) {
    guardPrevious=now;
    store.putString("guard_prev",guardPrevious);
  }
}
static void guardArm() {
  if(WiFi.status()!=WL_CONNECTED || tgToken.isEmpty() || tgChat.isEmpty()) {
    Serial.println("CANNOT ARM: working Wi-Fi and Telegram required");return;
  }
  if(!login()){Serial.println("CANNOT ARM: Dahua login unavailable");return;}
  JsonDocument users;
  if(!guardGetUsers(users)){logout();Serial.println("CANNOT ARM: list unavailable");return;}
  String unlisted;
  for(JsonVariantConst entry:users["params"]["users"].as<JsonArrayConst>()) {
    String n=entry["Name"]|String("");
    if(!allowedName(n))unlisted+=n+" ";
  }
  logout();
  if(!unlisted.isEmpty()) {
    Serial.println("CANNOT ARM: existing accounts outside allowlist: "+unlisted);
    Serial.println("Investigate them first. Add legitimate account with 'allow NAME'.");
    return;
  }
  if (!telegram("DAHUA GUARD: permission check before enabling automatic deletion")) {
    Serial.println("CANNOT ARM: Telegram delivery failed");
    return;
  }
  guardArmed=true;
  store.putBool("guard_armed",true);
  Serial.println("GUARD ARMED: unknown future users will be automatically deleted");
  guardNotify("DAHUA GUARD enabled. Allowed: "+guardAllow);
}
static void checkLogs(String now) {
  time_t at=parseDeviceTime(now);
  time_t last=parseDeviceTime(lastDeviceTime);
  time_t start=(last>0 && last<=at)?last-600:at-600;
  if (start<0) start=0;
  JsonDocument q,r;
  q["condition"]["StartTime"]=formatDeviceTime(start);
  q["condition"]["EndTime"]=now;
  q["condition"]["Order"]="Ascent";
  q["condition"]["Translate"]=true;
  if (!rpc("log.startFind",q,r)||!r["result"].as<bool>()) return;
  uint32_t token=r["params"]["token"].as<uint32_t>();
  q.clear();r.clear();q["token"]=token;
  bool success=rpc("log.getCount",q,r)&&r["result"].as<bool>();
  uint32_t total=success?r["params"]["count"].as<uint32_t>():0;
  if (total>500) {
    telegram("DAHUA WATCH: LOG OVERFLOW\nMore than 500 entries in current window. Reviewing latest 500; earlier entries may be missed.");
    Serial.printf("[warning] log overflow: %lu events, latest 500 scanned\n",(unsigned long)total);
  }
  uint32_t offset=total>500?total-500:0;
  for (;success && offset<total;offset+=50) {
    q.clear();r.clear();q["token"]=token;q["offset"]=offset;
    q["count"]=min((uint32_t)50,total-offset);
    if (!rpc("log.doSeekFind",q,r)||!r["result"].as<bool>()) {success=false;break;}
    JsonArrayConst logItems=r["params"]["items"].as<JsonArrayConst>();
    for (JsonVariantConst item : logItems) handleEvent(item);
    delay(10);
  }
  q.clear();r.clear();q["token"]=token;
  rpc("log.stopFind",q,r);
  if (success) {
    bool initial=lastDeviceTime.isEmpty();
    lastDeviceTime=now;
    // NVS uses flash: persist cursor at most once per ten minutes.
    if (initial || (uint32_t)(millis()-lastCursorSavedMs)>=600000UL) {
      store.putString("lasttime",lastDeviceTime);
      lastCursorSavedMs=millis();
    }
  }
}
static bool credentialsReady() {
  return !ssid.isEmpty() && !host.isEmpty() && !account.isEmpty() && !dahuaPass.isEmpty();
}
static void poll() {
  if (WiFi.status()!=WL_CONNECTED) {wifiConnect();return;}
  if (!credentialsReady()) return;
  if (!login()) return;
  String now;
  if (!getDeviceTime(now)) {logout();return;}
  if (!wasOnline) {
    Serial.println("[dahua] reachable, device time: "+now);
    wasOnline=true;
  }
  guardFlushPending();
  checkUsers();
  logout();
}
static void status() {
  Serial.println("=== DAHUA WATCH C3 ===");
  Serial.println("ESP32-C3 | flash "+String(ESP.getFlashChipSize())+" | free heap "+String(ESP.getFreeHeap()));
  Serial.println("Wi-Fi "+String(WiFi.status()==WL_CONNECTED?"connected: ":"disconnected ")+WiFi.localIP().toString());
  Serial.println("SSID "+ssid+" | Dahua "+host+":"+dahuaPort+" | user "+account);
  Serial.println("Telegram "+String(tgToken.isEmpty()||tgChat.isEmpty()?"not configured":"configured"));
  Serial.println("Interval "+String(intervalMs/1000)+" s");
  Serial.println("Guard auto-delete: "+String(guardArmed?"ARMED":"DISARMED"));
  Serial.println("Allowlist: "+guardAllow);
  Serial.println("Previous users: "+guardPrevious);
  Serial.println("Passwords and tokens are never printed.");
}
static void help() {
  Serial.println("Commands: status | poll | test | restart | help | disarm");
  Serial.println("allow NAME | deny NAME | arm DELETE-UNKNOWN");
  Serial.println("set ssid NAME  | set wifi PASSWORD");
  Serial.println("set host IP   | set port 8088 | set user USER | set pass PASSWORD");
  Serial.println("set tg_token TOKEN | set tg_chat CHAT_ID | set interval SECONDS");
  Serial.println("All config is stored in NVS. USB setup only, no open web/AP portal.");
}
static void setItem(const String &key,const String &value) {
  if (key=="ssid"){ssid=value;store.putString("ssid",value);WiFi.disconnect();wifiConnect();}
  else if(key=="wifi"){wifiPass=value;store.putString("wifi",value);WiFi.disconnect();wifiConnect();}
  else if(key=="host"){host=value;store.putString("host",value);}
  else if(key=="port"){int p=value.toInt();if(p>0&&p<=65535){dahuaPort=p;store.putUShort("port",p);}}
  else if(key=="user"){account=value;store.putString("user",value);}
  else if(key=="pass"){dahuaPass=value;store.putString("pass",value);}
  else if(key=="tg_token"){tgToken=value;store.putString("tg_token",value);}
  else if(key=="tg_chat"){tgChat=value;store.putString("tg_chat",value);}
  else if(key=="interval"){int n=value.toInt();if(n>=30&&n<=3600){intervalMs=n*1000UL;store.putUInt("interval",intervalMs);}}
  else {Serial.println("Unknown key");return;}
  Serial.println("Saved "+key+" (value hidden for secrets)");
}
static void serialCommand(const String &input) {
  String line=input;line.trim();
  if (line=="help") help();
  else if (line=="status") status();
  else if (line=="poll") poll();
  else if (line=="test") {if(WiFi.status()==WL_CONNECTED) {
    bool sent=telegram("DAHUA WATCH: TEST MESSAGE");
    Serial.println(sent?"[telegram] test accepted by Telegram":"[telegram] test failed");
  } else Serial.println("Wi-Fi not connected");}
  else if (line=="restart") ESP.restart();
  else if (line=="arm DELETE-UNKNOWN") guardArm();
  else if (line=="disarm") {
    guardArmed=false;store.putBool("guard_armed",false);
    Serial.println("Guard DISARMED");
  }
  else if (line.startsWith("allow ")) {
    String n=line.substring(6);n.trim();
    if(!validName(n)){Serial.println("Invalid account name");return;}
    if(guardAllow.indexOf(","+n+",")<0) {
      if(guardAllow.length()+n.length()>650){Serial.println("Allowlist full");return;}
      guardAllow+=n+",";store.putString("guard_allow",guardAllow);
    }
    Serial.println("Allowed: "+n);
  }
  else if (line.startsWith("deny ")) {
    String n=line.substring(5);n.trim();
    if(systemUser(n)){Serial.println("Cannot exclude built-in/admin account");return;}
    String needle=","+n+",";
    int at=guardAllow.indexOf(needle);
    if(at>=0) {
      guardAllow.remove(at+1,n.length()+1);
      store.putString("guard_allow",guardAllow);
    }
    Serial.println("Disallowed: "+n);
  }
  else if (line.startsWith("set ")) {
    int p=line.indexOf(' ',4);
    if(p<0) {Serial.println("Syntax: set KEY VALUE");return;}
    String k=line.substring(4,p);String v=line.substring(p+1);
    setItem(k,v);
  } else if (!line.isEmpty()) help();
}
void setup() {
  Serial.begin(115200);
  delay(1000);
  store.begin("dahua-watch",false);
  ssid=store.getString("ssid","");
  wifiPass=store.getString("wifi","");
  host=store.getString("host","192.168.0.202");
  dahuaPort=store.getUShort("port",8088);
  account=store.getString("user","admin");
  dahuaPass=store.getString("pass","");
  tgToken=store.getString("tg_token","");
  tgChat=store.getString("tg_chat","");
  intervalMs=store.getUInt("interval",30000);
  lastDeviceTime=store.getString("lasttime","");
  knownUsers=store.getString("users","");
  guardAllow=store.getString("guard_allow",",admin,");
  if(guardAllow.isEmpty()||guardAllow[0]!=',')guardAllow=",admin,";
  guardPrevious=store.getString("guard_prev","");
  guardPending=store.getString("guard_pending","");
  guardArmed=store.getBool("guard_armed",false);
  incidentUntil=(time_t)store.getULong64("incident",0);
  if(store.getBytesLength("seen")==sizeof(seen))store.getBytes("seen",seen,sizeof(seen));
  seenPos=store.getUChar("seenpos",0);
  wifiConnect();
  Serial.println("\nDahua Guard C3 started; type help");
  status();
}
void loop() {
  while (Serial.available()) {
    char c=(char)Serial.read();
    if(c=='\r') continue;
    if(c=='\n') {
      serialCommand(serialBuffer);
      serialBuffer="";
    } else if(serialBuffer.length()<350) serialBuffer+=c;
  }
  if((uint32_t)(millis()-lastPollMs)>=intervalMs) {
    lastPollMs=millis();
    poll();
  }
  delay(15);
}
