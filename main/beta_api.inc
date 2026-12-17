// Web #10/#11 wire format, adapted to the v0.6.1 list and queue interfaces.
// Apply only fields the editor actually sent. Preserve the original layer ABI.
#include "colors.inc"
#include "deepdeck_tasks.h"
#include "oled_tasks.h"

static esp_err_t respond_json(httpd_req_t *req, cJSON *value)
{
    char *json = cJSON_PrintUnformatted(value);
    cJSON_Delete(value);
    if (!json) return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "No response memory");
    httpd_resp_set_type(req,"application/json");
    esp_err_t res = httpd_resp_sendstr(req,json);
    cJSON_free(json);
    return res;
}

static cJSON *read_object(httpd_req_t *req, size_t max)
{
    if (!req->content_len || req->content_len > max) return NULL;
    char *buf = calloc(1,req->content_len+1);
    if (!buf) return NULL;
    size_t used = 0;
    while (used < req->content_len) {
        int count = httpd_req_recv(req,buf+used,req->content_len-used);
        if (count<=0) { free(buf); return NULL; }
        used += count;
    }
    cJSON *obj = cJSON_ParseWithOpts(buf,NULL,true);
    free(buf);
    if (cJSON_IsObject(obj)) return obj;
    cJSON_Delete(obj);
    return NULL;
}

static bool in_range(cJSON *v, int min, int max)
{
    return cJSON_IsNumber(v) && v->valueint>=min && v->valueint<=max && v->valuedouble==v->valueint;
}

// Only accept a strong, quoted decimal generation. Older clients may omit it.
// Test it on the candidate copy as well as at entry. profile_commit then
// compares that same generation against live under the writer lock.
static bool matches_revision(httpd_req_t *req,uint32_t revision)
{
    if(!httpd_req_get_hdr_value_len(req,"If-Match"))return true;
    char tag[16],expected[16];
    snprintf(expected,sizeof expected,"\"%lu\"",(unsigned long)revision);
    return httpd_req_get_hdr_value_str(req,"If-Match",tag,sizeof tag)==ESP_OK && !strcmp(tag,expected);
}
static esp_err_t revision_conflict(httpd_req_t *req)
{
    httpd_resp_set_status(req,"412 Precondition Failed");
    httpd_resp_set_type(req,"text/plain");
    // Let ESP-IDF drain any unread upload on success. Closing early can
    // reset a large PUT before the client receives the conflict response.
    return httpd_resp_sendstr(req,"Profile changed. Reload before saving.");
}
static esp_err_t profile_write(httpd_req_t *req,dd_profile *p)
{
    return matches_revision(req,p->generation)?profile_commit(p):ESP_ERR_INVALID_STATE;
}
#include "owner.inc"
#include "mapping_api.inc"
#include "energy_api.inc"
#include "behavior_api.inc"

static bool merge_led(cJSON *obj, rgb_mode_t *led)
{
    if (!obj || !obj->child) return false;
    cJSON *mode=cJSON_GetObjectItemCaseSensitive(obj,"mode");
    if (mode && (!in_range(mode,0,DD_EFFECTS-1) || profile_effect(mode->valueint,led)!=ESP_OK))
        return false;
    cJSON *v;
    cJSON_ArrayForEach(v,obj) {
        if (!strcmp(v->string,"color")) {
            dd_key_color_t c;
            if (!cJSON_IsString(v) || !hex_to_color(v->valuestring,&c)) return false;
            led->rgb[0]=c.r; led->rgb[1]=c.g; led->rgb[2]=c.b;
        } else if (!strcmp(v->string,"rgb")) {
            if (!cJSON_IsArray(v) || cJSON_GetArraySize(v)!=3) return false;
            for (int i=0;i<3;++i) {
                cJSON *ch=cJSON_GetArrayItem(v,i);
                if (!in_range(ch,0,255)) return false;
                led->rgb[i]=ch->valueint;
            }
        } else if (in_range(v,0,100) && !strcmp(v->string,"brightness")) led->brightness=v->valueint;
        else if (v==mode) continue;
        else if (in_range(v,0,255) && !strcmp(v->string,"H")) led->H=v->valueint;
        else if (in_range(v,0,100) && !strcmp(v->string,"S")) led->S=v->valueint;
        else if (in_range(v,100,100) && !strcmp(v->string,"V")) led->V=v->valueint;
        else if (in_range(v,1,255) && !strcmp(v->string,"speed")) led->speed=v->valueint;
        else return false;
    }
    return true;
}

