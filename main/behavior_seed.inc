// Earlier profiles kept these lists in their own NVS namespaces. Import once
// into the live image. The first normal save persists the new records, and old
// firmware can still read the untouched namespaces.
static void seed_behaviors(dd_profile *p)
{
    dd_behavior_bank b={.tag=DD_BEHAVIOR_TAG,.timeout=1500};
    unsigned n=0;
    for(size_t i=0;i<dd_tapdance_list.size && n<DD_TD;i++){
        const dd_tapdance *old=&dd_tapdance_list.item[i];
        if(old->keycode<601 || old->keycode>650)continue;
        dd_dance *d=&b.dance[n];
        *d=(dd_dance){.id=old->keycode-600,.ms=INTERVAL_TIMEOUT};
        memcpy(d->name,old->name,sizeof d->name);
        for(unsigned j=0;j<6 && old->tap_list[j];j++){
            d->count[j]=old->tap_list[j];
            d->action[j]=old->keycode_list[j];
            if(!dd_known(p,d->action[j]))d->action[j]=0;
        }
        if(dd_valid_bank(&b))n++;
        else *d=(dd_dance){0};
    }
    n=0;
    for(size_t i=0;i<dd_modtap_list.size && n<DD_MT;i++){
        const dd_modtap *old=&dd_modtap_list.item[i];
        if(old->keycode<651 || old->keycode>700)continue;
        dd_dual *m=&b.dual[n];
        *m=(dd_dual){.id=old->keycode-650,.ms=LONG_PRESS_TIMEOUT,
                     .tap=old->keycode_short,.hold=old->keycode_long};
        memcpy(m->name,old->name,sizeof m->name);
        if(dd_valid_bank(&b) && dd_known(p,m->tap))n++;
        else *m=(dd_dual){0};
    }
    n=0;
    for(size_t i=0;i<dd_leaderkey_list.size && n<DD_LK;i++){
        const dd_leaderkey *old=&dd_leaderkey_list.item[i];
        if(!old->sequence || !old->sequence_len || old->sequence_len>10)continue;
        dd_sequence *s=&b.leader[n];
        s->action=old->keycode;
        memcpy(s->name,old->name,sizeof s->name);
        for(unsigned j=0;j<old->sequence_len && old->sequence[j]<16;j++)dd_add_step(s,old->sequence[j]);
        if(s->len==old->sequence_len && dd_valid_bank(&b) && dd_known(p,s->action))n++;
        else *s=(dd_sequence){0};
    }
    memset(p->behaviors,0,sizeof p->behaviors);
    memcpy(p->behaviors,&b,sizeof b);
}
