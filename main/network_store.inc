// All saves use one NVS key. NVS provides power-loss protection for one
// blob update, unlike a sequence of writes to separate ssid and pass keys.
static bool load_saved(dd_saved *list, char *hostname)
{
    nvs_handle_t h;
    *list=(dd_saved){.version=1};
    strcpy(hostname,"deepdeck");
    if (nvs_open("wifiCreds",NVS_READONLY,&h)!=ESP_OK) return false;
    size_t size=DD_HOST_LABEL+1;
    if (nvs_get_str(h,"hostname",hostname,&size)!=ESP_OK || !dd_hostname_valid(hostname))
        strcpy(hostname,"deepdeck");
    size=sizeof *list;
    esp_err_t err=nvs_get_blob(h,"saved",list,&size);
    if (err==ESP_ERR_NVS_NOT_FOUND) {
        // Read the previous firmware's single saved pair without rewriting it.
        dd_network *first=list->items;
        size=sizeof first->name;
        err=nvs_get_str(h,"ssid",first->name,&size);
        size=sizeof first->pass;
        if (err==ESP_OK) err=nvs_get_str(h,"pass",first->pass,&size);
        if (err==ESP_OK) list->count=1;
    } else if (size!=sizeof *list) err=ESP_FAIL;
    nvs_close(h);
    if (err!=ESP_OK || !dd_saved_valid(list)) *list=(dd_saved){.version=1};
    return list->count>0;
}

static bool store_saved(const dd_saved *list)
{
    nvs_handle_t h;
    if (!dd_saved_valid(list) || nvs_open("wifiCreds",NVS_READWRITE,&h)!=ESP_OK) return false;
    bool ok = nvs_set_blob(h,"saved",list,sizeof *list)==ESP_OK && nvs_commit(h)==ESP_OK;
    if (ok) {
        // Only discard the old pair once its replacement is durable.
        esp_err_t a=nvs_erase_key(h,"ssid"), b=nvs_erase_key(h,"pass");
        if (a==ESP_OK || b==ESP_OK) nvs_commit(h);
    }
    nvs_close(h);
    return ok;
}
