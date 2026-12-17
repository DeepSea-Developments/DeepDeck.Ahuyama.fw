// Optional host test with the real ESP-IDF cJSON implementation.
#include "cJSON.h"
#include "in_range.inc"
typedef struct {const char *uri,*json;unsigned method,revision;} httpd_req_t;
enum { HTTP_GET, HTTP_POST, HTTPD_500_INTERNAL_SERVER_ERROR=500 };
static int httpd_resp_send_err(httpd_req_t *req,int code,const char *message){return code;}
static cJSON *read_object(httpd_req_t *req,unsigned limit)
{
    return strlen(req->json)<=limit?cJSON_Parse(req->json):NULL;
}
static int bad_input(httpd_req_t *req){return 400;}
static int profile_write(httpd_req_t *req,dd_profile *p)
{
    return req->revision==p->generation?profile_commit(p):ESP_ERR_INVALID_STATE;
}
static int apply_result(httpd_req_t *req,int result,const char *uuid)
{
    return result==ESP_OK?200:result==ESP_ERR_INVALID_STATE?412:400;
}
static char *response;
static int respond_json(httpd_req_t *req,cJSON *body)
{
    free(response);
    response=cJSON_PrintUnformatted(body);
    cJSON_Delete(body);
    assert(response);
    return 200;
}
#include "behavior_api.inc"
static void exercise_behavior_api(void)
{
    memset(disk,0,sizeof disk);
    reboot();
    httpd_req_t req={.method=HTTP_GET,.uri="/api/behaviors",.revision=profile_revision()};
    assert(behavior_api(&req)==200 && strstr(response,"\"Music\""));
    req.method=HTTP_POST;
    const char *invalid[]={
        "{}","[1]","null",
        "{\"id\":602,\"name\":\"No taps\",\"ms\":200,\"taps\":[],\"op\":\"create\"}",
        "{\"id\":602,\"name\":\"Bad\",\"ms\":200,\"taps\":[[1,4],[1,5]],\"op\":\"create\"}",
        "{\"id\":602,\"name\":\"Bad\",\"ms\":200,\"taps\":[[1,601]],\"op\":\"create\"}",
        "{\"id\":657,\"name\":\"Bad\",\"ms\":200,\"hold\":224,\"tap\":41.5,\"op\":\"create\"}",
        "{\"id\":657,\"name\":\"Bad\",\"ms\":200,\"hold\":171,\"tap\":41,\"op\":\"create\"}",
        "{\"id\":702,\"name\":\"Bad\",\"ms\":800,\"action\":40,\"path\":[0,5],\"op\":\"create\"}",
        "{\"id\":702,\"name\":\"Bad\",\"ms\":800,\"action\":40,\"path\":[1,16],\"op\":\"create\"}"
    };
    for(unsigned i=0;i<sizeof invalid/sizeof *invalid;i++){
        req.json=invalid[i];
        assert(behavior_api(&req)==400 && req.revision==profile_revision());
    }
    req.json="{\"id\":602,\"name\":\"Mixer\",\"ms\":170,\"taps\":[[1,172],[3,500]],\"op\":\"create\",\"uuid\":\"aaa\",\"pos\":4}";
    assert(behavior_api(&req)==200 && live->layer[0].key_map[1][0]==602);
    req.json="{\"id\":657,\"name\":\"Escape Ctrl\",\"ms\":300,\"hold\":224,\"tap\":41,\"op\":\"create\"}";
    assert(behavior_api(&req)==412);
    req.revision=profile_revision();
    assert(behavior_api(&req)==200);
    req.revision=profile_revision();
    req.json="{\"id\":702,\"name\":\"Return\",\"ms\":800,\"action\":40,\"path\":[1,2],\"op\":\"create\"}";
    assert(behavior_api(&req)==200);
    reboot();
    req.method=HTTP_GET;
    assert(behavior_api(&req)==200 && strstr(response,"\"taps\":[[1,172],[3,500]]"));
    req.uri="/api/tapdance";
    assert(behavior_api(&req)==200 && strstr(response,"\"keycode_list\":[172,500]") && strstr(response,"\"tap_list\":[1,3]"));
    req.uri="/api/modtap";
    assert(behavior_api(&req)==200 && strstr(response,"\"keycode\":657,\"name\":\"Escape Ctrl\""));
    req.uri="/api/leaderkey";
    assert(behavior_api(&req)==200 && strstr(response,"\"sequence\":[1,2]"));
    free(response);response=NULL;
    puts("PASS advanced cJSON API, invalid writes, revision conflict, restart and legacy views");
}
