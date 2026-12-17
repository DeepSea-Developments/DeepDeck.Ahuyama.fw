// Non-blocking playback on the existing 10 ms main task. All producers take
// held_lock. Each tap and its release are sent atomically before the next step.
// No text crosses a disconnect, diagnostic transition or layer change.
typedef struct {
    uint8_t *data;
    unsigned size,pos,text;
    uint32_t epoch;
    uint16_t id;
    uint8_t layer;
    int64_t due,expires;
} dd_player;
static dd_player playback;
enum {DD_RUNNING=1, DD_COMPLETED, DD_CANCELLED};
static uint32_t program_event;
// Only code, status and a wrapping serial number are exposed to the owner.
// Writers have held_lock. The HTTP task reads a single atomic snapshot.
static void dd_emit_program(unsigned id,unsigned status)
{
    uint32_t previous=__atomic_load_n(&program_event,__ATOMIC_RELAXED);
    __atomic_store_n(&program_event,((previous+4096u)&~4095u)|(id<<2)|status,__ATOMIC_RELEASE);
}

static dd_chord dd_us_key(uint8_t ch)
{
    unsigned key=0;
    bool shift=false;
    if(ch>='A' && ch<='Z'){shift=true;ch+='a'-'A';}
    if(ch>='a' && ch<='z')key=4+ch-'a';
    else if(ch=='\n')key=40;
    else if(ch=='\t')key=43;
    else if(ch==' ')key=44;
    else{
        const char *plain="1234567890-=[]\\;'`,./";
        const char *upper="!@#$%^&*()_+{}|:\"~<>?";
        const uint8_t usage[]={30,31,32,33,34,35,36,37,38,39,45,46,47,48,49,51,52,53,54,55,56};
        for(unsigned i=0;i<sizeof usage;i++){
            if(ch==plain[i] || ch==upper[i]){key=usage[i];shift=ch==upper[i];break;}
        }
    }
    return (dd_chord){.code={key,225},.length=shift?2:1};
}

static void dd_end_program(bool complete)
{
    dd_emit_program(playback.id,complete?DD_COMPLETED:DD_CANCELLED);
    free(playback.data);
    playback=(dd_player){0};
    oled_feedback(complete?"Macro complete":"Macro cancelled",1300);
}

static bool dd_trigger_program(uint16_t action)
{
#ifdef DD_BENCH_USB
    if(fixture_mode())return false;
#endif
    if(action<MACRO_BASE_VAL || action>MACRO_HOLD_MAX_VAL)return false;
    uint32_t epoch=dd_input_epoch();
    uint8_t layer=current_layout;
    uint8_t *data=NULL;
    unsigned size=profile_program_snapshot(action,&data);
    if(!size)return false;
    if(playback.data){
        free(data);
        dd_end_program(false);
        return true;
    }
    const char *error=NULL;
    if(!data)error="Macro memory full";
    else if(!halBLEIsConnected() || !keyboard_q || dd_testing() || epoch!=dd_input_epoch())error="Macro unavailable";
    // Never combine arbitrary text with an unrelated physical modifier.
    for(unsigned i=0;i<MATRIX_ROWS*MATRIX_COLS;i++)
        if(active_keys.slot[i].length)error="Release keys first";
    if(error){
        free(data);
        dd_emit_program(action,DD_CANCELLED);
        oled_feedback(error,1300);
    }else{
        playback=(dd_player){.data=data,.size=size,.epoch=epoch,.layer=layer,.id=action};
        dd_emit_program(action,DD_RUNNING);
        oled_feedback("Macro running",120000);
    }
    return true;
}

static inline bool dd_cancel_press(unsigned pos,bool down)
{
    static uint16_t captured;
    if(pos>=16)return false;
    uint16_t bit=1u<<pos;
    if(!down){
        bool consumed=(captured&bit)!=0;
        captured&=~bit;
        return consumed;
    }
    captured&=~bit;
    _lock_acquire(&held_lock);
    if(playback.data){
        dd_end_program(false);
        captured|=bit;
    }
    _lock_release(&held_lock);
    return (captured&bit)!=0;
}

static inline void dd_program_tick(int64_t now,bool normal)
{
    _lock_acquire(&held_lock);
    dd_player *s=&playback;
    if(!s->data)goto done;
    if(!s->expires){
        s->due=now;
        s->expires=now+120000000LL;
    }
    if(!normal || !halBLEIsConnected() || dd_testing() || s->epoch!=dd_input_epoch() ||
       s->layer!=current_layout || now>=s->expires)goto cancel;
    for(unsigned i=0;i<MATRIX_ROWS*MATRIX_COLS;i++)
        if(active_keys.slot[i].length)goto cancel;
    if(now<s->due)goto done;
    // Let BLE drain the previous press/release before sending anything else.
    // This bounds outstanding input even if the radio stops consuming reports.
    if(uxQueueMessagesWaiting(keyboard_q)){
        if(now-s->due>=300000)goto cancel;
        goto done;
    }
    if(s->pos==s->size){
        dd_end_program(true);
        goto done;
    }
    // Parse only programs validated at write/restore. Consume a single
    // character at a time and never catch up by bursting after a long frame.
    dd_chord tap={0};
    if(!s->text){
        const uint8_t *op=s->data+s->pos;
        unsigned arg=dd_arg(op);
        s->pos+=3;
        if(*op==DD_DELAY){
            s->due=now+(int64_t)arg*1000;
            goto done;
        }
        if(*op==DD_TEXT)s->text=arg;
        else{
            tap.length=arg;
            for(unsigned i=0;i<arg;i++)tap.code[i]=s->data[s->pos++];
        }
    }
    if(s->text){
        s->text--;
        tap=dd_us_key(s->data[s->pos++]);
    }
    uint8_t press[REPORT_LEN], release[REPORT_LEN];
    if(!dd_compose(&active_keys,&tap,press) || !dd_compose(&active_keys,NULL,release) ||
       uxQueueSpacesAvailable(keyboard_q)<2)goto cancel;
    if(xQueueSend(keyboard_q,press,0)!=pdPASS || xQueueSend(keyboard_q,release,0)!=pdPASS){
        dd_request_release();
        goto cancel;
    }
    s->due=now+30000;
    goto done;
cancel:
    dd_end_program(false);
done:
    _lock_release(&held_lock);
}
