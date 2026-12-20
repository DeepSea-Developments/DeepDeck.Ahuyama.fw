// OLED task only. Keep previews out of the stored profile, refresh their short
// lease while in the editor and relinquish it if a browser saves a newer edit.
typedef struct {
    uint32_t revision;
    rgb_mode_t led;
    dd_energy_settings prefs;
    bool energy,sampling;
    uint8_t fallback[3];
    uint8_t layer,slot,color[3];
} light_edit;

static light_edit light_preview;
static bool previewing;
static TickType_t refreshed;

static uint8_t *channels(light_edit *v);
static void send_preview(void)
{
    if(light_preview.sampling){
        uint8_t *rgb=channels(&light_preview);
        if(light_preview.slot && light_preview.slot<=16 && !(rgb[0] || rgb[1] || rgb[2]))
            rgb=light_preview.fallback;
        rgb_color_sample(rgb,light_preview.revision);
    }
    if(light_preview.energy)rgb_energy_preview(&light_preview.prefs,light_preview.revision);
    else if(light_preview.slot)rgb_preview_palette(&light_preview.led,light_preview.slot,light_preview.color);
    else rgb_publish(&light_preview.led,true);
    refreshed=xTaskGetTickCount();
}
static void preview(const light_edit *v)
{
    if(profile_revision()!=v->revision)return;
    light_preview=*v;
    previewing=true;
    send_preview();
}
static void refresh_lights(void)
{
    if(previewing && xTaskGetTickCount()-refreshed>=pdMS_TO_TICKS(1000)){
        if(profile_revision()!=light_preview.revision)end_preview();
        else send_preview();
    }
}
static void end_preview(void)
{
    if(!previewing)return;
    previewing=false;
    if(light_preview.sampling)rgb_color_sample(NULL,0);
    if(light_preview.energy)rgb_energy_preview(NULL,0);
    else rgb_sync_profile(&light_preview.led);
}
static light_edit active_light(void)
{
    light_edit v={.revision=profile_revision(),.layer=current_layout};
    nvs_load_led_mode(&v.led);
    return v;
}
static void preview_level(int value)
{
    light_edit v=active_light();
    v.led.brightness=value;
    preview(&v);
}
static void light_notice(const char *text)
{
    heading("Lighting","Press to return");
    u8g2_SetFont(&u8g2,u8g2_font_7x13B_tf);
    u8g2_DrawStr(&u8g2,2,39,text);
    u8g2_SendBuffer(&u8g2);
    while(!leaving && next_event()==MENU_NONE){}
}
static dd_key_color_t *palette_slot(dd_palette *p,unsigned slot)
{
    unsigned i=slot-1;
    return i==16?&p->layer_color:&p->key_map_colors[i/4][i%4];
}
static bool save_light(const light_edit *v)
{
    bool ok=false;
    if(v->energy)ok=profile_energy_at(v->prefs,v->revision)==ESP_OK;
    else if(!v->slot)ok=profile_led_at(v->led,v->revision)==ESP_OK;
    else{
        dd_profile *p=profile_copy();
        if(p && p->generation==v->revision && v->layer==current_layout && v->layer<p->count){
            dd_key_color_t *c=palette_slot(&p->palette[v->layer],v->slot);
            dd_key_color_t next={v->color[0],v->color[1],v->color[2]};
            if(!memcmp(c,&next,sizeof next))ok=true;
            else {*c=next;ok=profile_commit(p)==ESP_OK;}
        }
        free(p);
    }
    end_preview();
    if(!ok)light_notice("Save failed");
    return ok;
}

static bool on_tap(int mode)
{
    return mode==RGB_MODE_PULSATING || mode==RGB_MODE_REACTIVE ||
           mode==RGB_MODE_RIPPLE || mode==RGB_MODE_HEATMAP;
}
static int light_step(menu_event_t e,int coarse)
{
    return e==MENU_DOWN?1:e==MENU_UP?-1:e==MENU_NEXT?coarse:-coarse;
}

