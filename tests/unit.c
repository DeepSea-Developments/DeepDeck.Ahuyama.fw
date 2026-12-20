#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>
#define SHORT_UUID_STR_LEN 7
#define DEFAULT_LAYERS 1
#define MACROS_DEFAULT_NUM 1
#include "model.h"
typedef struct {dd_macros *item;size_t size;} dd_macros_lst_t;
typedef struct {dd_layer *item;size_t size;} dd_layer_lst_t;
#include "profile_core.h"
#include "wifi_retry.h"
#include "../components/rgb_led/src/effects.h"
#include "macro_lookup.h"
#include "report.h"
#include "key_definitions.h"

typedef int nvs_handle_t;
typedef int esp_err_t;
enum {ESP_OK,ESP_ERR_NVS_NOT_FOUND,ESP_ERR_INVALID_CRC,ESP_ERR_NO_MEM,
      ESP_ERR_NOT_FOUND,ESP_ERR_INVALID_ARG,ESP_ERR_INVALID_STATE,NVS_READONLY,NVS_READWRITE};
static dd_profile disk[2], pending;
static int pending_id,fail;
static dd_layer_lst_t dd_layer_list;
static dd_macros_lst_t dd_macros_list;
static uint8_t current_layout;
static const dd_layer default_layer[]={{.uuid_str="aaa",.name="Main",.active=true}};
static const dd_macros_static default_macros[]={{.keycode=500,.name="Copy",.key={224,6}}};
#define LAYER_NAMESPACE "layer"
static bool new_deck;
static int nvs_list_initialized(const char *name){return new_deck?ESP_ERR_NVS_NOT_FOUND:ESP_OK;}
static void nvs_load_layer(void){
    dd_layer_list.item=malloc(sizeof(dd_layer));dd_layer_list.size=1;
    assert(dd_layer_list.item);
    *dd_layer_list.item=default_layer[0];
}
static void nvs_load_macros(void){
    dd_macros_list.item=calloc(1,sizeof(dd_macros));dd_macros_list.size=1;
    assert(dd_macros_list.item);
    dd_macros_list.item->keycode=500;dd_macros_list.item->key_len=2;
    dd_macros_list.item->key=malloc(4);assert(dd_macros_list.item->key);memcpy(dd_macros_list.item->key,default_macros[0].key,4);
}
static void legacy_palette(const char *s,dd_palette *p){memset(p,0,sizeof *p);}
static void legacy_proximity(bool *e,uint8_t *t){}
static void legacy_timeout(uint16_t *s){}
static void rgb_mode_defaults(rgb_mode_t *v){*v=(rgb_mode_t){.speed=50,.brightness=50};}
#define legacy_led rgb_mode_defaults
static int nvs_open(const char *ns,int mode,int *h){*h=1;return 0;}
static void nvs_close(int h){}
static int nvs_get_blob(int h,const char *key,void *p,size_t *n){
    dd_profile *d=&disk[*key-'a'];
    if(!d->generation)return ESP_ERR_NVS_NOT_FOUND;
    memcpy(p,d,*n);return 0;
}
static int nvs_set_blob(int h,const char *key,const void *p,size_t n){
    pending_id=*key-'a';memcpy(&pending,p,n);return fail==1?ESP_ERR_NO_MEM:0;
}
static int nvs_commit(int h){
    if(fail==2)return ESP_ERR_NO_MEM;
    disk[pending_id]=pending;return 0;
}
#define INTERVAL_TIMEOUT 150
#define LONG_PRESS_TIMEOUT 500
static dd_tapdance legacy_td[]={
    {.name="Music",.keycode=601,.tap_list={1,2,3,10,15},.keycode_list={171,168,169,4,5}},
    {.name="Bad",.keycode=604,.tap_list={1,1},.keycode_list={171,168}}};
