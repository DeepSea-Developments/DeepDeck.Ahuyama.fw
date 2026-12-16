// Store only color data. No changes to existing layer or macro records.
#define PALETTE_BYTES offsetof(dd_palette, key_map)
static portMUX_TYPE palette_mux = portMUX_INITIALIZER_UNLOCKED;
static dd_palette visible_colors[MAX_LAYER];

void palette_load(const char *uuid, dd_palette *p)
{
    *p = (dd_palette){ .layer_color = {0,40,120} };
    nvs_handle_t h;
    if (uuid && *uuid && nvs_open("dd_colors_v1", NVS_READONLY, &h)==ESP_OK) {
        dd_palette saved = {0};
        size_t size = PALETTE_BYTES;
        if (nvs_get_blob(h, uuid, &saved, &size)==ESP_OK && size==PALETTE_BYTES)
            *p = saved;
        nvs_close(h);
    }
}

void palette_for_index(uint8_t index, dd_palette *p)
{
    portENTER_CRITICAL(&palette_mux);
    *p = visible_colors[index < MAX_LAYER ? index : 0];
    portEXIT_CRITICAL(&palette_mux);
}

// Only called at startup or on the HTTP server thread. The LED task sees copies.
void palette_refresh(void)
{
    dd_layer_lst_t layers = nvs_get_layer_lst();
    for (int i=0; i<layers.size && i<MAX_LAYER; ++i) {
        dd_palette p;
        palette_load(layers.item[i].uuid_str, &p);
        for (int r=0;r<MATRIX_ROWS;++r)
            for (int c=0;c<MATRIX_COLS;++c)
                p.key_map[r][c] = layers.item[i].key_map[r][c] != 0;
        portENTER_CRITICAL(&palette_mux);
        visible_colors[i]=p;
        portEXIT_CRITICAL(&palette_mux);
    }
}

esp_err_t palette_save(const char *uuid, const dd_palette *p)
{
    nvs_handle_t h;
    esp_err_t e=nvs_open("dd_colors_v1", NVS_READWRITE, &h);
    if (e!=ESP_OK) return e;
    e = p ? nvs_set_blob(h,uuid,p,PALETTE_BYTES) : nvs_erase_key(h,uuid);
    if (e==ESP_OK) e=nvs_commit(h);
    nvs_close(h);
    return e;
}
