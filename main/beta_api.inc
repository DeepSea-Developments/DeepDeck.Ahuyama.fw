// Web #10/#11 wire format, adapted to the v0.6.1 list and queue interfaces.
// Apply only fields the editor actually sent. Preserve the original layer ABI.
#include "colors.inc"
#include "deepdeck_tasks.h"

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

static bool merge_led(cJSON *obj, rgb_mode_t *led)
{
    if (!obj || !obj->child) return false;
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
        else if ((in_range(v,0,5)||in_range(v,8,9)) && !strcmp(v->string,"mode")) led->mode=v->valueint;
        else if (in_range(v,0,255) && !strcmp(v->string,"H")) led->H=v->valueint;
        else if (in_range(v,0,100) && !strcmp(v->string,"S")) led->S=v->valueint;
        else if (in_range(v,0,100) && !strcmp(v->string,"V")) led->V=v->valueint;
        else if (in_range(v,1,255) && !strcmp(v->string,"speed")) led->speed=v->valueint;
        else return false;
    }
    return true;
}

static esp_err_t led_api(httpd_req_t *req)
{
    httpd_resp_set_hdr(req,"Access-Control-Allow-Origin","*");
    rgb_mode_t led;
    if (nvs_load_led_mode(&led)!=ESP_OK) return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"LED read failed");
    if (req->method == HTTP_POST) {
        cJSON *obj=read_object(req,512);
        bool ok=merge_led(obj,&led);
        cJSON_Delete(obj);
        if (!ok) return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Invalid LED settings");
        if (nvs_save_led_mode(led)!=ESP_OK || !keyled_q || !xQueueSend(keyled_q,&led,pdMS_TO_TICKS(80)))
            return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"LED apply failed");
    }
    cJSON *o=cJSON_CreateObject();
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
    return respond_json(req,o);
}

static esp_err_t proximity_api(httpd_req_t *req)
{
    httpd_resp_set_hdr(req,"Access-Control-Allow-Origin","*");
    bool enabled;
    uint8_t threshold;
    proximity_wake_get(&enabled,&threshold);
    if (req->method==HTTP_POST) {
        cJSON *obj=read_object(req,256);
        cJSON *en=cJSON_GetObjectItem(obj,"enabled");
        cJSON *th=cJSON_GetObjectItem(obj,"threshold");
        bool ok=(en||th) && (!en||cJSON_IsBool(en)) && (!th||in_range(th,5,40));
        if (en) enabled=cJSON_IsTrue(en);
        if (th) threshold=th->valueint;
        cJSON_Delete(obj);
        if (!ok) return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Invalid proximity settings");
        if (nvs_save_proximity_wake(enabled,threshold)!=ESP_OK)
            return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Save failed");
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

static esp_err_t save_layer_api(httpd_req_t *req)
{
    httpd_resp_set_hdr(req,"Access-Control-Allow-Origin","*");
    cJSON *obj=read_object(req,8192);
    bool create=req->method==HTTP_POST;
    dd_layer l={0};
    if (!obj||!parse_layer(obj,&l,create)||(create && nvs_get_layer_lst().size>=MAX_LAYER)) {
        cJSON_Delete(obj);
        return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Invalid or incomplete layer");
    }
    dd_palette p;
    palette_load(l.uuid_str,&p);
    dd_palette previous=p;
    fill_layer_colors(obj,&p);
    cJSON_Delete(obj);
    esp_err_t result=create?nvs_create_layer(l):nvs_update_layer(l);
    if(result!=ESP_OK) return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Layer save failed");
    if(memcmp(&p,&previous,sizeof(p)) && palette_save(l.uuid_str,&p)!=ESP_OK)
        return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Layer saved but colors failed");
    palette_refresh();
    rgb_mode_t mode;
    nvs_load_led_mode(&mode);
    xQueueSend(keyled_q,&mode,pdMS_TO_TICKS(80));
    xQueueSend(layer_recieve_q,&current_layout,0);
    cJSON *o=cJSON_CreateObject();
    cJSON_AddStringToObject(o,"uuid",l.uuid_str);
    cJSON_AddBoolToObject(o,"saved",true);
    return respond_json(req,o);
}