typedef enum { SPEED, SATURATION, LEVEL, RED, GREEN, BLUE, FADE_MS, DIM_TIME,
               DIM_LEVEL, OFF_TIME, COLOR, KEY_COLOR, HIGHLIGHT } light_field;
static uint8_t *channels(light_edit *v)
{
    return v->energy?v->prefs.color:v->slot?v->color:v->led.rgb;
}
static int field_value(light_edit *v,light_field f)
{
    switch(f){
    case SPEED:return ((255-v->led.speed)*100+127)/254;
    case SATURATION:return v->led.S;
    case LEVEL:return v->led.brightness;
    case RED:case GREEN:case BLUE:return channels(v)[f-RED];
    case FADE_MS:return v->prefs.fade_ms;
    case DIM_TIME:return v->prefs.dim_seconds;
    case DIM_LEVEL:return v->prefs.dim_percent;
    case OFF_TIME:return v->prefs.off_seconds;
    default:return 0;
    }
}
static void set_field(light_edit *v,light_field f,int n)
{
    switch(f){
    case SPEED:v->led.speed=255-(n*254+50)/100;break;
    case SATURATION:v->led.S=n;break;
    case LEVEL:v->led.brightness=n;break;
    case RED:case GREEN:case BLUE:channels(v)[f-RED]=n;break;
    case FADE_MS:v->prefs.fade_ms=n;break;
    case DIM_TIME:v->prefs.dim_seconds=n;break;
    case DIM_LEVEL:v->prefs.dim_percent=n;break;
    case OFF_TIME:v->prefs.off_seconds=n;break;
    default:break;
    }
}
static const char *const field_name[]={
    "Speed","Saturation","Brightness","Red","Green","Blue","Fade","Dim after",
    "Dim to","Off after","Color","Pick a key","Highlight"
};
static void value_text(char *text,int n,light_field f)
{
    if((f==DIM_TIME || f==OFF_TIME) && !n)strcpy(text,"Never");
    else snprintf(text,10,"%d%s",n,f==FADE_MS?"ms":f==DIM_TIME || f==OFF_TIME?"s":
                  f>=RED && f<=BLUE?"":"%");
}
static bool adjust(light_edit *v,light_field f)
{
    int low=0,high=100,coarse=10;
    bool percent=true;
    if(f>=RED && f<=BLUE){high=255;coarse=16;percent=false;}
    if(f==FADE_MS){low=100;high=3000;coarse=100;percent=false;}
    if(f==DIM_TIME || f==OFF_TIME){high=3600;coarse=60;percent=false;}
    if(f==DIM_LEVEL){low=1;high=90;}
    const light_edit original=*v;
    int saved=field_value(v,f),n=saved;
    xQueueReset(events);
    while(!leaving){
        *v=original;
        if(n!=saved)set_field(v,f,n);
        preview(v);
        if(percent)draw_level(&u8g2,field_name[f],n,saved);
        else{
            char value[10];
            value_text(value,n,f);
            heading(field_name[f],"L save          R cancel");
            u8g2_SetFont(&u8g2,u8g2_font_7x13B_tf);
            u8g2_DrawStr(&u8g2,(128-u8g2_GetStrWidth(&u8g2,value))/2,34,value);
            u8g2_DrawFrame(&u8g2,4,41,120,8);
            if(n)u8g2_DrawBox(&u8g2,6,43,(116*n+high-1)/high,4);
        }
        u8g2_SendBuffer(&u8g2);
        menu_event_t e;
        do e=next_event();while(e==MENU_NONE);
        if(e==MENU_HOME)break;
        if(e==MENU_SELECT)return true;
        int step=light_step(e,coarse);
        n+=step;
        // Never (0) is always reachable. Off must follow dim when both are set.
        if(f==DIM_TIME && v->prefs.off_seconds)high=v->prefs.off_seconds-1;
        if(f==OFF_TIME && n>0 && n<=v->prefs.dim_seconds){
            if(step>0 && v->prefs.dim_seconds==high){
                light_notice("Reduce dim time");
                return false;
            }
            n=step>0?v->prefs.dim_seconds+1:0;
        }
        if(n<low)n=low;
        if(n>high)n=high;
    }
    *v=original;
    return false;
}

