// Only digests are stored on the deck. Trust stays outside the profile and Undo.
#include <sys/lock.h>
#include "mbedtls/sha256.h"
#include "mbedtls/platform_util.h"
#define TRUST_LIMIT 4
#define COOKIE_BYTES 32
typedef struct {
    uint8_t digest[TRUST_LIMIT][32]; // newest first
    uint8_t count;
} trusted_browsers_t;
static _lock_t trust_lock;
static trusted_browsers_t browsers;
static bool trust_loaded;
static uint8_t temporary[32];
static int64_t temporary_until;

static bool read_trust(void)
{
    if (trust_loaded) return true;
    nvs_handle_t h;
    esp_err_t e=nvs_open("dd_browsers",NVS_READONLY,&h);
    if (e==ESP_OK) {
        size_t size=sizeof browsers;
        e=nvs_get_blob(h,"v1",&browsers,&size);
        nvs_close(h);
        if (e==ESP_OK && (size!=sizeof browsers || browsers.count>TRUST_LIMIT)) return false;
    }
    if (e==ESP_ERR_NVS_NOT_FOUND) memset(&browsers,0,sizeof browsers);
    else if (e!=ESP_OK) return false;
    trust_loaded=true;
    return true;
}
// Caller holds trust_lock. Never publish a failed grant or revocation.
static bool write_trust(const trusted_browsers_t *value)
{
    nvs_handle_t h;
    if (nvs_open("dd_browsers",NVS_READWRITE,&h)!=ESP_OK) return false;
    esp_err_t e=nvs_set_blob(h,"v1",value,sizeof *value);
    if (e==ESP_OK) e=nvs_commit(h);
    nvs_close(h);
    if (e!=ESP_OK) return false;
    browsers=*value;
    trust_loaded=true;
    return true;
}

bool dd_forget_browsers(void)
{
    _lock_acquire(&trust_lock);
    bool ok=write_trust(&(trusted_browsers_t){0});
    temporary_until=0;
    portENTER_CRITICAL(&control_mux);
    tries=0;
    pin_until=test_until=0;
    portEXIT_CRITICAL(&control_mux);
    _lock_release(&trust_lock);
    dd_test_begin(false);
    return ok;
}

static bool equal_digest(const uint8_t *a,const uint8_t *b)
{
    volatile uint8_t diff=0;
    for(int i=0;i<32;i++) diff|=a[i]^b[i];
    return diff==0;
}

static int match_browser_cookie(char *cookies)
{
    char *save=NULL;
    for(char *t=strtok_r(cookies,"; ",&save);t;t=strtok_r(NULL,"; ",&save)){
        if(strncmp(t,"dd=",3) || strlen(t+3)!=COOKIE_BYTES*2) continue;
        uint8_t digest[32];
        if(mbedtls_sha256((const uint8_t *)t+3,COOKIE_BYTES*2,digest,0)!=0)return -1;
        if(esp_timer_get_time()<temporary_until && equal_digest(digest,temporary))return TRUST_LIMIT;
        if(read_trust())
            for(unsigned i=0;i<browsers.count;i++)
                if(equal_digest(digest,browsers.digest[i]))return i;
    }
    return -1;
}

static int find_browser(httpd_req_t *req)
{
    // The setup IP can have unrelated cookies left by other devices. Keep
    // the common single-cookie case on the stack, but accept the complete
    // field up to the HTTP parser limit so an approval at the end still works.
    size_t len=httpd_req_get_hdr_value_len(req,"Cookie");
    if(!len || len>HTTPD_MAX_REQ_HDR_LEN)return -1;
    char local[128];
    char *cookies=len<sizeof local?local:malloc(len+1);
    if(!cookies)return -1;
    int result=-1;
    if(httpd_req_get_hdr_value_str(req,"Cookie",cookies,len+1)==ESP_OK)
        result=match_browser_cookie(cookies);
    mbedtls_platform_zeroize(cookies,len+1);
    if(cookies!=local)free(cookies);
    return result;
}

static int browser_access(httpd_req_t *req)
{
    _lock_acquire(&trust_lock);
    int result=find_browser(req);
    _lock_release(&trust_lock);
    return result;
}
static bool approved(httpd_req_t *req){return browser_access(req)>=0;}

static esp_err_t sign_out(httpd_req_t *req)
{
    _lock_acquire(&trust_lock);
    int slot=find_browser(req);
    bool ok=true;
    if(slot==TRUST_LIMIT)temporary_until=0;
    else if(slot>=0){
        trusted_browsers_t next=browsers;
        next.count--;
        for(int i=slot;i<next.count;i++) memcpy(next.digest[i],next.digest[i+1],32);
        memset(next.digest[next.count],0,32);
        ok=write_trust(&next);
    }
    _lock_release(&trust_lock);
    if(!ok)return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Unable to forget browser");
    dd_test_begin(false);
    httpd_resp_set_hdr(req,"Set-Cookie","dd=; Path=/api; HttpOnly; SameSite=Strict; Max-Age=0");
    httpd_resp_set_hdr(req,"Cache-Control","no-store");
    httpd_resp_set_type(req,"application/json");
    return httpd_resp_sendstr(req,"{\"unlocked\":false}");
}

static esp_err_t pair_api(httpd_req_t *req)
{
    cJSON *obj=read_object(req,96);
    cJSON *code=cJSON_GetObjectItem(obj,"code");
    int value=in_range(code,100000,999999)?code->valueint:0;
    bool remember=cJSON_IsTrue(cJSON_GetObjectItem(obj,"remember"));
    cJSON_Delete(obj);
    _lock_acquire(&trust_lock);
    portENTER_CRITICAL(&control_mux);
    bool ok=tries && esp_timer_get_time()<pin_until && value==(int)pair_pin && value;
    if(tries)tries--;
    if(ok){tries=0;pin_until=0;}
    portEXIT_CRITICAL(&control_mux);
    if(!ok){
        _lock_release(&trust_lock);
        return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Use Edit code on the deck");
    }
    uint8_t random[COOKIE_BYTES],digest[32];
    char token[COOKIE_BYTES*2+1],cookie[160];
    esp_fill_random(random,sizeof random);
    for(size_t i=0;i<sizeof random;i++)snprintf(token+i*2,3,"%02x",random[i]);
    mbedtls_platform_zeroize(random,sizeof random);
    ok=mbedtls_sha256((const uint8_t *)token,COOKIE_BYTES*2,digest,0)==0;
    if(ok && remember){
        ok=read_trust();
        if(ok){
            trusted_browsers_t next=browsers;
            if(next.count<TRUST_LIMIT) next.count++;
            for(int i=next.count-1;i>0;i--) memcpy(next.digest[i],next.digest[i-1],32);
            memcpy(next.digest[0],digest,32);
            ok=write_trust(&next);
        }
    }else if(ok){
        memcpy(temporary,digest,32);
        temporary_until=esp_timer_get_time()+900000000LL;
    }
    _lock_release(&trust_lock);
    if(!ok)return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Cannot remember this browser");
    snprintf(cookie,sizeof cookie,"dd=%s; HttpOnly; SameSite=Strict; Path=/api; Max-Age=%d",token,remember?31536000:900);
    httpd_resp_set_hdr(req,"Set-Cookie",cookie);
    httpd_resp_set_hdr(req,"Cache-Control","no-store");
    httpd_resp_set_type(req,"application/json");
    return httpd_resp_sendstr(req,"{\"unlocked\":true}");
}
