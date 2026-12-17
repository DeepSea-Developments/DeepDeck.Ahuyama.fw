#include "behavior_edit.h"

static cJSON *behavior_row(cJSON *items,unsigned id,const char *name,unsigned ms,bool legacy)
{
    cJSON *row=cJSON_CreateObject();
    cJSON_AddItemToArray(items,row);
    cJSON_AddNumberToObject(row,legacy?"keycode":"id",id);
    cJSON_AddStringToObject(row,"name",name);
    if(!legacy)cJSON_AddNumberToObject(row,"ms",ms);
    return row;
}

static esp_err_t behavior_list(httpd_req_t *req)
{
    dd_profile *p=profile_copy();
    if(!p)return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Memory");
    dd_behavior_bank b;
    memcpy(&b,p->behaviors,sizeof b);
    unsigned revision=p->generation;
    free(p);
    // The read-only compatibility routes must reflect current definitions,
    // not the untouched pre-v3 NVS lists used during migration.
    bool td=!strncmp(req->uri,"/api/tapdance",13);
    bool mt=!strncmp(req->uri,"/api/modtap",11);
    bool lk=!strncmp(req->uri,"/api/leaderkey",14);
    bool legacy=td||mt||lk;
    const char *key=td?"tapdance":mt?"modtap":lk?"leaderkey":"items";
    cJSON *o=cJSON_CreateObject(),*items=cJSON_AddArrayToObject(o,key);
    if(!legacy){
        cJSON_AddNumberToObject(o,"revision",revision);
        cJSON_AddNumberToObject(o,"timeout",b.timeout);
    }
    for(unsigned i=0;!mt && !lk && i<DD_TD;i++){
        const dd_dance *d=b.dance+i;
        if(!d->id)continue;
        cJSON *row=behavior_row(items,600+d->id,d->name,d->ms,legacy);
        cJSON *taps=cJSON_AddArrayToObject(row,td?"tap_list":"taps");
        cJSON *actions=td?cJSON_AddArrayToObject(row,"keycode_list"):NULL;
        for(unsigned j=0;j<6;j++)if(d->count[j]){
            if(td){
                cJSON_AddItemToArray(taps,cJSON_CreateNumber(d->count[j]));
                cJSON_AddItemToArray(actions,cJSON_CreateNumber(d->action[j]));
            }else{
                int pair[]={d->count[j],d->action[j]};
                cJSON_AddItemToArray(taps,cJSON_CreateIntArray(pair,2));
            }
        }
    }
    for(unsigned i=0;!td && !lk && i<DD_MT;i++){
        const dd_dual *m=b.dual+i;
        if(!m->id)continue;
        cJSON *row=behavior_row(items,650+m->id,m->name,m->ms,legacy);
        cJSON_AddNumberToObject(row,mt?"keycode_short":"tap",m->tap);
        cJSON_AddNumberToObject(row,mt?"keycode_long":"hold",m->hold);
    }
    for(unsigned i=0;!td && !mt && i<DD_LK;i++){
        const dd_sequence *s=b.leader+i;
        if(!s->len)continue;
        cJSON *row=behavior_row(items,lk?s->action:DD_LEADER+i,s->name,b.timeout,legacy);
        if(!lk)cJSON_AddNumberToObject(row,"action",s->action);
        cJSON *path=cJSON_AddArrayToObject(row,lk?"sequence":"path");
        for(unsigned j=0;j<s->len;j++)cJSON_AddItemToArray(path,cJSON_CreateNumber(dd_step(s,j)));
    }
    return respond_json(req,o);
}

static bool behavior_parse(cJSON *obj,dd_profile *p)
{
    const char *op=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(obj,"op"));
    if(!op)return false;
    unsigned kind=!strcmp(op,"create")?DD_CREATE:!strcmp(op,"update")?DD_UPDATE:
                  !strcmp(op,"delete")?DD_DELETE:!strcmp(op,"clear")?DD_CLEAR:99;
    int layer=-1,pos=0;
    cJSON *target=cJSON_GetObjectItemCaseSensitive(obj,"uuid");
    if(target){
        cJSON *key=cJSON_GetObjectItemCaseSensitive(obj,"pos");
        if(!cJSON_IsString(target) || !in_range(key,0,15))return false;
        pos=key->valueint;
        layer=dd_find(p,target->valuestring);
        if(layer<0)return false;
    }
    dd_behavior_change v={0};
    if(kind==DD_CLEAR)return dd_behavior_edit(p,&v,kind,layer,pos);
    cJSON *id=cJSON_GetObjectItemCaseSensitive(obj,"id");
    if(!in_range(id,601,715))return false;
    v.id=id->valueint;
    if(kind==DD_DELETE)return dd_behavior_edit(p,&v,kind,layer,pos);
    const char *name=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(obj,"name"));
    cJSON *ms=cJSON_GetObjectItemCaseSensitive(obj,"ms");
    if(!name || strlen(name)>12 || !in_range(ms,100,5000))return false;
    strcpy(v.name,name);
    v.ms=ms->valueint;
    if(v.id<=650){
        cJSON *taps=cJSON_GetObjectItemCaseSensitive(obj,"taps");
        if(!cJSON_IsArray(taps) || cJSON_GetArraySize(taps)>6)return false;
        for(int i=0;i<cJSON_GetArraySize(taps);i++){
            cJSON *pair=cJSON_GetArrayItem(taps,i);
            cJSON *count=cJSON_GetArrayItem(pair,0),*code=cJSON_GetArrayItem(pair,1);
            if(!cJSON_IsArray(pair) || cJSON_GetArraySize(pair)!=2 ||
               !in_range(count,1,255) || !in_range(code,1,600))return false;
            v.count[i]=count->valueint;
            v.taps[i]=code->valueint;
        }
    }else if(v.id<=700){
        cJSON *tap=cJSON_GetObjectItemCaseSensitive(obj,"tap"),*hold=cJSON_GetObjectItemCaseSensitive(obj,"hold");
        if(!in_range(tap,1,600) || !in_range(hold,4,231))return false;
        v.tap=tap->valueint;
        v.hold=hold->valueint;
    }else{
        cJSON *path=cJSON_GetObjectItemCaseSensitive(obj,"path"),*code=cJSON_GetObjectItemCaseSensitive(obj,"action");
        if(!in_range(code,1,600) || !cJSON_IsArray(path) || cJSON_GetArraySize(path)>10)return false;
        v.action=code->valueint;
        cJSON *item;
        cJSON_ArrayForEach(item,path){
            if(!in_range(item,0,15))return false;
            v.path[v.length++]=item->valueint;
        }
    }
    return dd_behavior_edit(p,&v,kind,layer,pos);
}

static esp_err_t behavior_api(httpd_req_t *req)
{
    if(req->method==HTTP_GET)return behavior_list(req);
    cJSON *obj=read_object(req,512);
    if(!obj)return bad_input(req);
    dd_profile *p=profile_copy();
    if(!p){cJSON_Delete(obj);return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Memory");}
    bool valid=behavior_parse(obj,p);
    cJSON_Delete(obj);
    esp_err_t result=valid?profile_write(req,p):ESP_ERR_INVALID_ARG;
    free(p);
    return apply_result(req,result,NULL);
}
