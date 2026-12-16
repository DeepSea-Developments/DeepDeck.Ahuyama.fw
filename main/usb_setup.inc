// For the temporary USB setup build only. UART0, local console, no echo.
// Read a length-delimited SSID and passphrase during a bounded startup window.
{
    uint8_t packet[4 + 31 + 63] = {0};
    size_t used = 0;
    printf("DD USB setup\n");
    fflush(stdout);
    int64_t end = esp_timer_get_time() + 7000000;
    while (esp_timer_get_time() < end && used < sizeof(packet))
    {
        int ch = fgetc(stdin);
        if (ch == EOF)
        {
            clearerr(stdin);
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }
        packet[used++] = (uint8_t)ch;
        if (used < 4) continue;
        size_t a = packet[2], b = packet[3];
        if (packet[0] != 'D' || packet[1] != 'D' || !a || a > 31 || b < 8 || b > 63)
            break;
        if (used == 4 + a + b)
        {
            char ssid[32] = {0}, pass[64] = {0};
            memcpy(ssid, packet + 4, a);
            memcpy(pass, packet + 4 + a, b);
            nvs_handle_t h;
            esp_err_t result = nvs_open("wifiCreds", NVS_READWRITE, &h);
            if (result == ESP_OK)
            {
                result = nvs_set_str(h, "ssid", ssid);
                if (result == ESP_OK) result = nvs_set_str(h, "pass", pass);
                if (result == ESP_OK) result = nvs_commit(h);
                nvs_close(h);
            }
            printf("DD USB stored %d\n", result);
            memset(pass, 0, sizeof(pass));
            break;
        }
    }
    memset(packet, 0, sizeof(packet));
}