// Convert only when entering the plane. Keep the two coordinates independent
// during rotation, including the hue at zero saturation.
static void mix_origin(const uint8_t c[3],int *hue,int *sat,int *peak)
{
    int r=c[0],g=c[1],b=c[2];
    int high=r>g?r:g,low=r<g?r:g;
    if(b>high)high=b;
    if(b<low)low=b;
    int range=high-low;
    *peak=high;
    *sat=high?(range*100+high/2)/high:0;
    if(!range){*hue=0;return;}
    int angle=high==r?60*(g-b):high==g?120*range+60*(b-r):240*range+60*(r-g);
    *hue=((angle+360*range+range/2)/range)%360;
}
static bool mix_color(light_edit *v)
{
    uint8_t *c=channels(v),original[3];
    memcpy(original,c,3);
    int h0,s0,peak;
    mix_origin(c,&h0,&s0,&peak);
    int hue=h0,sat=s0;
    bool neutral=s0==0;
    xQueueReset(events);
    while(!leaving){
        if(hue==h0 && sat==s0)memcpy(c,original,3);
        else{
            uint32_t r,g,b;
            hsv2rgb(hue,sat,100,&r,&g,&b);
            // Retain a custom RGB level. Pure black needs a visible starting level.
            unsigned level=peak?peak:255;
            c[0]=(r*level+127)/255;
            c[1]=(g*level+127)/255;
            c[2]=(b*level+127)/255;
        }
        preview(v);
        draw_mix(&u8g2,hue,sat);
        u8g2_SendBuffer(&u8g2);
        menu_event_t e;
        do e=next_event();while(e==MENU_NONE && profile_revision()==v->revision);
        if(e==MENU_HOME || profile_revision()!=v->revision)break;
        if(e==MENU_SELECT)return true;
        if(e==MENU_DOWN || e==MENU_UP){
            hue=(hue+(e==MENU_DOWN?6:354))%360;
            if(neutral)sat=100;
        }else{
            sat+=e==MENU_NEXT?5:-5;
            if(sat>100)sat=100;
            if(sat<0)sat=0;
        }
        neutral=false;
    }
    memcpy(c,original,3);
    return false;
}

static const struct {const char *name;uint8_t rgb[3];} swatches[]={
    {"Sky",{91,220,255}},{"Mint",{25,230,170}},{"Gold",{252,217,97}},
    {"Orange",{255,137,78}},{"Rose",{255,82,107}},{"Pink",{238,119,255}},
    {"Purple",{147,109,255}},{"White",{255,255,255}},{"Red",{255,0,0}},
    {"Green",{0,255,0}},{"Blue",{0,0,255}},{"Black",{0,0,0}}
};
static bool edit_rgb(light_edit *v)
{
    uint8_t *c=channels(v);
    int channel=0;
    while(!leaving){
        char values[3][16];
        const char *items[]={values[0],values[1],values[2],"Save color","Cancel"};
        for(int i=0;i<3;i++)snprintf(values[i],16,"%s %u",field_name[RED+i],c[i]);
        channel=pick_item("RGB",items,5,channel);
        if(channel<0 || channel==4)return false;
        if(channel==3)return true;
        adjust(v,RED+channel);
        preview(v);
    }
    return false;
}

