#include "oled_tasks.h"

static void display_health(cJSON *o)
{
    dd_display_settings s;
    profile_display(&s,NULL);
    cJSON_AddBoolToObject(o,"displaySettings",true);
    cJSON *settings=cJSON_AddObjectToObject(o,"display");
    cJSON_AddNumberToObject(settings,"contrast",dd_display_percent(&s));
    cJSON_AddBoolToObject(settings,"compact",s.compact);
    cJSON *icons=cJSON_AddArrayToObject(settings,"icons");
    for(unsigned i=0;i<10;i++)cJSON_AddItemToArray(icons,cJSON_CreateNumber(s.icons[i]));
}

static esp_err_t display_art_get(httpd_req_t *req)
{
    uint8_t bits[DD_OLED_BYTES];
    cJSON *o=cJSON_CreateObject();
    bool custom=!strstr(req->uri,"?builtin=1") && display_art_read(bits);
    cJSON_AddBoolToObject(o,"custom",custom);
    if(!custom)oled_default_art(bits);
    {
        static const char hex[]="0123456789abcdef";
        char *encoded=malloc(2*DD_OLED_BYTES+1);
        if(!encoded){cJSON_Delete(o);return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Memory");}
        for(unsigned i=0;i<DD_OLED_BYTES;i++){
            encoded[2*i]=hex[bits[i]>>4];
            encoded[2*i+1]=hex[bits[i]&15];
        }
        encoded[2*DD_OLED_BYTES]=0;
        cJSON_AddStringToObject(o,"bitmap",encoded);
        free(encoded);
    }
    return respond_json(req,o);
}

static bool display_parse(cJSON *obj,dd_display_settings *s)
{
    cJSON *contrast=cJSON_GetObjectItemCaseSensitive(obj,"contrast");
    cJSON *compact=cJSON_GetObjectItemCaseSensitive(obj,"compact");
    cJSON *icons=cJSON_GetObjectItemCaseSensitive(obj,"icons");
    if(!in_range(contrast,10,100) || !cJSON_IsBool(compact) ||
       !cJSON_IsArray(icons) || cJSON_GetArraySize(icons)!=10)return false;
    s->contrast=contrast->valueint;
    s->compact=cJSON_IsTrue(compact);
    for(unsigned i=0;i<10;i++){
        cJSON *icon=cJSON_GetArrayItem(icons,i);
        if(!in_range(icon,0,DD_OLED_ICONS))return false;
        s->icons[i]=icon->valueint;
    }
    return dd_display_valid(s);
}

static esp_err_t display_api(httpd_req_t *req)
{
    if(req->method==HTTP_GET)return display_art_get(req);
    cJSON *obj=read_object(req,2112);
    const char *op=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(obj,"op"));
    esp_err_t result=ESP_ERR_INVALID_ARG;
    if(op && !strcmp(op,"preview")){
        cJSON *value=cJSON_GetObjectItemCaseSensitive(obj,"contrast");
        if(in_range(value,10,100) || in_range(value,0,0)){
            oled_contrast_preview(value->valueint);
            if(value->valueint)screensaver_wake();
            result=ESP_OK;
        }
    }else if(op && !strcmp(op,"save")){
        dd_display_settings s={0};
        if(display_parse(obj,&s)){
            dd_profile *p=profile_copy();
            if(!p)result=ESP_ERR_NO_MEM;
            else{
                result=ESP_OK;
                if(memcmp(&p->display,&s,sizeof s)){
                    p->display=s;
                    result=profile_write(req,p);
                }
                free(p);
                if(result==ESP_OK)oled_contrast_preview(0);
            }
        }
    }else if(op && !strcmp(op,"artwork")){
        uint8_t bits[DD_OLED_BYTES];
        const char *hex=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(obj,"bitmap"));
        if(dd_art_decode(hex,bits))result=display_art_write(bits);
    }else if(op && !strcmp(op,"builtin")){
        result=display_art_write(NULL);
    }
    cJSON_Delete(obj);
    if(result==ESP_ERR_INVALID_STATE)return revision_conflict(req);
    if(result==ESP_ERR_INVALID_ARG)return bad_input(req);
    if(result!=ESP_OK)return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Display settings not saved");
    return health_api(req);
}