static esp_err_t led_api(httpd_req_t *req)
{
    if(req->method!=HTTP_GET && !approved(req))return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Unlock editing");
    uint32_t revision=profile_revision();
    if(req->method==HTTP_POST && !matches_revision(req,revision))return revision_conflict(req);
    rgb_mode_t led;
    if (nvs_load_led_mode(&led)!=ESP_OK) return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"LED read failed");
    bool queued=true;
    if (req->method == HTTP_POST) {
        cJSON *obj=read_object(req,512);
        bool ok=merge_led(obj,&led);
        cJSON_Delete(obj);
        if (!ok) return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Invalid LED settings");
        const bool preview=!strcmp(req->uri,"/api/led/preview");
        if (!preview) {
            esp_err_t e=profile_led_at(led,revision);
            if(e==ESP_ERR_INVALID_STATE)return revision_conflict(req);
            if(e!=ESP_OK)return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"LED save failed");
        }
        queued=rgb_publish(&led,preview);
        if (preview) {
            if (!queued) return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Lighting busy");
            httpd_resp_set_type(req,"application/json");
            return httpd_resp_sendstr(req,"{\"lightingQueued\":true,\"saved\":false}");
        }
    }
    cJSON *o=cJSON_CreateObject();
    if(req->method==HTTP_POST)cJSON_AddBoolToObject(o,"lightingQueued",queued);
    cJSON_AddNumberToObject(o,"mode",led.mode);
    cJSON_AddNumberToObject(o,"brightness",led.brightness);
    cJSON_AddNumberToObject(o,"H",led.H);
    cJSON_AddNumberToObject(o,"S",led.S);
    cJSON_AddNumberToObject(o,"V",led.V);
    cJSON_AddNumberToObject(o,"speed",led.speed);
    char hex[COLOR_HEX_LEN];
    color_to_hex((dd_key_color_t){led.rgb[0],led.rgb[1],led.rgb[2]},hex);
    cJSON_AddStringToObject(o,"color",hex);
    int rgb[]={led.rgb[0],led.rgb[1],led.rgb[2]};
    cJSON_AddItemToObject(o,"rgb",cJSON_CreateIntArray(rgb,3));
    if(req->method==HTTP_GET){
        cJSON *bank=cJSON_AddArrayToObject(o,"effects");
        for(unsigned i=0;i<DD_EFFECTS;i++){
            rgb_mode_t v;
            if(profile_effect(i,&v)!=ESP_OK)continue;
            cJSON *item=cJSON_CreateObject();
            cJSON_AddItemToArray(bank,item);
            cJSON_AddNumberToObject(item,"mode",i);
            cJSON_AddNumberToObject(item,"brightness",v.brightness);
            cJSON_AddNumberToObject(item,"speed",v.speed);
            cJSON_AddNumberToObject(item,"S",v.S);
            color_to_hex((dd_key_color_t){v.rgb[0],v.rgb[1],v.rgb[2]},hex);
            cJSON_AddStringToObject(item,"color",hex);
        }
    }
    return respond_json(req,o);
}