static dd_modtap legacy_mt[]={
    {.name="Escape",.keycode=651,.keycode_short=41,.keycode_long=224},
    {.name="Digits",.keycode=652,.keycode_short=30,.keycode_long=31}};
static uint8_t legacy_path[]={0,5,10,15,15};
static dd_leaderkey legacy_lk[]={{.name="Corners",.keycode=30,.sequence=legacy_path,.sequence_len=5}};
static struct {dd_tapdance *item;size_t size;} dd_tapdance_list={legacy_td,2};
static struct {dd_modtap *item;size_t size;} dd_modtap_list={legacy_mt,2};
static struct {dd_leaderkey *item;size_t size;} dd_leaderkey_list={legacy_lk,1};
#include "behavior_seed.inc"
#include "behavior_edit.h"
#include "behavior_engine.h"
#include "profile_store.inc"

static void reboot(void){
    free(live);live=NULL;current_layout=0;recovery=false;
    assert(profile_init()==ESP_OK && dd_valid(live));
}
#include "light_shortcuts.inc"
#include "programs.inc"
static void exercise_mouse_mappings(void){
    dd_profile *p=profile_copy();assert(p);
    p->layer[0].key_map[0][0]=KC_MS_ACCEL2;
    p->layer[0].left_encoder_map[0]=KC_MS_WH_LEFT;
    p->layer[0].right_encoder_map[0]=KC_MS_WH_RIGHT;
    p->layer[0].gesture_map[1]=KC_MS_BTN5;
    assert(!profile_commit(p));free(p);
    reboot();
    dd_layer l;profile_current(&l);
    assert(l.key_map[0][0]==KC_MS_ACCEL2&&l.gesture_map[1]==KC_MS_BTN5);
    assert(l.left_encoder_map[0]==KC_MS_WH_LEFT&&l.right_encoder_map[0]==KC_MS_WH_RIGHT);
    puts("PASS mouse mappings after reboot on keys, both knobs and gestures");
}
static void exercise_macro_edits(void){
    dd_profile *p=profile_copy();assert(p);
    p->layer[0].key_map[0][0]=500;
    for(unsigned i=0;i<ENCODER_SIZE;i++){
        p->layer[0].right_encoder_map[i]=500;
        p->layer[0].left_encoder_map[i]=500;
    }
    assert(!profile_commit(p));
    free(p);
    // Change the saved Ctrl+C macro in place, remove the first key, then clear it.
    // Each press and encoder tap must resolve the live ID, even after restart.
    for(unsigned length=2;;length--){
        p=profile_copy();assert(p);
        p->macro[0]=(dd_saved_macro){.keycode=500,.length=length,.name="Edited"};
        if(length)p->macro[0].key[length-1]=4;
        if(length==2)p->macro[0].key[0]=225;
        assert(!profile_commit(p));free(p);
        reboot();
        dd_layer l;profile_current(&l);
        dd_chord key=dd_resolve(l.key_map[0][0],dd_macros_list);
        assert(key.length==length);
        uint8_t out[REPORT_LEN],expected[REPORT_LEN]={0};
        if(length)expected[2]=4;
        if(length==2)expected[0]=2;
        dd_held held={0};held.slot[0]=key;
        assert(dd_compose(&held,NULL,out)&&!memcmp(out,expected,sizeof out));
        memset(&held,0,sizeof held);
        for(unsigned i=0;i<ENCODER_SIZE;i++){
            assert(l.left_encoder_map[i]==500&&l.right_encoder_map[i]==500);
            dd_chord tap=dd_resolve(l.right_encoder_map[i],dd_macros_list);
            assert(tap.length==length&&dd_compose(&held,&tap,out)&&!memcmp(out,expected,sizeof out));
        }
        if(!length)break;
    }
    puts("PASS edited, shortened and empty macros on keys and knobs after reboot");
}
static void exercise_reports(void){
    uint8_t out[REPORT_LEN];dd_held held={0};
    dd_macros_lst_t table=dd_macros_list;
    assert(!dd_resolve(560,table).length && !dd_resolve(0,table).length);
    assert(!dd_resolve(500,(dd_macros_lst_t){0}).length);
    for(int i=0;i<32;i++){
        dd_chord tap=dd_resolve(i+4,table);
        assert(dd_compose(&held,&tap,out) && out[2]==i+4);
        assert(dd_compose(&held,NULL,out)&&!out[2]);
    }
    held.slot[0]=dd_resolve(500,table);
    held.slot[1]=dd_resolve(224,table);
    held.slot[2]=dd_resolve(6,table);
    dd_chord overlay={{20,0,21},3};
    assert(dd_compose(&held,&overlay,out)&&out[0]==1&&out[2]==6&&out[3]==20&&!out[4]);
    held.slot[0]=(dd_chord){0};
    assert(dd_compose(&held,NULL,out)&&out[0]==1&&out[2]==6);
    assert(!dd_compose(&held,&(dd_chord){{3,165},2},out));
    for(int i=0;i<16;i++)held.slot[i]=dd_resolve(4+i,table);
    assert(!dd_compose(&held,&(dd_chord){{20,21,22},3},out));
    dd_macros m={.keycode=500,.key_len=13,.key=(uint16_t[]){4}};
    assert(!dd_resolve(500,(dd_macros_lst_t){&m,1}).length);
    m.key=NULL;assert(!dd_resolve(500,(dd_macros_lst_t){&m,1}).length);
}
static void exercise_lighting(void){
    rgb_mode_t v={.speed=128,.rgb={255,120,90},.mode=RGB_MODE_REACTIVE};
    dd_animation a={0};
    dd_advance(&a,&v,1,20);
    assert(dd_envelope(&a,&v,0)==1000 && !dd_envelope(&a,&v,1));
    dd_advance(&a,&v,2,250);
    assert(dd_envelope(&a,&v,0)<1000 && dd_envelope(&a,&v,1)==1000);
    dd_advance(&a,&v,0,4000);assert(!a.age[0]&&!a.age[1]);
    v.mode=RGB_MODE_RIPPLE;
    dd_advance(&a,&v,1,20);
    assert(dd_envelope(&a,&v,0)==1000 && !dd_envelope(&a,&v,1));
    dd_advance(&a,&v,0,200);
    assert(dd_envelope(&a,&v,1)==dd_envelope(&a,&v,4));
    assert(dd_envelope(&a,&v,1)>900 && dd_envelope(&a,&v,5)==0);
    for(unsigned m=0;m<DD_EFFECTS;m++){
        if(!dd_animated(m))continue;
        v.mode=m;
        for(unsigned speed=1;speed<=255;speed+=127){
            a=(dd_animation){0};v.speed=speed;v.S=100;
            for(unsigned t=0;t<8200;t+=20){
                dd_advance(&a,&v,t==0?1:(t==220?0x8400:0),20);
                for(unsigned i=0;i<16;i++){
                    uint32_t r,g,b;
                    dd_pixel(&a,&v,i,&r,&g,&b);
                    assert(r<=255 && g<=255 && b<=255);
                }
            }
        }
    }
    v.mode=RGB_MODE_HEATMAP;
    a=(dd_animation){0};
    for(unsigned n=0;n<6;n++) dd_advance(&a,&v,1,50);
    assert(a.heat[0]==10000 && !a.heat[1]);
    dd_advance(&a,&v,0,30000);assert(!a.heat[0]);
    puts("PASS lighting at minimum, middle and maximum speeds, tap decay and ripple distances");
}
static void exercise_wifi(void){
    dd_net s={0};
    dd_join(&s,100);
    assert(s.phase==DD_JOIN && s.deadline==15100);
    dd_associated(&s,5100);
    dd_associated(&s,6100);
    assert(s.phase==DD_LEASE && s.deadline==20100);
    int64_t now=s.deadline;
    for(int i=0;i<5;i++){
        dd_failed(&s,now);
        dd_failed(&s,now+100);
        assert(s.phase==DD_PAUSE && s.deadline-now==(1000<<i));
        now=s.deadline;
        dd_join(&s,now);
    }
    dd_failed(&s,now);assert(s.phase==DD_SETUP);
    dd_online(&s);assert(!s.failures && s.had_lease);
    for(int i=0;i<25;i++){
        dd_failed(&s,now);
        assert(s.phase==DD_PAUSE && s.deadline-now==(1000<<(i>4?4:i)));
        now=s.deadline;
        dd_join(&s,now);
    }
    dd_online(&s);dd_failed(&s,now);assert(s.deadline-now==1000);
    puts("PASS Wi-Fi deadlines, duplicate disconnects, fallback, bounded retries and lease recovery");
}
static void exercise_layers(void)
{
    dd_profile layout=*live;
    assert(layout.count==1 && !strcmp(layout.layer[0].uuid_str,"aaa"));
    dd_layer copy=layout.layer[0];
    dd_palette colors=layout.palette[0];
    colors.layer_color.r=12;
    colors.key_map_colors[3][0].b=200;
    copy.gesture_map[4]=500;
    copy.right_encoder_map[2]=7;
    copy.left_encoder_map[3]=42;
    copy.key_map[2][1]=225;
    strcpy(copy.key_map_names[2][1],"Shift");
    strcpy(copy.uuid_str,"dup");
    assert(dd_edit(&layout,&copy,&colors,true));
    bool needed[DD_LIMIT_MACRO]={0};
    assert(!dd_share_dependencies(&layout,&copy,needed)); // A name collision.
    strcpy(copy.name,"Layout");
    assert(dd_share_dependencies(&layout,&copy,needed) && needed[0]);
    copy.left_encoder_map[0]=601;
    assert(!dd_share_dependencies(&layout,&copy,needed));
    copy.left_encoder_map[0]=240;
    copy.gesture_map[5]=599;
    assert(!dd_share_dependencies(&layout,&copy,needed));
    copy.gesture_map[5]=402;
    copy.key_map[3][3]=65535;
    assert(!dd_share_dependencies(&layout,&copy,needed));
    copy.key_map[3][3]=174;
    assert(dd_share_dependencies(&layout,&copy,needed));
    for(unsigned code=420;code<=426;code++)assert(dd_share_code(&layout,code,needed));
    assert(!dd_share_code(&layout,427,needed));
    copy.active=false;
    for(unsigned i=2;i<MAX_LAYER;i++){
        snprintf(copy.uuid_str,sizeof copy.uuid_str,"id%u",i);
        assert(dd_edit(&layout,&copy,&colors,true));
    }
    strcpy(copy.uuid_str,"extra");
    assert(!dd_edit(&layout,&copy,&colors,true) && layout.count==MAX_LAYER);
    assert(profile_commit(&layout)==ESP_OK);
    assert(!profile_switch("missing") && !profile_switch("id2") && !current_layout);
    assert(profile_switch("dup") && current_layout==1 && profile_revision()==layout.generation);
    uint8_t chunk[1024];
    for(size_t pos=0;pos<sizeof layout;pos+=sizeof chunk){
        size_t n=sizeof layout-pos;
        if(n>sizeof chunk)n=sizeof chunk;
        assert(profile_slice(layout.generation,pos,chunk,n));
        assert(memcmp(chunk,(uint8_t *)live+pos,n)==0);
    }
    assert(!profile_slice(layout.generation-1,0,chunk,1));
    assert(!profile_slice(layout.generation,sizeof layout,chunk,1));
    assert(!profile_slice(layout.generation,SIZE_MAX,chunk,1));
    assert(!dd_move(&layout,"missing",0) && !dd_move(&layout,"dup",1));
    assert(!dd_move(&layout,"dup",-1) && !dd_move(&layout,"dup",MAX_LAYER));
    assert(dd_move(&layout,"dup",MAX_LAYER-1));
    unsigned count=profile_failures();
    fail=1;
    assert(profile_commit(&layout)!=ESP_OK && current_layout==1 && dd_find(live,"dup")==1);
    fail=0;
    assert(profile_failures()==count+1);
    layout=*live;
    assert(dd_move(&layout,"dup",MAX_LAYER-1) && !profile_commit(&layout));
    assert(current_layout==MAX_LAYER-1 && !memcmp(&live->palette[current_layout],&colors,sizeof colors));
    assert(dd_move(&layout,"dup",0) && !profile_commit(&layout));
    assert(current_layout==0 && !strcmp(live->layer[1].uuid_str,"aaa"));
    dd_profile backup=*live;
    assert(dd_decode(&backup,sizeof backup));
    assert(dd_remove(&layout,"dup") && !profile_commit(&layout));
    assert(!strcmp(live->layer[current_layout].uuid_str,"aaa"));
    backup.generation=profile_revision();
    assert(!profile_commit(&backup));
    reboot();
    assert(live->count==MAX_LAYER && !memcmp(backup.layer,live->layer,sizeof backup.layer));
    assert(!memcmp(backup.palette,live->palette,sizeof backup.palette));
    assert(!profile_undo() && live->count==MAX_LAYER-1);
    layout=*live;
    assert(!dd_remove(&layout,"aaa")); // Last enabled layer.
    layout=*live;
    while(layout.count>1)assert(dd_remove(&layout,layout.layer[1].uuid_str));
    assert(!profile_commit(&layout));
    reboot();
    puts("PASS active layer by ID, reorder, rollback, capacity, backup, reboot and undo");
}
static void exercise_waves(void)
{
    dd_wave_options simple=dd_wave_unpack(0), v=dd_wave_default(true);
    assert(!simple.compound && v.window==800 && v.cooldown==500);
    assert(dd_wave_valid(0) && dd_wave_valid(dd_wave_pack(v)));
    assert(!dd_wave_valid(DD_WAVE_TAG) && !dd_wave_valid(UINT32_MAX));
    assert(!dd_wave_valid(dd_wave_pack(v)|12u));
    for(uint8_t d=1;d<=6;d++){
        dd_wave_state s={0};
        dd_wave_event a=dd_wave_pass(&s,simple,100,d);
        assert(a.status==WAVE_SIMPLE && a.first==d);
        a=dd_wave_pass(&s,v,101,d);
        if(d>4){assert(a.status==WAVE_INACTIVE && !s.first);continue;}
        assert(a.status==WAVE_FIRST && s.first==d);
        assert(dd_wave_tick(&s,v,900,false).status==WAVE_IDLE);
        a=dd_wave_pass(&s,v,900,dd_opposite(d));
        assert(a.status==WAVE_OK && a.first==d && !s.first);
        assert(dd_wave_pass(&s,v,901,d).status==WAVE_WAIT);
        dd_wave_tick(&s,v,1201,true);
        dd_wave_tick(&s,v,1410,false);
        assert(dd_wave_pass(&s,v,1411,d).status==WAVE_WAIT);
        dd_wave_tick(&s,v,1412,true);
        dd_wave_tick(&s,v,1413,true);
        assert(dd_wave_pass(&s,v,1414,d).status==WAVE_FIRST);
        assert(dd_wave_pass(&s,v,1415,d).status==WAVE_WRONG && s.cooling);
    }
    dd_wave_state s={0};
    assert(dd_wave_pass(&s,v,123,3).status==WAVE_FIRST);
    assert(dd_wave_tick(&s,v,923,false).status==WAVE_TIMEOUT && !s.first);
    s=(dd_wave_state){0};
    dd_wave_pass(&s,v,UINT32_MAX-100,4);
    assert(dd_wave_pass(&s,v,756,3).status==WAVE_TIMEOUT);
    assert(dd_wave_pass(&s,v,0,0).status==WAVE_IDLE);

    memset(disk,0,sizeof disk);
    new_deck=true;
    reboot();
    assert(live->gestures==dd_wave_pack(v));
    dd_profile saved=*live;
    saved.gestures=0;
    dd_seal(&saved,1);
    assert(dd_decode(&saved,sizeof saved) && !dd_wave_unpack(saved.gestures).compound);
    dd_profile edited=*live;
    v.cooldown=900;v.sensitivity=0;v.feedback=false;
    edited.gestures=dd_wave_pack(v);
    edited.layer[0].gesture_map[4]=174;
    assert(profile_commit(&edited)==ESP_OK);
    reboot();
    dd_wave_options check;
    uint32_t epoch=profile_waves(&check);
    assert(check.compound && !check.feedback && check.cooldown==900 && check.sensitivity==0);
    assert(live->layer[0].gesture_map[4]==174);
    profile_step(1);
    assert(epoch!=profile_waves(NULL));
    saved.generation=profile_revision();
    assert(profile_commit(&saved)==ESP_OK);
    reboot();
    assert(!live->gestures && !profile_undo());
    assert(live->gestures==edited.gestures && live->layer[0].gesture_map[4]==174);
    puts("PASS simple, compound, wrong return, exact timeout, hand clear, profile defaults, reboot and undo");
}
#include "behaviors.inc"
#ifdef DD_TEST_BEHAVIOR_API
#include "behavior_api_test.inc"
static int revision_conflict(httpd_req_t *req){return 412;}
#include "display_api_test.inc"
#endif
static void exercise_display(void)
{
    memset(disk,0,sizeof disk);
    reboot();
    dd_display_settings s={0};
    assert(dd_display_valid(&s) && dd_display_percent(&s)==80);
    s.compact=2;assert(!dd_display_valid(&s));s.compact=1;
    s.icons[0]=11;assert(!dd_display_valid(&s));s.icons[0]=1;
    s.reserved[2]=1;assert(!dd_display_valid(&s));s.reserved[2]=0;
    dd_profile p=*live;
    p.display=s;
    dd_layer added={.uuid_str="bbb",.name="Second",.active=true};
    assert(dd_edit(&p,&added,&p.palette[0],true));
    assert(!p.display.icons[1]);
    dd_display_create(&p.display,1,0);
    assert(p.display.icons[1]==1);
    p.display.icons[1]=4;
    assert(dd_move(&p,"aaa",1));
    assert(p.display.icons[0]==4 && p.display.icons[1]==1);
    assert(dd_move(&p,"aaa",0));
    assert(dd_remove(&p,"aaa") && p.display.icons[0]==4 && !p.display.icons[1]);
    assert(profile_commit(&p)==ESP_OK);
    assert(profile_display_save_contrast(9)==ESP_ERR_INVALID_ARG);
    assert(profile_display_save_contrast(50)==ESP_OK);
    reboot();
    assert(profile_display_contrast()==50 && live->led.brightness==p.led.brightness && live->timeout==p.timeout);
    assert(profile_display(&s,NULL)==0 && s.compact && s.icons[0]==4);
    assert(!profile_undo() && profile_display_contrast()==80);
    char hex[2049];uint8_t img[DD_OLED_BYTES];
    memset(hex,'0',2048);hex[2048]=0;
    assert(!dd_art_decode(hex,img));
    hex[1]='f';assert(dd_art_decode(hex,img) && img[0]==15);
    hex[200]='x';assert(!dd_art_decode(hex,img));
    assert(!dd_art_decode(NULL,img) && !dd_art_decode("1234",img));
    puts("PASS layer icon lifecycle, contrast persistence, undo and artwork validation");
}
#include "energy.inc"
#include "lighting_menu_test.inc"
int main(void){
    exercise_wifi();
    exercise_lighting();
    reboot();assert(!recovery && profile_revision()==1);
    exercise_reports();
    dd_profile prior=*live;
    prior.version=3;prior.bytes=DD_V3_BYTES;
    uint32_t crc_v3=dd_crc(&prior,DD_V3_BYTES-4);
    memset(&prior.display,0xff,sizeof prior.display);
    memset(&prior.energy,0xff,sizeof prior.energy);
    memcpy((uint8_t*)&prior+DD_V3_BYTES-4,&crc_v3,4);
    prior.gestures^=1;assert(!dd_decode(&prior,DD_V3_BYTES));prior.gestures^=1;
    assert(dd_decode(&prior,DD_V3_BYTES) && !memcmp(&prior,live,sizeof prior));
    puts("PASS v3 checksum rejection and lossless migration to v4");
    prior.version=2;prior.bytes=DD_V2_BYTES;
    uint32_t crc_v2=dd_crc(&prior,DD_V2_BYTES-4);
    memset(&prior.programs,0xff,sizeof prior.programs);
    memcpy((uint8_t*)&prior+DD_V2_BYTES-4,&crc_v2,4);
    prior.gestures^=1;assert(!dd_decode(&prior,DD_V2_BYTES));prior.gestures^=1;
    assert(dd_decode(&prior,DD_V2_BYTES) && prior.version==4);
    seed_behaviors(&prior);dd_seal(&prior,prior.generation);
    assert(!memcmp(&prior,live,sizeof prior));
    puts("PASS v2 profile migration, CRC and preservation of all existing fields");
    prior.version=1;prior.bytes=DD_V1_BYTES;
    prior.led=(rgb_mode_t){.mode=3,.speed=20,.brightness=10,.V=50,.S=80};
    prior.old_crc=dd_crc(&prior,offsetof(dd_profile,old_crc));
    prior.old_crc^=1;assert(!dd_decode(&prior,DD_V1_BYTES));prior.old_crc^=1;
    assert(!dd_decode(&prior,DD_V1_BYTES-1));
    assert(dd_decode(&prior,DD_V1_BYTES) && prior.led.brightness==5 && prior.led.V==100);
    assert(!prior.gestures && !dd_wave_unpack(prior.gestures).compound);
    assert(prior.effects[4].brightness==10 && prior.effects[3].S==80);
    assert(profile_commit(&prior)==ESP_OK);
    rgb_mode_t v;
    assert(profile_effect(6,&v)!=ESP_OK && !profile_effect(11,&v));
    v.brightness=13;v.speed=255;assert(!nvs_save_led_mode(v));
    reboot();assert(live->led.mode==11 && live->led.speed==255);
    assert(!profile_effect(3,&v) && v.brightness==5);
    assert(!nvs_save_led_mode(v));assert(!profile_undo() && live->led.brightness==13);
    assert(!profile_effect(3,&v) && v.S==80);
    prior=*live;prior.effects[4].brightness=101;assert(profile_commit(&prior)!=ESP_OK);
    puts("PASS v1 migration, old CRC rejection, per-effect memory, reboot and undo");
    exercise_layers();
    dd_layer temp={.uuid_str="bbb",.name="Temporary",.active=true};
    dd_palette colors={.layer_color={10,20,30}};
    for(int i=0;i<1000;i++){
        dd_profile *p=profile_copy();assert(p);
        assert(!dd_remove(p,"aaa") && !dd_edit(p,&temp,&colors,false));
        assert(dd_edit(p,&temp,&colors,true) && !dd_edit(p,&temp,&colors,true));
        assert(profile_commit(p)==0 && dd_valid(live));
        profile_step(1);assert(current_layout==1);
        dd_layer current;profile_current(&current);
        assert(!strcmp(current.uuid_str,"bbb"));
        p->macro[0].key[1]=7;
        assert(dd_edit(p,&temp,&colors,false) && !profile_commit(p));
        assert(dd_resolve(500,dd_macros_list).code[1]==7);
        assert(dd_remove(p,"bbb") && !profile_commit(p) && current_layout==0);
        free(p);
        reboot();assert(live->count==1 && current_layout==0);
    }
    puts("PASS 1000 create, select, update, delete, reload cycles");
    unsigned before=profile_revision(), failures=profile_failures();
    for(fail=1;fail<=2;fail++){
        assert(nvs_save_screensaver_secs(30)!=ESP_OK);
        reboot();assert(profile_revision()==before && live->timeout==60);
    }
    fail=0;
    assert(profile_failures()==failures+2);
    assert(!nvs_save_screensaver_secs(30));assert(!profile_undo() && live->timeout==60);
    disk[slot].crc^=1;reboot();assert(profile_recovered()&&live->timeout==30);
    disk[slot].crc^=1;reboot();assert(profile_recovered());
    puts("PASS storage write and commit failure, undo and corrupt-slot recovery");
    dd_palette palette;
    palette_load("aaa",&palette);palette_load("new",&palette);palette_for_index(255,&palette);
    profile_step(0);profile_step(-1);profile_read_begin();profile_read_end();
    bool en;uint8_t threshold;uint16_t seconds;
    rgb_mode_t led;
    assert(!nvs_load_led_mode(&led));led.brightness=0;
    assert(!nvs_save_led_mode(led));assert(!nvs_load_led_mode(&led)&&!led.brightness);
    unsigned same=profile_revision();
    assert(!nvs_save_led_mode(led) && profile_revision()==same);
    assert(!nvs_save_proximity_wake(false,15));
    assert(!nvs_load_proximity_wake(&en,&threshold)&&!en&&threshold==15);
    assert(!nvs_load_screensaver_secs(&seconds));
    dd_profile *stale=profile_copy();
    assert(!nvs_save_screensaver_secs(60));
    assert(profile_led_at(led,stale->generation)==ESP_ERR_INVALID_STATE);
    assert(profile_undo_at(stale->generation)==ESP_ERR_INVALID_STATE);
    assert(profile_commit(stale)==ESP_ERR_INVALID_STATE);free(stale);
    dd_profile *p=profile_copy();assert(p);profile_defaults(p);
    assert(dd_known(p,500)&&!dd_known(p,501));
    p->layer[0].active=false;assert(dd_pick(p,"")==-1);
    assert(profile_commit(p)!=0);
    profile_defaults(p);
    p->layer[0].key_map[0][0]=501;assert(profile_commit(p)!=0);
    profile_defaults(p);p->macro[0].key[0]=250;assert(profile_commit(p)!=0);
    profile_defaults(p);p->layer[0].uuid_str[1]='?';assert(profile_commit(p)!=0);
    profile_defaults(p);p->macros=2;p->macro[1]=p->macro[0];assert(profile_commit(p)!=0);
    profile_defaults(p);p->layer[0].left_encoder_map[0]=555;assert(profile_commit(p)!=0);
    profile_defaults(p);p->layer[0].gesture_map[0]=555;assert(profile_commit(p)!=0);
    profile_defaults(p);p->led.mode=6;assert(profile_commit(p)!=0);
    profile_defaults(p);p->macro[0].length=13;assert(profile_commit(p)!=0);
    profile_defaults(p);p->macros=0;p->layer[0].key_map[0][0]=500;assert(profile_commit(p)!=0);
    assert(profile_commit(NULL)==ESP_ERR_NO_MEM);
    free(p);
    exercise_macro_edits();
    exercise_mouse_mappings();
    exercise_light_shortcuts();
    exercise_programs();
    exercise_waves();
    exercise_behaviors();
    exercise_display();
    exercise_energy();
#ifdef DD_TEST_BEHAVIOR_API
    exercise_behavior_api();
    exercise_energy_api();
    exercise_display_api();
#endif
    exercise_lighting_menu();
    free(live);
    puts("PASS invalid macros, IDs, inactive last layer, unmapped macro and HID report checks");
}
