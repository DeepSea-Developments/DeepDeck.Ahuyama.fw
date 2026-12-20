// The RGB task owns the working effect bank. All producers use the two queues.
typedef struct {
    rgb_mode_t mode;
    int64_t expires;
    bool profile_sync;
    uint8_t slot, color[3];
} rgb_update_t;
static QueueHandle_t keyled_q;
static QueueHandle_t shortcut_q;
#define SHORTCUT_DEPTH 32

bool rgb_shortcuts_available(void)
{
    return keyled_q && shortcut_q;
}

void rgb_shortcut(uint16_t action)
{
    // Input tasks never wait for flash or touch animation state.
    if(shortcut_q && xQueueSend(shortcut_q,&action,0)!=pdPASS){
        // If flash stalls the RGB task, favor the newest direction.
        uint16_t oldest;
        xQueueReceive(shortcut_q,&oldest,0);
        xQueueSend(shortcut_q,&action,0);
    }
}

bool rgb_sync_profile(const rgb_mode_t *mode)
{
    // Profile operations also refresh the LEDs after unrelated mapping edits.
    const rgb_update_t update={.mode=*mode,.profile_sync=true};
    return keyled_q && xQueueOverwrite(keyled_q,&update)==pdPASS;
}

bool rgb_publish(const rgb_mode_t *mode, bool preview)
{
    // A deliberate edit in the menu or browser supersedes older detents.
    if(shortcut_q)xQueueReset(shortcut_q);
    const rgb_update_t update = {
        .mode = *mode,
        .expires = preview ? esp_timer_get_time() + 2500000LL : 0
    };
    return keyled_q && xQueueOverwrite(keyled_q, &update) == pdPASS;
}

bool rgb_preview_palette(const rgb_mode_t *mode,uint8_t slot,const uint8_t color[3])
{
    if(!slot || slot>17)return false;
    const rgb_update_t update={.mode=*mode,.expires=esp_timer_get_time()+2500000LL,
        .slot=slot,.color={color[0],color[1],color[2]}};
    return keyled_q && xQueueOverwrite(keyled_q,&update)==pdPASS;
}

static bool apply_shortcuts(rgb_update_t *next,bool changed,int64_t now)
{
    static dd_light_batch batch;
    // A queued profile refresh may predate our own completed save.
    if(changed && next->profile_sync)nvs_load_led_mode(&next->mode);
    if(changed && batch.due){
        if(next->profile_sync && profile_light_matches(&batch))
            next->mode=batch.bank[batch.mode];
        else batch.due=0;
    }
    uint16_t action;
    for(unsigned n=0;n<SHORTCUT_DEPTH && xQueueReceive(shortcut_q,&action,0)==pdPASS;n++){
        if(!batch.due)profile_light_begin(&batch);
        if(dd_light_step(&batch,action,dd_animated(batch.mode),now)){
            next->mode=batch.bank[batch.mode];
            next->expires=0;
            changed=true;
        }
    }
    if(batch.due && now>=batch.due){
        esp_err_t result=profile_light_commit(&batch);
        if(result==ESP_ERR_INVALID_STATE && profile_light_matches(&batch)){
            // Retry only if an unrelated profile write won the commit race.
            batch.due=now+600000;
        }else{
            batch.due=0;
            if(result!=ESP_OK){
                nvs_load_led_mode(&next->mode);
                next->expires=0;
                changed=true;
            }
        }
    }
    return changed;
}
