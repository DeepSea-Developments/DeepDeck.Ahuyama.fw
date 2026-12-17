static esp_err_t bad_input(httpd_req_t *req)
{
    return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Check the profile, key codes and label lengths");
}
#include "mbedtls/base64.h"
#define PROGRAM_B64 (4*((DD_PROGRAM_BYTES+2)/3))

// One coherent snapshot, no lock during network I/O. Build one row at a
// time rather than allocating a cJSON object for every key in all 40 slots.
static esp_err_t macro_list(httpd_req_t *req,const dd_profile *p)
{
    char row[PROGRAM_B64+256];
    httpd_resp_set_type(req,"application/json");
    snprintf(row,sizeof row,"{\"limits\":{\"slots\":%d,\"keys\":%d,\"nameBytes\":%d,"
        "\"minId\":%d,\"maxId\":%d,\"programBytes\":%d,\"steps\":%d,\"maxDelay\":%d,"
        "\"totalDelay\":%d},\"macros\":[",DD_LIMIT_MACRO,MACRO_LEN,USER_MACRO_NAME_LEN-1,
        MACRO_BASE_VAL,MACRO_HOLD_MAX_VAL,DD_PROGRAM_BYTES,DD_PROGRAM_STEPS,DD_DELAY_MAX,DD_DELAY_TOTAL);
    if(httpd_resp_sendstr_chunk(req,row)!=ESP_OK)return ESP_FAIL;
    for(unsigned i=0;i<p->macros;i++){
        const dd_saved_macro *m=p->macro+i;
        cJSON *name=cJSON_CreateString(m->name);
        char quoted[USER_MACRO_NAME_LEN*6+8];
        bool ok=name && cJSON_PrintPreallocated(name,quoted,sizeof quoted,false);
        cJSON_Delete(name);
        if(!ok)return ESP_FAIL;
        int pos=snprintf(row,sizeof row,"%s{\"name\":%s,\"keycode\":%u,\"key\":[",i?",":"",quoted,(unsigned)m->keycode);
        for(unsigned j=0;j<m->length;j++)
            pos+=snprintf(row+pos,sizeof row-pos,"%s%u",j?",":"",(unsigned)m->key[j]);
        unsigned n=dd_program_size(p,i);
        if(n){
            pos+=snprintf(row+pos,sizeof row-pos,"],\"program\":\"");
            size_t len=0;
            if(mbedtls_base64_encode((unsigned char*)row+pos,sizeof row-pos-2,&len,
                p->programs.data+dd_program_offset(&p->programs,i),n))return ESP_FAIL;
            pos+=len;
        }
        strcpy(row+pos,n?"\"}":"]}");
        if(httpd_resp_sendstr_chunk(req,row)!=ESP_OK)return ESP_FAIL;
    }
    if(httpd_resp_sendstr_chunk(req,"]}")!=ESP_OK)return ESP_FAIL;
    return httpd_resp_send_chunk(req,NULL,0);
}

static bool macro_update(dd_profile *p,const cJSON *obj,bool create)
{
    cJSON *id=cJSON_GetObjectItemCaseSensitive(obj,"keycode");
    if(!in_range(id,MACRO_BASE_VAL,MACRO_HOLD_MAX_VAL))return false;
    unsigned i=0;
    while(i<p->macros && p->macro[i].keycode!=id->valueint)i++;
    if(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(obj,"remove")))return !create && dd_remove_macro(p,i);
    if(create && i==p->macros && i<DD_LIMIT_MACRO)p->macros++;
    else if(create || i==p->macros)return false;
    cJSON *name=cJSON_GetObjectItemCaseSensitive(obj,"name");
    cJSON *codes=cJSON_GetObjectItemCaseSensitive(obj,"key");
    cJSON *program=cJSON_GetObjectItemCaseSensitive(obj,"program");
    dd_saved_macro m={0};
    if(!cJSON_IsString(name)||!name->valuestring[0]||strlen(name->valuestring)>=sizeof m.name ||
       !cJSON_IsArray(codes))return false;
    strcpy(m.name,name->valuestring);m.keycode=id->valueint;
    cJSON *it;
    cJSON_ArrayForEach(it,codes){
        if(!in_range(it,0,255))return false;
        if(!it->next && !it->valueint)break;
        if(!dd_usage(it->valueint)||m.length>=MACRO_LEN)return false;
        m.key[m.length++]=it->valueint;
    }
    // Legacy clients cannot accidentally erase an existing sequence.
    if(program){
        uint8_t data[DD_PROGRAM_BYTES];
        size_t n=0;
        if(!cJSON_IsString(program))return false;
        const unsigned char *encoded=(unsigned char*)program->valuestring;
        size_t len=strlen(program->valuestring);
        if(len && (m.length || len%4 || len>PROGRAM_B64 ||
            mbedtls_base64_decode(data,sizeof data,&n,encoded,len) || !n))return false;
        if(!dd_program_set(&p->programs,i,data,n))return false;
    }else if(dd_program_size(p,i))return false;
    p->macro[i]=m;
    return true;
}

