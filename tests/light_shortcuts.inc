// Execute the actual RGB owner loop against a bounded FIFO and in-memory NVS.
typedef unsigned QueueHandle_t;
enum {pdPASS=1};
static int64_t now_us;
static int64_t esp_timer_get_time(void){return now_us;}
static int xQueueSend(unsigned,const uint16_t*,unsigned);
static int xQueueReceive(unsigned,uint16_t*,unsigned);
static int xQueueOverwrite(unsigned,const void*);
static void xQueueReset(unsigned);
#include "../components/rgb_led/src/lighting_queue.inc"

static uint16_t fifo[SHORTCUT_DEPTH];
static unsigned queued;
static rgb_update_t update;
static bool updated;
static int xQueueSend(unsigned q,const uint16_t *a,unsigned wait){
    assert(q==shortcut_q && !wait);
    if(queued==SHORTCUT_DEPTH)return 0;
    fifo[queued++]=*a;
    return pdPASS;
}
static int xQueueReceive(unsigned q,uint16_t *a,unsigned wait){
    assert(q==shortcut_q && !wait);
    if(!queued)return 0;
    *a=fifo[0];
    memmove(fifo,fifo+1,(--queued)*sizeof *fifo);
    return pdPASS;
}
static int xQueueOverwrite(unsigned q,const void *item){
    assert(q==keyled_q);
    memcpy(&update,item,sizeof update);
    updated=true;
    return pdPASS;
}
static void xQueueReset(unsigned q){assert(q==shortcut_q);queued=0;}
static bool frame(unsigned ms){
    now_us+=ms*1000;
    bool changed=apply_shortcuts(&update,updated,now_us);
    updated=false;
    return changed;
}
static void exercise_light_shortcuts(void){
    assert(!rgb_shortcuts_available());
    shortcut_q=1;keyled_q=2;
    assert(rgb_shortcuts_available());
    uint16_t held=0;
    assert(!dd_light_key(&held,16,DD_LIGHT_NEXT,true));
    for(unsigned i=420;i<=426;i++){
        assert(dd_light_key(&held,15,i,true));
        assert(dd_light_key(&held,15,KC_AUDIO_VOL_UP,false));
        assert(!held && !dd_light_key(&held,4,KC_A,true));
        assert(!dd_light_key(&held,4,i,false));
    }
    dd_profile *p=profile_copy();assert(p);
    p->layer[0].key_map[0][0]=DD_LIGHT_NEXT;
    p->layer[0].right_encoder_map[0]=DD_LIGHT_BRIGHTER;
    p->layer[0].right_encoder_map[1]=DD_LIGHT_DIMMER;
    p->effects[RGB_MODE_SOLID].brightness=50;
    p->effects[RGB_MODE_SPARKS].brightness=55;
    p->effects[RGB_MODE_SPARKS].speed=100;
    p->led=p->effects[RGB_MODE_SOLID];
    assert(!profile_commit(p));free(p);
    reboot();
    dd_layer l;profile_current(&l);
    assert(l.key_map[0][0]==421 && l.right_encoder_map[0]==423 && l.right_encoder_map[1]==424);
    unsigned rev=profile_revision();
    rgb_shortcut(DD_LIGHT_SLOWER);assert(!frame(20)); // static effect
    for(int i=0;i<11;i++){
        rgb_shortcut(DD_LIGHT_PREV);assert(frame(20));
        assert(update.mode.mode && dd_mode(update.mode.mode) && update.mode.mode!=RGB_MODE_SOLID_MAPPED);
    }
    assert(update.mode.mode==RGB_MODE_SOLID&&!frame(600)&&profile_revision()==rev);
    // Detents on different effects within one batch must all survive one commit.
    rgb_shortcut(DD_LIGHT_BRIGHTER);rgb_shortcut(DD_LIGHT_NEXT);
    rgb_shortcut(DD_LIGHT_FASTER);rgb_shortcut(DD_LIGHT_DIMMER);
    rgb_shortcut(DD_LIGHT_PREV);
    assert(frame(20)&&update.mode.mode==RGB_MODE_SOLID&&update.mode.brightness==55);
    assert(!frame(599)&&profile_revision()==rev);
    assert(!frame(1)&&profile_revision()==++rev);
    assert(live->effects[RGB_MODE_SPARKS].brightness==50 && live->effects[RGB_MODE_SPARKS].speed==87);
    assert(live->led.brightness==55);
    rgb_shortcut(DD_LIGHT_TOGGLE);assert(frame(20)&&!update.mode.mode);
    rgb_shortcut(DD_LIGHT_DIMMER);assert(!frame(20));
    frame(600);reboot();
    assert(!live->led.mode);
    rgb_shortcut(DD_LIGHT_TOGGLE);assert(frame(20)&&update.mode.mode==RGB_MODE_SOLID);
    frame(600);
    assert(live->led.mode==RGB_MODE_SOLID&&live->led.brightness==55);
    rgb_mode_t stale=live->led;
    rgb_shortcut(DD_LIGHT_NEXT);assert(frame(20));
    rev=profile_revision();
    for(int i=0;i<32;i++)rgb_shortcut(DD_LIGHT_FASTER);
    assert(frame(20)&&update.mode.speed==1);
    for(int i=0;i<32;i++)rgb_shortcut(DD_LIGHT_DIMMER);
    rgb_shortcut(DD_LIGHT_BRIGHTER); // overflow retains the latest direction
    assert(frame(20)&&update.mode.brightness==5);
    rgb_shortcut(DD_LIGHT_DIMMER);
    assert(frame(20)&&!update.mode.brightness);
    for(int i=0;i<32;i++)rgb_shortcut(DD_LIGHT_SLOWER);
    assert(frame(20)&&update.mode.speed==255);
    for(int i=0;i<32;i++)rgb_shortcut(DD_LIGHT_BRIGHTER);
    assert(frame(20)&&update.mode.brightness==100&&profile_revision()==rev);
    assert(!nvs_save_screensaver_secs(600));
    rgb_sync_profile(&live->led); // a mapping refresh must not discard pending LEDs
    assert(frame(20)&&update.mode.brightness==100);
    frame(600);reboot();
    assert(live->led.speed==255 && live->led.brightness==100 && live->timeout==600);
    rgb_sync_profile(&stale);
    assert(frame(20)&&update.mode.mode==RGB_MODE_SPARKS&&update.mode.brightness==100);
    assert(profile_revision()==rev+2);
    // A new menu/browser setting wins, even if a concurrent publish is delayed.
    rgb_shortcut(DD_LIGHT_DIMMER);assert(frame(20)&&update.mode.brightness==95);
    rgb_mode_t remote=live->led;
    remote.brightness=23;
    assert(!nvs_save_led_mode(remote));
    assert(frame(600)&&update.mode.brightness==23);
    rgb_shortcut(DD_LIGHT_DIMMER);assert(frame(20));
    rgb_shortcut(DD_LIGHT_FASTER);assert(rgb_publish(&remote,true));
    assert(frame(20)&&update.mode.brightness==23&&update.mode.speed==255);
    assert(!frame(600)&&profile_revision()==rev+3);
    rgb_shortcut(DD_LIGHT_DIMMER);assert(frame(20)&&update.mode.brightness==18);
    fail=2;assert(frame(600)&&update.mode.brightness==23);fail=0;
    reboot();assert(live->led.brightness==23&&profile_revision()==rev+3);
    puts("PASS lighting shortcut queue, per-effect memory, bounds, reboot, conflicts and save failure");
}
