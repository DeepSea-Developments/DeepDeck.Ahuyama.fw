// Store only color data. No changes to existing layer or macro records.
#define PALETTE_BYTES offsetof(dd_palette, key_map)
static void legacy_palette(const char *uuid, dd_palette *p)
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
