// Registered via private_api, including initial setup. Never echo the payload.
static esp_err_t connect_url_handler(httpd_req_t *req)
{
    cJSON *obj=read_object(req,383);
    cJSON *name=cJSON_GetObjectItemCaseSensitive(obj,"ssid");
    cJSON *pass=cJSON_GetObjectItemCaseSensitive(obj,"pass");
    bool ok=cJSON_IsString(name) && (!pass || cJSON_IsString(pass)) &&
            dd_wifi_try(name->valuestring,pass ? pass->valuestring : NULL);
    if (cJSON_IsString(pass)) memset(pass->valuestring,0,strlen(pass->valuestring));
    cJSON_Delete(obj);
    if (!ok) return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Check network settings and available slots");
    httpd_resp_set_type(req,"application/json");
    return httpd_resp_sendstr(req,"{\"testing\":true}");
}

static esp_err_t networks_api(httpd_req_t *req)
{
    dd_setup_activity();
    if (req->method==HTTP_GET) {
        cJSON *o=cJSON_CreateObject();
        dd_wifi_info(o);
        return respond_json(req,o);
    }
    cJSON *obj=read_object(req,256);
    cJSON *action=cJSON_GetObjectItemCaseSensitive(obj,"action");
    cJSON *name=cJSON_GetObjectItemCaseSensitive(obj,"ssid");
    cJSON *host=cJSON_GetObjectItemCaseSensitive(obj,"hostname");
    bool switching=false, ok=false;
    const char *error="Check network settings or retry when idle";
    if (cJSON_IsString(action)) {
        if (!strcmp(action->valuestring,"scan")) ok=dd_wifi_scan();
        else if (!strcmp(action->valuestring,"active")) ok=dd_setup_active();
        else if (!strcmp(action->valuestring,"stop") &&
                 cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(obj,"confirm")))
            ok=dd_setup_control(false);
        else if (!strcmp(action->valuestring,"forget") && cJSON_IsString(name) &&
                 cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(obj,"confirm")))
            ok=dd_wifi_forget(name->valuestring,&switching);
        else if (!strcmp(action->valuestring,"rename") && cJSON_IsString(host)) {
            if (!dd_hostname_valid(host->valuestring))
                error="Use 1-16 lowercase letters, digits or internal hyphens, with at least one letter";
            else ok=dd_wifi_rename(host->valuestring);
        }
    }
    cJSON_Delete(obj);
    if (!ok) return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,error);
    httpd_resp_set_type(req,"application/json");
    return httpd_resp_sendstr(req,switching ? "{\"ok\":true,\"switching\":true}" : "{\"ok\":true}");
}