static bool custom_color(light_edit *v)
{
    static const char *const methods[]={"Hue & saturation","RGB","Back"};
    int method=0;
    while(!leaving && profile_revision()==v->revision){
        method=pick_item("Custom color",methods,3,method);
        if(method<0 || method==2 || profile_revision()!=v->revision)return false;
        // Keep each method's draft separate. Cancel restores the live sample too.
        light_edit draft=*v;
        if(method==0?mix_color(&draft):edit_rgb(&draft)){
            *v=draft;
            return true;
        }
        if(!leaving)preview(v);
    }
    return false;
}

static bool choose_color(light_edit *v)
{
    enum { N=sizeof swatches/sizeof *swatches };
    const char *names[N+2];
    names[0]="Custom color";
    int saved=0;
    uint8_t *c=channels(v),original[3];
    memcpy(original,c,3);
    v->sampling=true;
    for(int i=0;i<N;i++){
        names[i+1]=swatches[i].name;
        if(!memcmp(c,swatches[i].rgb,3))saved=i+1;
    }
    if(v->slot && v->slot<=16)names[N]="Use layer";
    names[N+1]="Back";
    int row=0;
    xQueueReset(events);
    while(!leaving){
        memcpy(c,row>0 && row<=N?swatches[row-1].rgb:original,3);
        preview(v);
        char title[16]="Color";
        if(v->slot && v->slot<=16)snprintf(title,sizeof title,"Key %u",v->slot);
        draw_menu_list(&u8g2,title,names,N+2,row,saved,false);
        u8g2_SendBuffer(&u8g2);
        menu_event_t e;
        do e=next_event();while(e==MENU_NONE);
        if(e==MENU_HOME)return false;
        if(e==MENU_SELECT){
            if(row==N+1)return false;
            if(row>0)return true;
            if(custom_color(v))return true;
            if(profile_revision()!=v->revision)return false;
        }else row=(row+light_step(e,3)+N+2)%(N+2);
    }
    return false;
}
static bool select_palette(light_edit *v,bool key)
{
    dd_palette p;
    palette_for_index(v->layer,&p);
    v->slot=17;
    if(key){
        selected_key=0;
        heading("Key colors","R cancel");
        u8g2_SetFont(&u8g2,u8g2_font_7x13B_tf);
        u8g2_DrawStr(&u8g2,4,38,"Tap a mapped key");
        u8g2_SendBuffer(&u8g2);
        while(!leaving && !selected_key)if(next_event()==MENU_HOME)return false;
        if(!selected_key || selected_key>16)return false;
        unsigned k=selected_key-1;
        if(!p.key_map[k/4][k%4]){light_notice("Key not mapped");return false;}
        v->slot=selected_key;
        v->fallback[0]=p.layer_color.r;
        v->fallback[1]=p.layer_color.g;
        v->fallback[2]=p.layer_color.b;
    }
    dd_key_color_t c=*palette_slot(&p,v->slot);
    v->color[0]=c.r;v->color[1]=c.g;v->color[2]=c.b;
    return true;
}
static void edit_fields(const char *title,unsigned mode,bool energy,const light_field *fields,int count)
{
    int row=0;
    while(!leaving){
        light_edit v=active_light();
        v.energy=energy;
        if(energy)v.revision=profile_energy(&v.prefs);
        else if(v.led.mode!=mode)return;
        if(mode==RGB_MODE_LAYER_COLOR && !energy)select_palette(&v,false);
        const char *names[5];
        char labels[4][MENU_CHAR_NUM];
        for(int i=0;i<count;i++){
            light_field f=fields[i];
            char value[10]="";
            if(f==COLOR){
                uint8_t *c=channels(&v);
                snprintf(value,sizeof value,"#%02X%02X%02X",c[0],c[1],c[2]);
            }else if(f==HIGHLIGHT)strcpy(value,v.prefs.highlight?"on":"off");
            else if(f!=KEY_COLOR)value_text(value,field_value(&v,f),f);
            snprintf(labels[i],sizeof labels[i],"%s %s",field_name[f],value);
            names[i]=labels[i];
        }
        names[count]="Back";
        row=pick_item(title,names,count+1,row);
        if(row<0 || row==count)return;
        if(profile_revision()!=v.revision)continue;
        light_field f=fields[row];
        bool apply=false;
        if(f==HIGHLIGHT){v.prefs.highlight=!v.prefs.highlight;apply=true;}
        else if(f==COLOR || f==KEY_COLOR){
            if(f==KEY_COLOR && !select_palette(&v,true))continue;
            apply=choose_color(&v);
        }else{
            v.slot=0;
            apply=adjust(&v,f);
        }
        if(apply)save_light(&v);
        else end_preview();
    }
}

