// The firmware API, ESP-IDF cJSON, profile store and artwork persistence path.
// Only the OLED hardware, HTTP transport and NVS backend are replaced.
static uint8_t saved_art[DD_OLED_BYTES],draft_art[DD_OLED_BYTES],contrast_shown;
static bool have_art,draft_present,art_full;
static int art_get(int h,const char *key,void *p,size_t *n)
{
    assert(!strcmp(key,"startup") && *n==DD_OLED_BYTES);
    if(!have_art)return ESP_ERR_NVS_NOT_FOUND;
    memcpy(p,saved_art,*n);
    return ESP_OK;
}
static int art_set(int h,const char *key,const void *p,size_t n)
{
    assert(!strcmp(key,"startup") && n==DD_OLED_BYTES);
    if(art_full)return ESP_ERR_NO_MEM;
    draft_present=true;
    memcpy(draft_art,p,n);
    return ESP_OK;
}
static int art_clear(int h,const char *key)
{
    draft_present=false;
    return have_art?ESP_OK:ESP_ERR_NVS_NOT_FOUND;
}
static int art_commit(int h)
{
    have_art=draft_present;
    memcpy(saved_art,draft_art,sizeof saved_art);
    return ESP_OK;
}
#define nvs_commit art_commit
#define nvs_set_blob art_set
#define nvs_get_blob art_get
#define nvs_erase_key art_clear
#include "display_art.inc"
#undef nvs_commit
#undef nvs_set_blob
#undef nvs_get_blob
#undef nvs_erase_key

static void oled_default_art(uint8_t *b){memset(b,0xaa,DD_OLED_BYTES);}
static void oled_contrast_preview(uint8_t n){contrast_shown=n;}
static void screensaver_wake(void){}
static int revision_conflict(httpd_req_t *req){return 412;}
static void display_health(cJSON *o);
static int health_api(httpd_req_t *req){
    cJSON *o=cJSON_CreateObject();
    display_health(o);
    return respond_json(req,o);
}
#include "display_api.inc"
static void exercise_display_api(void)
{
    memset(disk,0,sizeof disk);
    reboot();
    httpd_req_t req={.method=HTTP_GET,.uri="/api/display",.revision=profile_revision()};
    assert(display_api(&req)==200 && strstr(response,"\"custom\":false") && strstr(response,"aaaaaaaa"));
    req.method=HTTP_POST;
    const char *bad[]={
        "null","[]","{}",
        "{\"op\":\"preview\",\"contrast\":-1}",
        "{\"op\":\"preview\",\"contrast\":9}",
        "{\"op\":\"preview\",\"contrast\":11.5}",
        "{\"op\":\"preview\",\"contrast\":101}",
        "{\"op\":\"save\",\"contrast\":70,\"compact\":true,\"icons\":[0,1]}",
        "{\"op\":\"save\",\"contrast\":70,\"compact\":0,\"icons\":[0,1,2,3,4,5,6,7,8,9]}",
        "{\"op\":\"save\",\"contrast\":70,\"compact\":true,\"icons\":[0,1,2,3,4,5,6,7,8,11]}",
        "{\"op\":\"save\",\"contrast\":0,\"compact\":true,\"icons\":[0,1,2,3,4,5,6,7,8,9]}",
        "{\"op\":\"artwork\"}",
        "{\"op\":\"artwork\",\"bitmap\":\"123\"}"
    };
    for(unsigned i=0;i<sizeof bad/sizeof *bad;i++){
        req.json=bad[i];
        assert(display_api(&req)==400 && !contrast_shown && !have_art && req.revision==profile_revision());
    }
    req.json="{\"op\":\"preview\",\"contrast\":10}";
    assert(display_api(&req)==200 && contrast_shown==10 && req.revision==profile_revision());
    req.json="{\"op\":\"preview\",\"contrast\":0}";
    assert(display_api(&req)==200 && !contrast_shown && req.revision==profile_revision());
    req.json="{\"op\":\"save\",\"contrast\":70,\"compact\":true,\"icons\":[10,1,2,3,4,5,6,7,8,9]}";
    req.revision--;
    assert(display_api(&req)==412);
    req.revision++;
    assert(display_api(&req)==200 && strstr(response,"\"contrast\":70") && strstr(response,"\"compact\":true"));
    assert(++req.revision==profile_revision());
    assert(display_api(&req)==200 && req.revision==profile_revision());
    char hex[DD_OLED_BYTES*2+1]={0},json[2112];
    req.json=json;
    const char *format="{\"op\":\"artwork\",\"bitmap\":\"%s\"}";
    memset(hex,'5',sizeof hex-1);
    snprintf(json,sizeof json,format,hex);
    assert(display_api(&req)==200 && have_art && req.revision==profile_revision());
    memset(hex,'0',sizeof hex-1);
    snprintf(json,sizeof json,format,hex);
    assert(display_api(&req)==400);
    art_full=true;
    hex[0]='1';
    snprintf(json,sizeof json,format,hex);
    assert(display_api(&req)==500);
    art_full=false;
    reboot();
    assert(profile_display_contrast()==70 && live->display.icons[0]==10 && live->display.compact);
    req.method=HTTP_GET;
    assert(display_api(&req)==200 && strstr(response,"\"custom\":true") && strstr(response,"55555555"));
    req.uri="/api/display?builtin=1";
    assert(display_api(&req)==200 && strstr(response,"\"custom\":false") && strstr(response,"aaaaaaaa") && have_art);
    req.uri="/api/display";
    req.method=HTTP_POST;
    req.json="{\"op\":\"builtin\"}";
    assert(display_api(&req)==200 && !have_art && req.revision==profile_revision());
    assert(display_api(&req)==200 && !have_art);
    free(response);response=NULL;
    puts("PASS OLED cJSON API, stale writes, contrast, restart, artwork validation and storage exhaustion");
}
