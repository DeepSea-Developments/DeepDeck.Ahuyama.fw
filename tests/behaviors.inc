typedef struct {unsigned count,code,choices;dd_held held;} behavior_output;
static void collect(void *arg,dd_behavior_op op,unsigned pos,uint16_t code)
{
    behavior_output *out=arg;
    if(op==BEH_HINT){out->choices=code;return;}
    if(op==BEH_TAP){out->count++;out->code=code;return;}
    out->held.slot[pos]=dd_resolve(op==BEH_DOWN?code:0,dd_macros_list);
}
static void exercise_behaviors(void)
{
    memset(disk,0,sizeof disk);
    reboot();
    dd_behavior_bank b;
    uint16_t code;
    uint32_t epoch=profile_behaviors(0,&b,0,&code);
    assert(epoch && b.dance[0].action[2]==169 && !b.dance[1].id);
    assert(b.dual[0].hold==224 && b.dual[1].hold==31 && b.leader[0].len==5);
    assert(dd_behavior_valid(live->behaviors));
    dd_behavior_state s={0};
    behavior_output out={0};
#define EDGE(pos,k,down,now) dd_behavior_key(&s,&b,pos,k,down,now,collect,&out)
#define TICK(now) dd_behavior_tick(&s,&b,now,false,collect,&out)
    for(unsigned n=1;n<=4;n++){
        out.count=0;
        unsigned t=100;
        for(unsigned i=0;i<n;i++){
            assert(EDGE(6,601,true,t));
            assert(EDGE(6,601,false,t+40));
            t+=189;
        }
        TICK(t);
        assert(!out.count);
        TICK(t+1);
        TICK(t+20);
        assert(out.count==(n<4));
        if(n<4)assert(out.code==(n==1?171:n==2?168:169));
    }
    EDGE(6,601,true,10);EDGE(6,601,false,20);EDGE(6,601,true,170);
    assert(out.count==1 && out.code==171);
    EDGE(6,601,false,180);assert(!EDGE(3,4,true,190));
    assert(out.count==2);
    EDGE(6,601,true,200);EDGE(6,601,false,220);
    assert(!EDGE(3,402,true,230));TICK(400);
    assert(out.count==2);
    EDGE(7,649,true,500);EDGE(7,649,false,520);TICK(700);
    assert(out.count==2);
    EDGE(8,651,true,100);EDGE(8,651,false,599);
    assert(out.count==3 && out.code==41);
    EDGE(8,651,true,600);TICK(1100);
    assert(out.held.slot[8].code[0]==224);
    EDGE(8,651,false,1120);
    assert(!out.held.slot[8].length && out.count==3);
    EDGE(8,651,true,UINT32_MAX-30);
    assert(!EDGE(3,4,true,20) && out.held.slot[8].code[0]==224);
    out.held.slot[2]=dd_resolve(224,dd_macros_list);
    dd_chord letter=dd_resolve(4,dd_macros_list);
    uint8_t report[REPORT_LEN];
    assert(dd_compose(&out.held,&letter,report) && report[0]==1 && report[2]==4);
    dd_cancel_behaviors(&s,collect,&out);
    assert(!out.held.slot[8].length && out.held.slot[2].length);
    assert(EDGE(8,4,false,30) && out.count==3);
    assert(dd_compose(&out.held,NULL,report) && report[0]==1 && !report[2]);
    assert(EDGE(11,701,true,40) && out.choices==1);
    assert(EDGE(11,701,false,50));
    for(unsigned i=0;i<5;i++){
        unsigned pos=legacy_path[i];
        assert(EDGE(pos,651,true,100+i*30));
        assert(EDGE(pos,651,false,110+i*30));
        if(i<4)assert(out.choices==(1u<<legacy_path[i+1]) && out.count==3);
    }
    assert(!out.choices && out.count==4 && out.code==30);
    EDGE(11,701,true,400);EDGE(11,701,false,420);
    EDGE(11,701,true,450);EDGE(11,701,false,470);
    assert(!out.choices && !s.candidates);
    EDGE(11,701,true,500);EDGE(11,701,false,520);
    assert(EDGE(8,651,true,550));assert(EDGE(8,651,false,570));
    assert(out.count==4 && !s.candidates);
    EDGE(11,701,true,600);EDGE(11,701,false,620);
    TICK(2100);assert(!s.candidates && !out.choices);
    EDGE(8,651,true,2110);EDGE(8,651,false,2120);
    assert(out.count==5 && out.code==41);
#undef TICK
#undef EDGE
    puts("PASS grouped tap counts, boundary timing, rollover, chording, isolated releases and leader cancellation");

    dd_profile p=*live;
    dd_behavior_change d={.id=607,.name="Deck",.ms=200,.count={1,2},.taps={171,500}};
    assert(dd_behavior_edit(&p,&d,DD_CREATE,0,1));
    assert(!dd_behavior_edit(&p,&d,DD_CREATE,0,1));
    assert(!dd_behavior_edit(&p,&d,DD_DELETE,-1,0));
    assert(dd_behavior_uses(p.behaviors,500) && !dd_remove_macro(&p,0));
    dd_behavior_change m={.id=660,.name="Space",.ms=250,.tap=44,.hold=225};
    assert(dd_behavior_edit(&p,&m,DD_CREATE,0,6));
    dd_behavior_change l={.id=705,.name="Leader",.ms=1200,.action=500,.path={1,2,3},.length=3};
    assert(dd_behavior_edit(&p,&l,DD_CREATE,0,9));
    assert(profile_commit(&p)==ESP_OK);
    reboot();
    assert(dd_decode(&p,sizeof p) && !memcmp(p.behaviors,live->behaviors,1024));
    assert(live->layer[0].key_map[0][1]==607 && live->layer[0].key_map[1][2]==660 &&
           live->layer[0].key_map[2][1]==701);
    dd_profile backup=*live;
    l.id=702;l.length=2;
    assert(!dd_behavior_edit(&p,&l,DD_CREATE,-1,0));
    l.length=4;
    assert(!dd_behavior_edit(&p,&l,DD_CREATE,-1,0));
    l.path[0]=16;
    assert(!dd_behavior_edit(&p,&l,DD_CREATE,-1,0));
    d.count[1]=1;
    assert(!dd_behavior_edit(&p,&d,DD_UPDATE,-1,0));
    m.ms=50;
    assert(!dd_behavior_edit(&p,&m,DD_UPDATE,-1,0));
    m.ms=220;m.hold=168;
    assert(!dd_behavior_edit(&p,&m,DD_UPDATE,-1,0));
    m.hold=224;m.tap=599;
    assert(!dd_behavior_edit(&p,&m,DD_UPDATE,-1,0));
    p=backup;
    assert(dd_behavior_edit(&p,&d,DD_CLEAR,0,1));
    assert(dd_behavior_edit(&p,&d,DD_DELETE,-1,0));
    assert(profile_commit(&p)==ESP_OK && !profile_undo());
    reboot();
    assert(!memcmp(live->behaviors,backup.behaviors,1024) && live->layer[0].key_map[0][1]==607);
    puts("PASS migrate advanced presets, reject unsafe edits, assign, protect references, backup, reboot and undo");
}
