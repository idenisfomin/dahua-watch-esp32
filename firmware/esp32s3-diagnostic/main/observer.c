#include "observer.h"
#include <limits.h>
bool observe(observer *o,obs_event e) {
 if(o->seq==UINT32_MAX){o->fault=true;o->link=o->ip=o->validated=false;return false;} ++o->seq;
 if(e==O_ERROR)o->fault=true;
 if(o->fault){o->link=o->ip=o->validated=false;return false;}
 switch(e){
 case O_CONNECTED:o->link=true;break;
 case O_IP:o->ip=true;break;
 case O_START:case O_STOP:case O_DISCONNECTED:o->link=false;o->ip=false;o->validated=false;break;
 case O_LOST:o->ip=false;o->validated=false;break;
 default:break;
 }
 return true;
}