static esp_err_t proximity_api(httpd_req_t *req)
{
    if(req->method!=HTTP_GET && !approved(req))return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Unlock editing");
    bool enabled;
    uint8_t threshold;
    proximity_wake_get(&enabled,&threshold);
    if (req->method==HTTP_POST) {
        cJSON *obj=read_object(req,256);
        cJSON *en=cJSON_GetObjectItem(obj,"enabled");
        cJSON *th=cJSON_GetObjectItem(obj,"threshold");
        bool ok=(en||th) && (!en||cJSON_IsBool(en)) && (!th||in_range(th,5,40));
        cJSON *timer=cJSON_GetObjectItem(obj,"timeout");
        int seconds=timer?timer->valueint:0;
        if(timer)ok=(!en||cJSON_IsBool(en))&&(!th||in_range(th,5,40))&&
            in_range(timer,0,1800)&&(seconds==0||seconds==30||seconds==60||seconds==600||seconds==1800);
        bool set_timer=timer!=NULL;
        if (en) enabled=cJSON_IsTrue(en);
        if (th) threshold=th->valueint;
        cJSON_Delete(obj);
        if (!ok) return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Invalid proximity settings");
        dd_profile *p=profile_copy();
        if(!p)return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Memory");
        p->enabled=enabled;p->threshold=threshold;
        if(set_timer)p->timeout=seconds;
        esp_err_t result=profile_write(req,p);
        free(p);
        if(result==ESP_ERR_INVALID_STATE)return revision_conflict(req);
        if(result!=ESP_OK)return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Save failed");
        if(set_timer)screensaver_set_timeout_sec(seconds);
        proximity_wake_set(enabled,threshold);
    }
    cJSON *o=cJSON_CreateObject();
    cJSON_AddBoolToObject(o,"supported",true);
    cJSON_AddBoolToObject(o,"enabled",enabled);
    cJSON_AddNumberToObject(o,"threshold",threshold);
    cJSON_AddNumberToObject(o,"min",5);
    cJSON_AddNumberToObject(o,"max",40);
    cJSON_AddNumberToObject(o,"noise_floor",9);
    cJSON_AddNumberToObject(o,"hand_near",12);
    cJSON_AddBoolToObject(o,"timeoutEditable",true);
    cJSON_AddNumberToObject(o,"timeout",screensaver_get_timeout_sec());
    cJSON_AddBoolToObject(o,"blanked",screensaver_is_blanked());
    return respond_json(req,o);
}

static bool parse_vector(cJSON *a,uint16_t *out,size_t size)
{
    if ((!cJSON_IsObject(a) && !cJSON_IsArray(a))||cJSON_GetArraySize(a)!=size) return false;
    for (size_t i=0;i<size;++i) {
        cJSON *k=cJSON_IsArray(a) ? cJSON_GetArrayItem(a,i) :
            cJSON_GetObjectItemCaseSensitive(a,size==ENCODER_SIZE ? encoder_items_names[i] : gesture_items_names[i]);
        if (!in_range(k,0,65535)) return false;
        out[i]=k->valueint;
    }
    return true;
}

static bool parse_layer(cJSON *obj, dd_layer *l, bool create)
{
    cJSON *name=cJSON_GetObjectItem(obj,"name");
    cJSON *uuid=cJSON_GetObjectItem(obj,"uuid");
    if (!cJSON_IsString(name)||!name->valuestring[0]||strlen(name->valuestring)>=sizeof(l->name)) return false;
    strcpy(l->name,name->valuestring);
    if (create && (!uuid || cJSON_IsNull(uuid) || (cJSON_IsString(uuid)&&!uuid->valuestring[0]))) {
        uuid_t id; uuid_generate(id); short_uuid_unparse(id,l->uuid_str);
    } else {
        if (!cJSON_IsString(uuid)||!uuid->valuestring[0]||strlen(uuid->valuestring)>=sizeof(l->uuid_str)) return false;
        strcpy(l->uuid_str,uuid->valuestring);
    }
    if(!cJSON_IsBool(cJSON_GetObjectItem(obj,"active")))return false;
    l->active=cJSON_IsTrue(cJSON_GetObjectItem(obj,"active"));
    for(int r=0;r<ROWS;++r) {
        char field[]="row0"; field[3]+=r;
        cJSON *row=cJSON_GetObjectItem(obj,field);
        if (!cJSON_IsArray(row)||cJSON_GetArraySize(row)!=COLS) return false;
        for(int c=0;c<COLS;++c) {
            cJSON *key=cJSON_GetArrayItem(row,c);
            cJSON *label=cJSON_GetObjectItem(key,"name"), *code=cJSON_GetObjectItem(key,"key_code");
            if(!cJSON_IsString(label)||strlen(label->valuestring)>=sizeof(l->key_map_names[r][c])||!in_range(code,0,65535)) return false;
            strcpy(l->key_map_names[r][c],label->valuestring);
            l->key_map[r][c]=code->valueint;
        }
    }
    return parse_vector(cJSON_GetObjectItem(obj,"left_encoder_map"),l->left_encoder_map,ENCODER_SIZE)
        && parse_vector(cJSON_GetObjectItem(obj,"right_encoder_map"),l->right_encoder_map,ENCODER_SIZE)
        && parse_vector(cJSON_GetObjectItem(obj,"gesture_map"),l->gesture_map,GESTURE_SIZE);
}