static esp_err_t macro_api(httpd_req_t *req)
{
    dd_profile *p=profile_copy();
    if(!p)return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Memory");
    if(req->method==HTTP_GET){
        esp_err_t e=macro_list(req,p);
        free(p);return e;
    }
    cJSON *obj=read_object(req,PROGRAM_B64+384);
    bool ok=obj && macro_update(p,obj,req->method==HTTP_POST);
    cJSON_Delete(obj);
    esp_err_t e=ok?profile_write(req,p):ESP_ERR_INVALID_ARG;
    free(p);
    return apply_result(req,e,NULL);
}

static esp_err_t layer_names(httpd_req_t *req)
{
    dd_layer_lst_t list=nvs_get_layer_lst();
    cJSON *o=cJSON_CreateObject(),*data=cJSON_AddArrayToObject(o,"data");
    cJSON_AddNumberToObject(o,"limit",MAX_LAYER);
    cJSON_AddNumberToObject(o,"share",1);
    cJSON_AddNumberToObject(o,"nameBytes",MAX_LAYOUT_NAME_LENGTH-1);
    for(size_t i=0;i<list.size;i++){
        dd_layer *l=list.item+i;
        cJSON *row=cJSON_CreateObject();
        cJSON_AddItemToArray(data,row);
        cJSON_AddStringToObject(row,"name",l->name);
        cJSON_AddNumberToObject(row,"pos",i);
        cJSON_AddBoolToObject(row,"active",l->active);
        cJSON_AddStringToObject(row,"uuid",l->uuid_str);
    }
    return respond_json(req,o);
}
static esp_err_t manage_layer_api(httpd_req_t *req)
{
    cJSON *obj=read_object(req,192);
    const char *op=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(obj,"op"));
    const char *id=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(obj,"uuid"));
    cJSON *to=cJSON_GetObjectItemCaseSensitive(obj,"to");
    if(!op || !id || !id[0] || strlen(id)>=SHORT_UUID_STR_LEN)goto bad;
    if(!strcmp(op,"switch")){
        if(!profile_switch(id))goto bad;
        cJSON_Delete(obj);
        keyboard_config();
        if(layer_recieve_q)xQueueSend(layer_recieve_q,&current_layout,0);
        return health_api(req);
    }
    bool move=!strcmp(op,"move");
    if(move ? !in_range(to,0,MAX_LAYER-1) : strcmp(op,"delete")!=0)goto bad;
    dd_profile *p=profile_copy();
    if(!p){cJSON_Delete(obj);return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Memory");}
    bool ok=move ? dd_move(p,id,to->valueint) : dd_remove(p,id);
    cJSON_Delete(obj);
    esp_err_t e=ok ? profile_write(req,p) : ESP_ERR_INVALID_ARG;
    free(p);
    return apply_result(req,e,NULL);
bad:
    cJSON_Delete(obj);
    return bad_input(req);
}
static esp_err_t layer_api(httpd_req_t *req)
{
    char query[64],id[SHORT_UUID_STR_LEN];
    if(httpd_req_get_url_query_str(req,query,sizeof query)!=ESP_OK ||
       httpd_query_key_value(query,"uuid",id,sizeof id)!=ESP_OK)return bad_input(req);
    if(req->method==HTTP_DELETE){
        if(!approved(req))return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Unlock editing");
        dd_profile *p=profile_copy();
        if(!p)return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Memory");
        esp_err_t e=dd_remove(p,id)?profile_write(req,p):ESP_ERR_INVALID_ARG;
        free(p);return apply_result(req,e,NULL);
    }
    dd_layer_lst_t list=nvs_get_layer_lst();
    size_t i=0;
    while(i<list.size && strcmp(id,list.item[i].uuid_str))i++;
    if(i>=list.size)return bad_input(req);
    dd_layer *l=list.item+i;
    dd_palette colors;
    palette_for_index(i,&colors);
    cJSON *o=cJSON_CreateObject();
    char hex[COLOR_HEX_LEN];
    cJSON_AddStringToObject(o,"name",l->name);
    cJSON_AddBoolToObject(o,"active",l->active);
    color_to_hex(colors.layer_color,hex);
    cJSON_AddStringToObject(o,"layer_color",hex);
    for(int r=0;r<ROWS;r++){
        char field[]="row0";field[3]+=r;
        cJSON *row=cJSON_AddArrayToObject(o,field);
        for(int c=0;c<COLS;c++){
            cJSON *key=cJSON_CreateObject();
            cJSON_AddItemToArray(row,key);
            cJSON_AddStringToObject(key,"name",l->key_map_names[r][c]);
            cJSON_AddNumberToObject(key,"key_code",l->key_map[r][c]);
            color_to_hex(colors.key_map_colors[r][c],hex);
            cJSON_AddStringToObject(key,"color",hex);
        }
    }
    cJSON *a=cJSON_AddObjectToObject(o,"left_encoder_map"),*b=cJSON_AddObjectToObject(o,"right_encoder_map");
    for(int k=0;k<ENCODER_SIZE;k++){
        cJSON_AddNumberToObject(a,encoder_items_names[k],l->left_encoder_map[k]);
        cJSON_AddNumberToObject(b,encoder_items_names[k],l->right_encoder_map[k]);
    }
    cJSON *g=cJSON_AddObjectToObject(o,"gesture_map");
    for(int k=0;k<GESTURE_SIZE;k++)cJSON_AddNumberToObject(g,gesture_items_names[k],l->gesture_map[k]);
    return respond_json(req,o);
}
