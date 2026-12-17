static esp_err_t bad_input(httpd_req_t *req)
{
    return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Check the profile, key codes and label lengths");
}
static esp_err_t macro_api(httpd_req_t *req)
{
    if(req->method==HTTP_GET){
        dd_macros_lst_t list=nvs_get_macros_lst();
        cJSON *o=cJSON_CreateObject(), *rows=cJSON_AddArrayToObject(o,"macros");
        cJSON *limits=cJSON_AddObjectToObject(o,"limits");
        cJSON_AddNumberToObject(limits,"slots",DD_LIMIT_MACRO);
        cJSON_AddNumberToObject(limits,"keys",MACRO_LEN);
        cJSON_AddNumberToObject(limits,"nameBytes",USER_MACRO_NAME_LEN-1);
        cJSON_AddNumberToObject(limits,"minId",MACRO_BASE_VAL);
        cJSON_AddNumberToObject(limits,"maxId",MACRO_HOLD_MAX_VAL);
        for(size_t i=0;i<list.size;i++){
            dd_macros *m=&list.item[i];
            cJSON *row=cJSON_CreateObject();
            cJSON_AddItemToArray(rows,row);
            cJSON_AddStringToObject(row,"name",m->name);
            cJSON_AddNumberToObject(row,"keycode",m->keycode);
            cJSON *keys=cJSON_AddArrayToObject(row,"key");
            for(unsigned k=0;k<m->key_len;k++)cJSON_AddItemToArray(keys,cJSON_CreateNumber(m->key[k]));
        }
        return respond_json(req,o);
    }
    if(!approved(req))return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Unlock editing");
    cJSON *obj=read_object(req,1024);
    cJSON *name=cJSON_GetObjectItem(obj,"name"),*id=cJSON_GetObjectItem(obj,"keycode");
    cJSON *codes=cJSON_GetObjectItem(obj,"key");
    dd_saved_macro m={0};
    if(!cJSON_IsString(name)||!name->valuestring[0]||strlen(name->valuestring)>=sizeof m.name ||
        !in_range(id,MACRO_BASE_VAL,MACRO_HOLD_MAX_VAL)||!cJSON_IsArray(codes))goto bad;
    strcpy(m.name,name->valuestring);m.keycode=id->valueint;
    cJSON *it;
    cJSON_ArrayForEach(it,codes){
        if(!in_range(it,0,255))goto bad;
        if(!it->next && !it->valueint)break;
        if(!dd_usage(it->valueint)||m.length>=MACRO_LEN)goto bad;
        m.key[m.length++]=it->valueint;
    }
    cJSON_Delete(obj);
    dd_profile *p=profile_copy();
    if(!p)return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Memory");
    int i=0;
    while(i<p->macros && p->macro[i].keycode!=m.keycode)i++;
    if(req->method==HTTP_POST && i==p->macros && i<DD_LIMIT_MACRO)p->macros++;
    else if(req->method!=HTTP_PUT || i==p->macros){free(p);return bad_input(req);}
    p->macro[i]=m;
    esp_err_t e=profile_write(req,p);free(p);
    return apply_result(req,e,NULL);
bad:
    cJSON_Delete(obj);return bad_input(req);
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
