// Use the production state machine with a controllable clock and keyboard queue.
static _lock_t held_lock;
static dd_held active_keys;
static unsigned keyboard_q=1, free_reports=2, epoch;
static bool online=true, capturing;
static uint8_t reports[32][REPORT_LEN];
static unsigned sent;
static const char *notice;
static uint32_t dd_input_epoch(void){return epoch;}
static void dd_request_release(void){epoch++;}
static bool dd_testing(void){return capturing;}
static bool halBLEIsConnected(void){return online;}
static void oled_feedback(const char *message,unsigned ms){notice=message;}
static unsigned uxQueueSpacesAvailable(unsigned q){return free_reports;}
static unsigned waiting_reports;
static unsigned uxQueueMessagesWaiting(unsigned q){return waiting_reports;}
static int emit(unsigned queue,const uint8_t *report,unsigned wait){
    assert(queue==keyboard_q && !wait && sent<32);
    memcpy(reports[sent++],report,REPORT_LEN);
    return pdPASS;
}
#define xQueueSend emit
#include "program_playback.inc"
#undef xQueueSend

static void exercise_programs(void){
    const uint8_t mixed[]={DD_CHORD,2,0,224,15, DD_DELAY,250,0, DD_TEXT,5,0,'A','a','a','!','\n'};
    const uint8_t line[]={DD_TEXT,1,0,'x'};
    dd_program_bank bank={0};
    uint8_t big[DD_PROGRAM_BYTES];
    memset(big,'z',sizeof big);big[0]=DD_TEXT;big[1]=253;big[2]=7;
    assert(dd_program_set(&bank,3,big,sizeof big));
    assert(!dd_program_set(&bank,1,line,sizeof line));
    assert(dd_program_set(&bank,3,mixed,sizeof mixed));
    assert(dd_program_set(&bank,1,line,sizeof line));
    assert(!memcmp(bank.data+sizeof line,mixed,sizeof mixed));
    assert(dd_program_set(&bank,1,NULL,0));
    assert(!memcmp(bank.data,mixed,sizeof mixed) && bank.data[sizeof mixed]==0);
    assert(!dd_program_valid(mixed,sizeof mixed-1));
    assert(!dd_program_valid((uint8_t[]){DD_CHORD,2,0,4,4},5));
    assert(!dd_program_valid((uint8_t[]){DD_CHORD,1,0,200},4));
    assert(!dd_program_valid((uint8_t[]){DD_DELAY,255,255},3));
    assert(!dd_program_valid((uint8_t[]){DD_TEXT,1,0,128},4));
    assert(!dd_program_valid((uint8_t[]){99,1,0},3));
    uint8_t waits[99];
    for(unsigned i=0;i<33;i++)memcpy(waits+i*3,(uint8_t[]){DD_DELAY,1,0},3);
    assert(dd_program_valid(waits,96) && !dd_program_valid(waits,99));
    for(unsigned i=0;i<4;i++)memcpy(waits+i*3,(uint8_t[]){DD_DELAY,16,39},3);
    assert(dd_program_valid(waits,9) && !dd_program_valid(waits,12));
    dd_profile p=*live;
    profile_defaults(&p);
    p.macros=3;
    p.macro[1]=(dd_saved_macro){.name="Line",.keycode=505};
    p.macro[2]=(dd_saved_macro){.name="Mixed",.keycode=517};
    assert(dd_program_set(&p.programs,1,line,sizeof line));
    assert(dd_program_set(&p.programs,2,mixed,sizeof mixed));
    p.layer[0].right_encoder_map[0]=517;
    assert(dd_remove_macro(&p,1) && p.macro[1].keycode==517 && p.macros==2);
    assert(!profile_commit(&p));reboot();
    assert(dd_decode(&p,sizeof p) && !memcmp(&p,live,sizeof p));
    assert(dd_remove_macro(&p,1) && profile_commit(&p)!=ESP_OK); // still assigned
    assert(!dd_trigger_program(500)); // original chord
    for(unsigned ch=32;ch<127;ch++)assert(dd_us_key(ch).code[0]);
    assert(dd_us_key(9).code[0]==43 && dd_us_key(10).code[0]==40);
    assert(dd_trigger_program(517));dd_program_tick(0,true);
    assert((program_event&4095)==517*4+DD_RUNNING);
    assert(sent==2 && reports[0][0]==1 && reports[0][2]==15);
    dd_program_tick(30000,true);dd_program_tick(279999,true);assert(sent==2);
    for(unsigned i=0;i<6;i++)dd_program_tick(280000+i*30000,true);
    assert(!playback.data && sent==12);
    assert((program_event&4095)==517*4+DD_COMPLETED);
    assert(reports[2][0]==2 && reports[2][2]==4);
    assert(!reports[4][0] && reports[4][2]==4 && reports[6][2]==4);
    assert(reports[8][0]==2 && reports[8][2]==30 && reports[10][2]==40);
    for(unsigned i=1;i<sent;i+=2)assert(!memcmp(reports[i],(uint8_t[REPORT_LEN]){0},REPORT_LEN));
    assert(dd_trigger_program(517) && dd_cancel_press(3,true) && dd_cancel_press(3,false));
    assert(!playback.data && !strcmp(notice,"Macro cancelled"));
    assert((program_event&4095)==517*4+DD_CANCELLED);
    assert(dd_trigger_program(517) && dd_trigger_program(517) && !playback.data);
    assert(dd_trigger_program(517));epoch++;dd_program_tick(0,true);
    assert(!playback.data && sent==12);
    assert(dd_trigger_program(517));online=false;dd_program_tick(0,true);online=true;
    dd_program_tick(300000,true);assert(!playback.data && sent==12);
    assert(dd_trigger_program(517));free_reports=1;dd_program_tick(0,true);
    assert(!playback.data && sent==12);free_reports=2;
    assert(dd_trigger_program(517));current_layout++;dd_program_tick(0,true);current_layout--;
    assert(!playback.data && sent==12);
    assert(dd_trigger_program(517));waiting_reports=2;dd_program_tick(0,true);
    assert(playback.data && !playback.pos && sent==12);
    dd_program_tick(300000,true);assert(!playback.data && sent==12);
    waiting_reports=0;
    assert(dd_trigger_program(517));dd_program_tick(0,true);dd_program_tick(120000000,true);
    assert(!playback.data && sent==14 && (program_event&3)==DD_CANCELLED);
    assert(dd_trigger_program(517));capturing=true;dd_program_tick(0,true);capturing=false;
    assert(!playback.data && sent==14);
    active_keys.slot[0]=dd_resolve(224,dd_macros_list);
    assert(dd_trigger_program(517) && !playback.data && active_keys.slot[0].length==1);
    puts("PASS shared macro compaction, delays, text, releases, layers, cancellation and reconnect");
}