static menu_ret menu_highlight(void)
{
    const light_field fields[]={HIGHLIGHT,FADE_MS,COLOR};
    edit_fields("Key highlight",0,true,fields,3);
    return mret_none;
}
static menu_ret menu_idle(void)
{
    const light_field fields[]={DIM_TIME,DIM_LEVEL,OFF_TIME};
    edit_fields("Idle lights",0,true,fields,3);
    return mret_none;
}

static menu_ret menu_effects(void)
{
    enum { N=sizeof menu_led_mode_values/sizeof *menu_led_mode_values };
    _Static_assert(N+1==sizeof menu_led_mode/sizeof *menu_led_mode,"Effect labels");
    const char *names[N+1];
    for(int i=0;i<=N;i++)names[i]=menu_led_mode[i];
    while(!leaving){
        light_edit v=active_light();
        int saved=0;
        for(int i=0;i<N;i++)if(menu_led_mode_values[i]==v.led.mode)saved=i;
        int row=saved;
        xQueueReset(events);
        while(!leaving){
            if(row==N)end_preview();
            else{
                if(profile_effect(menu_led_mode_values[row],&v.led)!=ESP_OK){
                    end_preview();
                    return mret_none;
                }
                preview(&v);
            }
            bool tap=row<N && on_tap(v.led.mode);
            const char *hint=tap?"Tap keys":"LED effect";
            if(row<N && v.led.mode){
                if(!v.led.brightness)hint="Level 0%";
                else if(((tap && v.led.mode!=RGB_MODE_HEATMAP) || v.led.mode==RGB_MODE_SOLID ||
                         v.led.mode==RGB_MODE_SOLID_MAPPED || v.led.mode==RGB_MODE_BREATHING) &&
                         !(v.led.rgb[0] || v.led.rgb[1] || v.led.rgb[2]))hint="Color black";
            }
            draw_menu_list(&u8g2,hint,names,N+1,row,saved,false);
            u8g2_SendBuffer(&u8g2);
            menu_event_t e;
            do e=next_event();while(e==MENU_NONE && profile_revision()==v.revision);
            if(e==MENU_HOME || (e==MENU_SELECT && row==N)){
                end_preview();
                return mret_none;
            }
            if(profile_revision()!=v.revision){end_preview();break;}
            if(e!=MENU_SELECT){row=(row+light_step(e,3)+N+1)%(N+1);continue;}
            if(!save_light(&v))break;
            int m=v.led.mode;
            if(m==RGB_MODE_OFF)return mret_none;
            light_field fields[3];
            int n=0;
            bool spectrum=m==RGB_MODE_PROGRESSIVE || m==RGB_MODE_SPARKS || m==RGB_MODE_WAVE;
            if(tap || spectrum || m==RGB_MODE_BREATHING)fields[n++]=SPEED;
            if(spectrum)fields[n++]=SATURATION;
            else if(m!=RGB_MODE_HEATMAP)fields[n++]=m==RGB_MODE_KEY_COLOR?KEY_COLOR:COLOR;
            fields[n++]=LEVEL;
            char title[16];
            snprintf(title,sizeof title,"%.11s%s",names[row],tap?" Tap":"");
            edit_fields(title,m,false,fields,n);
            break;
        }
    }
    end_preview();
    return mret_none;
}
