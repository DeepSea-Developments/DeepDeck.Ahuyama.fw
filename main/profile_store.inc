#include <sys/lock.h>
#include "profile_core.h"
#include "light_shortcuts.h"

// Readers copy only the selected layer/chord. Writers never block input on flash.
static _lock_t profile_lock, writer_lock;
static dd_profile *live;
static dd_macros views[DD_LIMIT_MACRO];
static int slot=-1;
static bool recovery;
static uint32_t save_errors, wave_epoch;
uint32_t profile_waves(dd_wave_options *cfg)
{
    _lock_acquire(&profile_lock);
    if(cfg)*cfg=dd_wave_unpack(live->gestures);
    uint32_t epoch=wave_epoch;
    _lock_release(&profile_lock);
    return epoch;
}
static const char *keys[]={"a","b"};
static esp_err_t read_slot(int i,dd_profile *p)
{
    nvs_handle_t h;
    esp_err_t e=nvs_open("dd_profile",NVS_READONLY,&h);
    if(e!=ESP_OK) return e;
    size_t n=sizeof(*p);
    e=nvs_get_blob(h,keys[i],p,&n);
    nvs_close(h);
    if(e!=ESP_OK) return e;
    return dd_decode(p,n) ? ESP_OK : ESP_ERR_INVALID_CRC;
}
static void publish(dd_profile *p,int i)
{
    if(!p->behaviors[0]){
        seed_behaviors(p);
        dd_seal(p,p->generation);
    }
    _lock_acquire(&profile_lock);
    int selected=dd_pick(p,live ? live->layer[current_layout].uuid_str : "");
    if(!live) live=p;
    else *live=*p;
    current_layout=(uint8_t)selected;
    wave_epoch++;
    slot=i;
    dd_layer_list=(dd_layer_lst_t){live->layer,live->count};
    dd_macros_list=(dd_macros_lst_t){views,live->macros};
    for (int j=0;j<live->macros;j++) {
        dd_saved_macro *m=&live->macro[j];
        views[j].key=m->key;
        views[j].key_len=m->length;
        views[j].keycode=m->keycode;
        memcpy(views[j].name,m->name,sizeof m->name);
    }
    _lock_release(&profile_lock);
}
// Never hold the input lock across network I/O. If another writer publishes
// between chunks, abort the transfer instead of mixing generations.
bool profile_slice(uint32_t generation,size_t offset,void *dest,size_t length)
{
    if(offset>sizeof *live || length>sizeof *live-offset)return false;
    _lock_acquire(&profile_lock);
    bool valid=live->generation==generation;
    if(valid)memcpy(dest,(const char *)live+offset,length);
    _lock_release(&profile_lock);
    return valid;
}
dd_profile *profile_copy(void)
{
    dd_profile *p=malloc(sizeof(*p));
    if(p) {
        _lock_acquire(&profile_lock);
        *p=*live;
        _lock_release(&profile_lock);
    }
    return p;
}
uint32_t profile_behaviors(uint32_t previous,dd_behavior_bank *out,unsigned pos,uint16_t *code)
{
    _lock_acquire(&profile_lock);
    if(previous!=wave_epoch)memcpy(out,live->behaviors,sizeof *out);
    if(code)*code=live->layer[current_layout].key_map[pos/MATRIX_COLS][pos%MATRIX_COLS];
    uint32_t epoch=wave_epoch;
    _lock_release(&profile_lock);
    return epoch;
}
void profile_current(dd_layer *out)
{
    _lock_acquire(&profile_lock);
    *out=live->layer[current_layout];
    _lock_release(&profile_lock);
}
// Copy only the selected program. The caller owns it until playback ends.
unsigned profile_program_snapshot(uint16_t action,uint8_t **out)
{
    unsigned size=0;
    *out=NULL;
    _lock_acquire(&profile_lock);
    for(unsigned i=0;i<live->macros;i++)if(live->macro[i].keycode==action){
        size=dd_program_size(live,i);
        if(size){
            *out=malloc(size);
            if(*out)memcpy(*out,live->programs.data+dd_program_offset(&live->programs,i),size);
        }
        break;
    }
    _lock_release(&profile_lock);
    return size;
}
// Like a physical layer change, selection is volatile and does not consume undo.
bool profile_switch(const char *uuid)
{
    _lock_acquire(&profile_lock);
    int i=dd_find(live,uuid);
    bool ok=i>=0 && live->layer[i].active;
    if(ok && current_layout!=i){current_layout=(uint8_t)i;wave_epoch++;}
    _lock_release(&profile_lock);
    return ok;
}
void profile_step(int direction)
{
    _lock_acquire(&profile_lock);
    wave_epoch++;
    if (!direction) current_layout=dd_pick(live,"");
    else for(int i=0;i<live->count;i++){
        current_layout=(current_layout+live->count+direction)%live->count;
        if(live->layer[current_layout].active)break;
    }
    _lock_release(&profile_lock);
}
void profile_read_begin(void){_lock_acquire(&profile_lock);}
void profile_read_end(void){_lock_release(&profile_lock);}
uint32_t profile_revision(void){return live->generation;}
uint32_t profile_failures(void){return save_errors;}
bool profile_recovered(void){return recovery;}
static esp_err_t persist(dd_profile *p,int i)
{
    nvs_handle_t h;
    esp_err_t e=nvs_open("dd_profile",NVS_READWRITE,&h);
    if(e!=ESP_OK)return e;
    e=nvs_set_blob(h,keys[i],p,sizeof(*p));
    if(e==ESP_OK)e=nvs_commit(h);
    nvs_close(h);
    return e;
}
esp_err_t profile_commit(dd_profile *p)
{
    if(!p)return ESP_ERR_NO_MEM;
    _lock_acquire(&writer_lock);
    esp_err_t e=ESP_ERR_INVALID_STATE;
    if(p->generation==live->generation && p->generation<UINT32_MAX) {
        if(dd_empty_behaviors(p->behaviors))seed_behaviors(p);
        dd_seal(p,p->generation+1);
        e=ESP_ERR_INVALID_ARG;
        if(dd_valid(p)){
            int next=slot==0?1:0;
            e=persist(p,next);
            if(e==ESP_OK) publish(p,next);
            else save_errors++;
        }
    }
    _lock_release(&writer_lock);
    return e;
}
unsigned profile_display(dd_display_settings *out,dd_layer *selected)
{
    _lock_acquire(&profile_lock);
    unsigned i=current_layout;
    *out=live->display;
    if(selected)*selected=live->layer[i];
    _lock_release(&profile_lock);
    return i;
}
uint8_t profile_display_contrast(void)
{
    _lock_acquire(&profile_lock);
    uint8_t percent=dd_display_percent(&live->display);
    _lock_release(&profile_lock);
    return percent;
}
esp_err_t profile_display_save_contrast(uint8_t percent)
{
    if(!dd_display_contrast_ok(percent))return ESP_ERR_INVALID_ARG;
    dd_profile *p=profile_copy();
    if(!p)return ESP_ERR_NO_MEM;
    esp_err_t result=ESP_OK;
    if(percent!=dd_display_percent(&p->display)){
        p->display.contrast=percent;
        result=profile_commit(p);
    }
    free(p);
    return result;
}
uint32_t profile_energy(dd_energy_settings *out)
{
    _lock_acquire(&profile_lock);
    *out=dd_energy_resolve(live->energy);
    uint32_t generation=live->generation;
    _lock_release(&profile_lock);
    return generation;
}
esp_err_t profile_energy_at(dd_energy_settings value,uint32_t revision)
{
    if(!dd_energy_valid(&value))return ESP_ERR_INVALID_ARG;
    dd_energy_settings saved;
    if(profile_energy(&saved)!=revision)return ESP_ERR_INVALID_STATE;
    if(!memcmp(&value,&saved,sizeof saved))return ESP_OK;
    dd_profile *p=profile_copy();
    if(!p)return ESP_ERR_NO_MEM;
    p->energy=value;
    esp_err_t result=p->generation==revision?profile_commit(p):ESP_ERR_INVALID_STATE;
    free(p);
    return result;
}
esp_err_t profile_undo_at(uint32_t revision)
{
    dd_profile *p=profile_copy();
    if(!p)return ESP_ERR_NO_MEM;
    uint32_t rev=p->generation;
    if(rev!=revision){free(p);return ESP_ERR_INVALID_STATE;}
    esp_err_t e=read_slot(slot==0?1:0,p);
    if(e==ESP_OK && p->generation<rev){
        p->generation=rev;
        e=profile_commit(p);
    }else e=ESP_ERR_NOT_FOUND;
    free(p);
    return e;
}
esp_err_t profile_undo(void){return profile_undo_at(profile_revision());}
void profile_defaults(dd_profile *p)
{
    memset(&p->programs,0,sizeof p->programs);
    memset(p->display.icons,0,sizeof p->display.icons);
    memset(p->behaviors,0,sizeof p->behaviors);
    memset(p->macro,0,sizeof p->macro);
    memset(p->layer,0,sizeof p->layer);
    memset(p->palette,0,sizeof p->palette);
    memset(p->display.icons,0,sizeof p->display.icons);
    p->count=DEFAULT_LAYERS;
    memcpy(p->layer,default_layer,sizeof default_layer);
    for(int i=0;i<p->count;i++)p->palette[i].layer_color=(dd_key_color_t){0,40,120};
    p->macros=MACROS_DEFAULT_NUM;
    for(int i=0;i<p->macros;i++){
        dd_saved_macro *m=&p->macro[i];
        m->keycode=default_macros[i].keycode;
        memcpy(m->name,default_macros[i].name,sizeof m->name);
        memcpy(m->key,default_macros[i].key,sizeof m->key);
        while(m->length<MACRO_LEN && m->key[m->length])m->length++;
    }
}
static esp_err_t profile_init(void)
{
    dd_profile *p=calloc(1,sizeof *p), *b=calloc(1,sizeof *b);
    if(!p||!b){free(p);free(b);return ESP_ERR_NO_MEM;}
    esp_err_t a_status=read_slot(0,p), b_status=read_slot(1,b);
    if(a_status==ESP_OK || b_status==ESP_OK){
        int winner=(a_status!=ESP_OK || (b_status==ESP_OK && b->generation>p->generation));
        if(winner)*p=*b;
        recovery=(a_status!=ESP_OK && a_status!=ESP_ERR_NVS_NOT_FOUND) ||
                 (b_status!=ESP_OK && b_status!=ESP_ERR_NVS_NOT_FOUND);
        free(b);
        publish(p,winner);
        return ESP_OK;
    }
    free(b);
    // The old namespaces remain available for an app-only rollback.
    recovery=a_status!=ESP_ERR_NVS_NOT_FOUND || b_status!=ESP_ERR_NVS_NOT_FOUND;
    // Detect first setup before nvs_load_layer() populates a missing namespace.
    bool fresh=!recovery && nvs_list_initialized(LAYER_NAMESPACE)==ESP_ERR_NVS_NOT_FOUND;
    nvs_load_layer();
    nvs_load_macros();
    p->enabled=1;p->threshold=10;p->timeout=60;
    bool enabled=true;
    legacy_led(&p->led);
    legacy_proximity(&enabled,&p->threshold);
    p->enabled=enabled;
    legacy_timeout(&p->timeout);
    if(dd_layer_list.size>MAX_LAYER || dd_macros_list.size>DD_LIMIT_MACRO) goto invalid;
    if(!dd_macros_list.size)goto invalid;
    p->count=dd_layer_list.size;
    p->macros=dd_macros_list.size;
    for(unsigned i=0;i<p->count;i++){
        p->layer[i]=dd_layer_list.item[i];
        legacy_palette(p->layer[i].uuid_str,&p->palette[i]);
    }
    for(unsigned i=0;i<p->macros;i++){
        dd_macros *src=&dd_macros_list.item[i];
        dd_saved_macro *m=&p->macro[i];
        if(src->key_len>MACRO_LEN)goto invalid;
        memcpy(m->name,src->name,sizeof m->name);
        m->keycode=src->keycode;
        m->length=src->key_len;
        if(m->length)memcpy(m->key,src->key,m->length*sizeof(uint16_t));
    }
    if(!dd_seed_effects(p))goto invalid;
    if(fresh)p->gestures=dd_wave_pack(dd_wave_default(true));
    seed_behaviors(p);
    dd_seal(p,1);
    if(!dd_valid(p)){
invalid:
        recovery=true;
        profile_defaults(p);
        rgb_mode_defaults(&p->led);
        dd_seed_effects(p);
        p->enabled=1;p->threshold=10;p->timeout=60;
        seed_behaviors(p);
        dd_seal(p,1);
    }
    for(size_t i=0;i<dd_macros_list.size;i++)free(dd_macros_list.item[i].key);
    free(dd_macros_list.item);
    free(dd_layer_list.item);
    if(!dd_valid(p)){free(p);return ESP_ERR_INVALID_ARG;}
    int i=-1;
    if(!recovery && persist(p,0)==ESP_OK)i=0;
    else recovery=true;
    publish(p,i);
    return ESP_OK;
}
void palette_load(const char *uuid,dd_palette *p)
{
    _lock_acquire(&profile_lock);
    int i=dd_find(live,uuid);
    *p=i<0?(dd_palette){.layer_color={0,40,120}}:live->palette[i];
    _lock_release(&profile_lock);
}
void palette_for_index(uint8_t index,dd_palette *out)
{
    _lock_acquire(&profile_lock);
    if(index>=live->count)index=current_layout;
    *out=live->palette[index];
    for(int r=0;r<MATRIX_ROWS;r++)for(int c=0;c<MATRIX_COLS;c++)
        out->key_map[r][c]=live->layer[index].key_map[r][c]!=0;
    _lock_release(&profile_lock);
}
esp_err_t nvs_load_led_mode(rgb_mode_t *v)
{
    _lock_acquire(&profile_lock); *v=live->led; _lock_release(&profile_lock); return ESP_OK;
}
esp_err_t profile_effect(unsigned id,rgb_mode_t *v)
{
    if(!dd_mode(id))return ESP_ERR_INVALID_ARG;
    _lock_acquire(&profile_lock);
    *v=live->effects[id];
    _lock_release(&profile_lock);
    return ESP_OK;
}
esp_err_t profile_led_at(rgb_mode_t v,uint32_t revision)
{
    dd_profile *p=profile_copy();if(!p)return ESP_ERR_NO_MEM;
    if(p->generation!=revision){free(p);return ESP_ERR_INVALID_STATE;}
    dd_light_off(&v,p->led.mode);
    // A repeat save can end a preview without using flash or replacing Undo.
    if (!memcmp(&p->led, &v, sizeof(v))) {free(p);return ESP_OK;}
    p->led=v;
    esp_err_t e=profile_commit(p);free(p);return e;
}
esp_err_t nvs_save_led_mode(rgb_mode_t v){return profile_led_at(v,profile_revision());}
void profile_light_begin(dd_light_batch *d)
{
    _lock_acquire(&profile_lock);
    dd_light_begin(d,live);
    _lock_release(&profile_lock);
}
bool profile_light_matches(const dd_light_batch *d)
{
    _lock_acquire(&profile_lock);
    bool same=dd_light_matches(d,live);
    _lock_release(&profile_lock);
    return same;
}
esp_err_t profile_light_commit(const dd_light_batch *d)
{
    dd_profile *p=profile_copy();
    if(!p)return ESP_ERR_NO_MEM;
    // Preserve unrelated profile edits. A newer lighting change wins, and
    // profile_commit checks the generation again under the writer lock.
    esp_err_t e=ESP_ERR_INVALID_STATE;
    if(dd_light_matches(d,p)){
        memcpy(p->effects,d->bank,sizeof d->bank);
        p->led=p->effects[d->mode];
        dd_light_off(&p->led,d->previous);
        p->effects[d->mode]=p->led;
        e=dd_light_matches(d,p)?ESP_OK:profile_commit(p);
    }
    free(p);
    return e;
}
esp_err_t nvs_load_proximity_wake(bool *enabled,uint8_t *threshold)
{
    _lock_acquire(&profile_lock);
    *enabled=live->enabled;*threshold=live->threshold;
    _lock_release(&profile_lock);
    return ESP_OK;
}
esp_err_t nvs_save_proximity_wake(bool enabled,uint8_t threshold)
{
    dd_profile *p=profile_copy();if(!p)return ESP_ERR_NO_MEM;
    p->enabled=enabled;p->threshold=threshold;
    esp_err_t e=profile_commit(p);free(p);return e;
}
esp_err_t nvs_load_screensaver_secs(uint16_t *sec)
{
    _lock_acquire(&profile_lock);*sec=live->timeout;_lock_release(&profile_lock);return ESP_OK;
}
esp_err_t nvs_save_screensaver_secs(uint16_t sec)
{
    dd_profile *p=profile_copy();if(!p)return ESP_ERR_NO_MEM;
    p->timeout=sec;
    esp_err_t e=profile_commit(p);free(p);return e;
}
