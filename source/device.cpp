// Device authentication follows muse-gadget-sdk/linux/src/musegadget/
// pair.py, service.py and muse_api.py. Never trust a host supplied by a peer.
#include "device.hpp"
#include <cstdio>
#include <cerrno>
#include <cstring>
#include <ctime>
#include <string>
extern "C" {
#include "cJSON.h"
#include "http.h"
}

#ifndef MUSE_DEVICE_FILE
#define MUSE_DEVICE_FILE "sdmc:/paises-muse/device.json"
#endif
static const char file[] = MUSE_DEVICE_FILE;
static const char temp[] = MUSE_DEVICE_FILE ".new";
static const char backup[] = MUSE_DEVICE_FILE ".bak";

static const char *field(const cJSON *obj, const char *key)
{
    return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(obj, key));
}

static bool visible(const char *s, size_t cap)
{
    if (!s || !*s || strlen(s) >= cap) return false;
    for (; *s; ++s) if (*s < 33 || *s > 126) return false;
    return true;
}

static bool valid_id(const char *s, size_t cap)
{
    return visible(s, cap) &&
        strspn(s,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_") == strlen(s);
}

static bool tokens(Device &d, const cJSON *obj)
{
    const char *a = field(obj,"access_token"), *r = field(obj,"refresh_token");
    if (!visible(a,sizeof d.access) || !visible(r,sizeof d.refresh) || !strcmp(a,r)) return false;
    strcpy(d.access,a);
    strcpy(d.refresh,r);
    return true;
}

bool Device::parse(const char *json)
{
    cJSON *obj = cJSON_ParseWithOpts(json,nullptr,1);
    const char *n = field(obj,"node_id"), *p = field(obj,"preferred_vm_id");
    const char *s = field(obj,"sdk_token");
    bool ok = valid_id(n,sizeof node) && !strncmp(n,"gadget-",7) && strlen(n)==13 &&
              strspn(n+7,"0123456789abcdefABCDEF")==6 &&
              valid_id(s,sizeof sdk) && !strncmp(s,"mgst_",5) && strlen(s)==48 &&
              (!p || !*p || valid_id(p,sizeof preferred)) && tokens(*this,obj);
    if (ok) {
        strcpy(node,n);
        strcpy(preferred,p ? p : "");
        strcpy(sdk,s);
        const cJSON *when = cJSON_GetObjectItemCaseSensitive(obj,"issued");
        issued = cJSON_IsNumber(when) ? when->valuedouble : 0;
    }
    cJSON_Delete(obj);
    return ok;
}

bool Device::save() const
{
    cJSON *obj = cJSON_CreateObject();
    bool ok = obj && cJSON_AddStringToObject(obj,"node_id",node) &&
        cJSON_AddStringToObject(obj,"preferred_vm_id",preferred) &&
        cJSON_AddStringToObject(obj,"sdk_token",sdk) &&
        cJSON_AddStringToObject(obj,"access_token",access) &&
        cJSON_AddStringToObject(obj,"refresh_token",refresh) &&
        cJSON_AddNumberToObject(obj,"issued",issued);
    char *body = ok ? cJSON_PrintUnformatted(obj) : nullptr;
    cJSON_Delete(obj);
    if (!body) return false;
    FILE *f = fopen(temp,"wb");
    ok = f && fwrite(body,1,strlen(body),f)==strlen(body);
    if (f && fclose(f)) ok=false;
    cJSON_free(body);
    if (!ok) { remove(temp); return false; }
    // FAT rename cannot overwrite a file. Keep the previous pair until commit.
    FILE *current = fopen(file,"rb");
    if (current) {
        fclose(current);
        if (rename(file,backup)) { remove(temp); return false; }
    } else if (errno!=ENOENT) {
        remove(temp);
        return false;
    }
    if (rename(temp,file)) {
        rename(backup,file);
        remove(temp);
        return false;
    }
    remove(backup);
    return true;
}

int Device::load()
{
    *this = {};
    FILE *f = fopen(file,"rb");
    if (!f && errno==ENOENT) {
        FILE *previous = fopen(backup,"rb");
        if (!previous) return errno==ENOENT ? 0 : -1;
        fclose(previous);
        if (rename(backup,file)) return -1;
        f = fopen(file,"rb");
    }
    if (!f) return -1;
    char buf[8192];
    size_t n = fread(buf,1,sizeof buf,f);
    bool ok = !ferror(f) && n && n<sizeof buf && !memchr(buf,0,n);
    fclose(f);
    if (!ok) return -1;
    buf[n]=0;
    if (!parse(buf)) return -1;
    remove(backup);
    remove(temp);
    return 1;
}

int Device::forget()
{
    int result=0;
    for (auto path : {file,temp,backup})
        if (remove(path) && errno!=ENOENT) result=-1;
    return result;
}

bool Device::due() const
{
    double age = (double)time(nullptr)-issued;
    return age<0 || age>=3*3600;
}

// Rotate only with the refresh credential. A failed request must not overwrite
// a working pair. A rejected refresh requires explicit re-pairing.
int Device::rotate()
{
    const char *raw = strrchr(refresh,':');
    raw = raw ? raw+1 : refresh;
    if (!*raw) return -1;
    std::string auth = std::string("Authorization: Bearer hatch_refresh:")+raw;
    const char *headers[] = {auth.c_str(),"Content-Type: application/json",nullptr};
    // Both values have already passed valid_id().
    char body[208];
    snprintf(body,sizeof body,"{\"device_id\":\"%s\",\"sdk_token\":\"%s\"}",node,sdk);
    http_response_t res{};
    if (https_request("api.muse.ai","POST","/device_token/refresh",headers,body,strlen(body),&res))
        return -1;
    int rc = res.status==401 ? 401 : -1;
    if (res.status==200 && res.body) {
        cJSON *root = cJSON_ParseWithLength(res.body,res.body_len);
        const cJSON *payload = cJSON_GetObjectItemCaseSensitive(root,"payload");
        Device next = *this;
        if (tokens(next,payload ? payload : root)) {
            next.issued = (double)time(nullptr);
            if (next.save()) { *this=next; rc=0; }
        }
        cJSON_Delete(root);
    }
    http_response_free(&res);
    return rc;
}

static std::string session_id(const cJSON *vm)
{
    const char *id=field(vm,"vm_id");
    if (id && *id) return id;
    const char *url=field(vm,"vm_ws_url");
    if (!url || !*url) url=field(vm,"vm_url");
    const char *host=url ? strstr(url,"://") : nullptr;
    if (!host) return {};
    host+=3;
    const char *dot=strchr(host,'.');
    return dot ? std::string(host,dot) : std::string();
}

int Device::fetch(char *id, size_t id_cap, char *token, size_t token_cap) const
{
    std::string auth=std::string("Authorization: Bearer ")+access;
    const char *headers[]={auth.c_str(),"X-API-Version: 1.0.0",nullptr};
    http_response_t res{};
    if (https_request("api.muse.ai","GET","/fetch_vms",headers,nullptr,0,&res)) return -1;
    int rc=res.status==401 ? 401 : -1;
    if (res.status==200 && res.body) {
        cJSON *root=cJSON_ParseWithLength(res.body,res.body_len);
        cJSON *list=cJSON_GetObjectItemCaseSensitive(root,"vm_list"), *vm;
        int best=0;
        if (cJSON_IsArray(list)) cJSON_ArrayForEach(vm,list) {
            std::string name=session_id(vm);
            const char *t=field(vm,"vm_auth_token");
            if (!valid_id(name.c_str(),id_cap) || !visible(t,token_cap)) continue;
            int score=name==preferred ? 3 :
                cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(vm,"default")) ? 2 : 1;
            if (score<=best) continue;
            strcpy(id,name.c_str());
            strcpy(token,t);
            best=score;
            rc=0;
        }
        cJSON_Delete(root);
    }
    http_response_free(&res);
    return rc;
}
