// Private /api/energy. A RAM preview expires independently of /api/led previews.
// All fields are required so an incomplete editor cannot reset another option.
static bool parse_energy(cJSON *obj,dd_energy_settings *out,bool *preview)
{
    cJSON *flag=cJSON_GetObjectItemCaseSensitive(obj,"highlight");
    cJSON *color=cJSON_GetObjectItemCaseSensitive(obj,"color");
    cJSON *fade=cJSON_GetObjectItemCaseSensitive(obj,"fadeMs");
    cJSON *dim=cJSON_GetObjectItemCaseSensitive(obj,"dimSeconds");
    cJSON *off=cJSON_GetObjectItemCaseSensitive(obj,"offSeconds");
    cJSON *level=cJSON_GetObjectItemCaseSensitive(obj,"dimPercent");
    cJSON *temp=cJSON_GetObjectItemCaseSensitive(obj,"preview");
    dd_key_color_t rgb;
    if(!obj || cJSON_GetArraySize(obj)!=(temp?7:6) || (temp && !cJSON_IsBool(temp)) ||
       !cJSON_IsBool(flag) || !cJSON_IsString(color) || strlen(color->valuestring)!=7 ||
       !hex_to_color(color->valuestring,&rgb) || !in_range(fade,100,3000) ||
       !in_range(dim,0,3600) || !in_range(off,0,3600) || !in_range(level,1,90))return false;
    *out=(dd_energy_settings){
        .fade_ms=fade->valueint,.dim_seconds=dim->valueint,.off_seconds=off->valueint,
        .dim_percent=level->valueint,.highlight=cJSON_IsTrue(flag),.color={rgb.r,rgb.g,rgb.b}
    };
    *preview=cJSON_IsTrue(temp);
    return dd_energy_valid(out);
}
static esp_err_t energy_api(httpd_req_t *req)
{
    dd_energy_settings v;
    uint32_t revision=profile_energy(&v);
    if(req->method==HTTP_POST){
        if(!matches_revision(req,revision))return revision_conflict(req);
        cJSON *obj=read_object(req,256);
        bool preview=false;
        bool ok=parse_energy(obj,&v,&preview);
        cJSON_Delete(obj);
        if(!ok)return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Check highlight and idle settings");
        if(!preview){
            esp_err_t result=profile_energy_at(v,revision);
            if(result==ESP_ERR_INVALID_STATE)return revision_conflict(req);
            if(result!=ESP_OK)return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Settings not saved");
        }
        rgb_energy_preview(preview?&v:NULL,revision);
    }
    cJSON *o=cJSON_CreateObject();
    char hex[COLOR_HEX_LEN];
    color_to_hex((dd_key_color_t){v.color[0],v.color[1],v.color[2]},hex);
    cJSON_AddBoolToObject(o,"highlight",v.highlight);
    cJSON_AddStringToObject(o,"color",hex);
    cJSON_AddNumberToObject(o,"fadeMs",v.fade_ms);
    cJSON_AddNumberToObject(o,"dimSeconds",v.dim_seconds);
    cJSON_AddNumberToObject(o,"offSeconds",v.off_seconds);
    cJSON_AddNumberToObject(o,"dimPercent",v.dim_percent);
    return respond_json(req,o);
}
