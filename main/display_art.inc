// A single NVS blob is CRC-protected and replaced atomically. No need for
// a second profile-sized allocation, an image decoder or a filesystem.
bool display_art_read(uint8_t *bits)
{
    nvs_handle_t h;
    if(nvs_open("dd_display",NVS_READONLY,&h)!=ESP_OK)return false;
    size_t size=DD_OLED_BYTES;
    esp_err_t result=nvs_get_blob(h,"startup",bits,&size);
    nvs_close(h);
    return result==ESP_OK && size==DD_OLED_BYTES && dd_art_visible(bits);
}
esp_err_t display_art_write(const uint8_t *bits)
{
    if(bits && !dd_art_visible(bits))return ESP_ERR_INVALID_ARG;
    nvs_handle_t h;
    esp_err_t e=nvs_open("dd_display",NVS_READWRITE,&h);
    if(e!=ESP_OK)return e;
    e=bits?nvs_set_blob(h,"startup",bits,DD_OLED_BYTES):nvs_erase_key(h,"startup");
    if(!bits && e==ESP_ERR_NVS_NOT_FOUND)e=ESP_OK;
    if(e==ESP_OK)e=nvs_commit(h);
    nvs_close(h);
    return e;
}