// Resolve every imported macro against this exact profile snapshot. A later
// change to the macro bank invalidates the revision at commit time.
static bool check_shared_layer(cJSON *obj,const dd_profile *p,const dd_layer *l)
{
    cJSON *uuid=cJSON_GetObjectItem(obj,"uuid");
    cJSON *deps=cJSON_GetObjectItem(obj,"dependencies");
    bool needed[DD_LIMIT_MACRO]={0};
    if(!in_range(cJSON_GetObjectItem(obj,"share"),1,1) ||
       !cJSON_IsString(uuid) || *uuid->valuestring || !cJSON_IsArray(deps) ||
       !dd_share_dependencies(p,l,needed))return false;
    cJSON *dep;
    cJSON_ArrayForEach(dep,deps){
        cJSON *id=cJSON_GetObjectItem(dep,"id");
        cJSON *keys=cJSON_GetObjectItem(dep,"key");
        if(!in_range(id,MACRO_BASE_VAL,MACRO_HOLD_MAX_VAL) || !cJSON_IsArray(keys))return false;
        int i=0;
        while(i<p->macros && p->macro[i].keycode!=id->valueint)i++;
        if(i==p->macros || !needed[i] || cJSON_GetArraySize(keys)!=p->macro[i].length)return false;
        needed[i]=false;
        for(int j=0;j<p->macro[i].length;j++){
            int usage=p->macro[i].key[j];
            if(!in_range(cJSON_GetArrayItem(keys,j),usage,usage))return false;
        }
    }
    for(int i=0;i<p->macros;i++)if(needed[i])return false;
    return true;
}

static esp_err_t save_layer_api(httpd_req_t *req)
{
    if(req->method!=HTTP_GET && !approved(req))return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Unlock editing");
    cJSON *obj=read_object(req,8192);
    bool create=req->method==HTTP_POST;
    dd_layer l={0};
    if (!obj||!parse_layer(obj,&l,create)||(create && nvs_get_layer_lst().size>=MAX_LAYER)) {
        cJSON_Delete(obj);
        return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Invalid or incomplete layer");
    }
    dd_palette p;
    palette_load(l.uuid_str,&p);
    cJSON *color=cJSON_GetObjectItem(obj,"layer_color");
    dd_key_color_t check;
    bool shared=cJSON_HasObjectItem(obj,"share");
    bool valid=(!color&&!shared)||(cJSON_IsString(color)&&hex_to_color(color->valuestring,&check));
    for(int r=0;r<ROWS;r++){
        char field[]="row0";field[3]+=r;
        cJSON *key;
        cJSON_ArrayForEach(key,cJSON_GetObjectItem(obj,field)){
            color=cJSON_GetObjectItem(key,"color");
            if((shared||color) && (!cJSON_IsString(color)||!hex_to_color(color->valuestring,&check)))valid=false;
        }
    }
    if(!valid){cJSON_Delete(obj);return bad_input(req);}
    fill_layer_colors(obj,&p);
    dd_profile *data=profile_copy();
    if(!data){cJSON_Delete(obj);return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Memory");}
    valid=!shared || (create && check_shared_layer(obj,data,&l));
    cJSON *source=cJSON_GetObjectItemCaseSensitive(obj,"duplicate");
    int from=cJSON_IsString(source)?dd_find(data,source->valuestring):-1;
    if(source && (!create || shared || from<0))valid=false;
    cJSON_Delete(obj);
    if(!valid || !dd_edit(data,&l,&p,create)){free(data);return bad_input(req);}
    if(from>=0)dd_display_create(&data->display,data->count-1,from);
    esp_err_t result=profile_write(req,data);
    free(data);
    return apply_result(req,result,l.uuid_str);
}
