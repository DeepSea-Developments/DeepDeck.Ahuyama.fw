#include "../components/rgb_led/src/energy_frame.h"
static void exercise_energy(void)
{
    dd_energy_settings raw={0};
    assert(dd_energy_valid(&raw));
    dd_energy_settings v=dd_energy_resolve(raw);
    assert(!v.highlight && v.fade_ms==400 && v.color[0]==255 && dd_idle_level(&v,INT64_MAX)==100);
    raw.highlight=1;
    assert(!dd_energy_valid(&raw));
    v.highlight=1;v.dim_seconds=5;v.off_seconds=10;
    assert(dd_energy_valid(&v));
    assert(dd_idle_level(&v,4999999)==100 && dd_idle_level(&v,5000000)==20);
    assert(dd_idle_level(&v,9999999)==20 && dd_idle_level(&v,10000000)==0);
    dd_energy_frame frame={0};
    assert(dd_energy_step(&frame,&v,0,0,0x8001,false,true));
    uint32_t r=0,g=0,b=255;
    dd_energy_overlay(&frame,15,&r,&g,&b);
    assert(r==255 && g==255 && b==255);
    assert(dd_energy_step(&frame,&v,200000,200,1,false,true));
    assert(frame.remaining[0]==400 && frame.remaining[15]==200);
    r=0;g=255;b=0; // A layer change supplies a different base mid-fade.
    dd_energy_overlay(&frame,15,&r,&g,&b);
    assert(r==128 && g==255 && b==128);
    assert(dd_energy_step(&frame,&v,600000,400,0,false,true));
    r=17;g=32;b=95;
    dd_energy_overlay(&frame,0,&r,&g,&b);
    assert(r==17 && g==32 && b==95 && !frame.remaining[15]);
    assert(!dd_energy_step(&frame,&v,620000,20,0,false,true));
    assert(dd_energy_step(&frame,&v,5200000,4580,0,false,true) && frame.level==20);
    assert(dd_energy_step(&frame,&v,10200000,5000,0,false,true) && !frame.level);
    assert(dd_energy_step(&frame,&v,10220000,20,0,true,true) && frame.level==100);
    dd_energy_step(&frame,&v,10240000,20,1,false,false);
    assert(!frame.remaining[0]); // Off never reveals an overlay.
    for(unsigned mode=1;mode<DD_EFFECTS;mode++)if(dd_animated(mode)){
        rgb_mode_t led=live->effects[mode];
        dd_animation anim={0};
        dd_advance(&anim,&led,1,20);
        uint32_t phase=anim.phase;
        dd_energy_step(&frame,&v,11000000,20,1,false,true);
        dd_pixel(&anim,&led,0,&r,&g,&b);
        dd_energy_overlay(&frame,0,&r,&g,&b);
        assert(r==255 && g==255 && b==255);
        dd_advance(&anim,&led,0,400);
        assert(phase!=anim.phase);
        dd_energy_step(&frame,&v,11400000,400,0,false,true);
        dd_pixel(&anim,&led,0,&r,&g,&b);
        uint32_t rr=r,gg=g,bb=b;
        dd_energy_overlay(&frame,0,&r,&g,&b);
        assert(r==rr && g==gg && b==bb);
    }
    v.dim_seconds=10;
    assert(profile_energy_at(v,profile_revision())==ESP_ERR_INVALID_ARG);
    v.dim_seconds=0;
    assert(dd_idle_level(&v,9999999)==100 && dd_idle_level(&v,10000000)==0);
    v.dim_seconds=5;v.off_seconds=0;
    assert(dd_idle_level(&v,INT64_MAX)==20);
    uint32_t rev=profile_revision();
    rgb_mode_t original=live->led;
    uint16_t timeout=live->timeout;
    assert(profile_energy_at(v,rev)==ESP_OK);
    assert(profile_energy_at(v,rev)==ESP_ERR_INVALID_STATE);
    assert(profile_energy_at(v,rev+1)==ESP_OK && profile_revision()==rev+1);
    reboot();
    assert(profile_energy(&raw)==rev+1 && !memcmp(&v,&raw,sizeof v));
    assert(!memcmp(&original,&live->led,sizeof original) && timeout==live->timeout);
    assert(profile_undo()==ESP_OK && !live->energy.highlight);
    puts("PASS energy overlay, independent fades, active frames, idle stages, wake, revision, reboot and undo");
}

#ifdef DD_TEST_BEHAVIOR_API
#define ROWS MATRIX_ROWS
#define COLS MATRIX_COLS
#include "colors.inc"
#undef ROWS
#undef COLS
enum {HTTPD_400_BAD_REQUEST=400};
static bool matches_revision(httpd_req_t *req,uint32_t rev){return req->revision==rev;}
static int revision_conflict(httpd_req_t *req){return 412;}
static bool preview_on;
static void rgb_energy_preview(dd_energy_settings *v,uint32_t rev){preview_on=v!=NULL;}
#include "energy_api.inc"
static void exercise_energy_api(void)
{
    httpd_req_t req={.method=HTTP_GET,.uri="/api/energy",.revision=profile_revision()};
    assert(energy_api(&req)==200 && strstr(response,"\"highlight\":false"));
    req.method=HTTP_POST;
    req.json="{\"highlight\":true}";
    assert(energy_api(&req)==400);
    #define PARAMS "\"highlight\":true,\"color\":\"#00ef77\",\"fadeMs\":220,\"dimSeconds\":30,\"dimPercent\":10"
    req.json="{" PARAMS ",\"offSeconds\":30}";
    assert(energy_api(&req)==400);
    req.json="{" PARAMS ",\"offSeconds\":60,\"preview\":true}";
    assert(energy_api(&req)==200 && preview_on && profile_revision()==req.revision);
    req.json="{" PARAMS ",\"offSeconds\":60}";
    #undef PARAMS
    assert(energy_api(&req)==200 && !preview_on && profile_revision()==req.revision+1);
    assert(energy_api(&req)==412);
    req.method=HTTP_GET;
    assert(energy_api(&req)==200 && strstr(response,"#00ef77"));
    free(response);response=NULL;
    puts("PASS energy API preview, validation, storage and stale revision rejection");
}
#endif
