from pathlib import Path

p = Path.home() / "Projects/dahua-watch-esp32/DahuaGuardC3/DahuaGuardC3.ino"
s = p.read_text()
s = s.replace("// Dahua Watch C3: read-only monitoring over the trusted workplace LAN.",
"""// Dahua Guard C3: detect and optionally delete unexpected Dahua accounts.
 // Destructive action DISABLED by default. USB allowlist & explicit arming required.
 // userManager.deleteUser({name}) was previously verified on this recorder.""")
needle="static String serialBuffer;"
assert needle in s
s=s.replace(needle, needle+'''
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
''')
start=s.index('static void checkUsers() {')
end=s.index('static void checkLogs(String now) {',start)
s=s[:start]+r'''static bool guardGetUsers(JsonDocument &result) {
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
  guardArmed=true;
  store.putBool("guard_armed",true);
  Serial.println("GUARD ARMED: unknown future users will be automatically deleted");
  guardNotify("DAHUA GUARD enabled. Allowed: "+guardAllow);
}
''' +s[end:]
# Only account snapshot monitoring; no event history, config tracking or log parser.
s=s.replace("  checkLogs(now);\n  checkUsers();", "  guardFlushPending();\n  checkUsers();")
s=s.replace('  Serial.println("Interval "+String(intervalMs/1000)+" s | cursor "+lastDeviceTime);',
'''  Serial.println("Interval "+String(intervalMs/1000)+" s");
  Serial.println("Guard auto-delete: "+String(guardArmed?"ARMED":"DISARMED"));
  Serial.println("Allowlist: "+guardAllow);
  Serial.println("Previous users: "+guardPrevious);''')
s=s.replace('  Serial.println("Commands: status | poll | test | restart | help");',
'''  Serial.println("Commands: status | poll | test | restart | help | disarm");
  Serial.println("allow NAME | deny NAME | arm DELETE-UNKNOWN");''')
needle='  else if (line=="restart") ESP.restart();'
assert needle in s
s=s.replace(needle,needle+'''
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
  }''')
needle='  knownUsers=store.getString("users","");'
assert needle in s
s=s.replace(needle,needle+'''
  guardAllow=store.getString("guard_allow",",admin,");
  if(guardAllow.isEmpty()||guardAllow[0]!=',')guardAllow=",admin,";
  guardPrevious=store.getString("guard_prev","");
  guardPending=store.getString("guard_pending","");
  guardArmed=store.getBool("guard_armed",false);''')
s=s.replace('  Serial.println("\\nDahua Watch C3 started; type help");','  Serial.println("\\nDahua Guard C3 started; type help");')
s=s.replace('  if((uint32_t)(millis()-lastPollMs)>=intervalMs) {','  if((uint32_t)(millis()-lastPollMs)>=intervalMs) {')
# Guard only, no event history on startup. No destructive action can occur without USB arm.
p.write_text(s)
print("Guard created:",p,len(s),len(s.splitlines()),"lines")
