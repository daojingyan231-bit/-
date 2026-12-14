#include "GreeVerify.h"
void GreeVerify_Init(GreeVerify *v)
{
    uint8_t i;
    v->started_ms=0u;v->serial=0u;v->reference=0;
    v->count=0u;v->max_diff_us=0u;v->max_diff_index=0u;
    v->status=GREE_V_IDLE;v->pending=GREE_V_NONE;v->decode_error=0u;
    for(i=0u;i<8u;++i){v->expected[i]=0u;v->received[i]=0u;}
}
uint8_t GreeVerify_Arm(GreeVerify *v,const uint8_t expected[8],
                       const uint16_t reference[139],uint32_t serial,uint32_t now)
{
    uint8_t i;
    if(v==0||reference==0||!GreeProtocol_Valid(expected))return 0u;
    GreeVerify_Init(v);v->reference=reference;v->serial=serial;v->started_ms=now;
    for(i=0u;i<8u;++i)v->expected[i]=expected[i];
    v->status=GREE_V_WAIT;
    return 1u;
}
void GreeVerify_Tick(GreeVerify *v,uint32_t now)
{
    if(v->status==GREE_V_WAIT && (uint32_t)(now-v->started_ms)>=GREE_VERIFY_WINDOW_MS)
        v->status=v->pending;
}
void GreeVerify_Feed(GreeVerify *v,const uint16_t *raw,uint16_t count,
                     uint32_t serial,uint32_t now)
{
    uint8_t data[8],i,error,same=1u;
    uint16_t j,difference;
    if(v->status!=GREE_V_WAIT)return;
    GreeVerify_Tick(v,now);
    if(v->status!=GREE_V_WAIT || (int32_t)(serial-v->serial)<=0)return;
    v->serial=serial;v->count=count;
    error=GreeProtocol_Decode(raw,count,data);v->decode_error=error;
    if(error){v->pending=GREE_V_BAD;return;}
    for(i=0u;i<8u;++i){v->received[i]=data[i];if(data[i]!=v->expected[i])same=0u;}
    v->max_diff_us=0u;v->max_diff_index=0u;
    for(j=0u;j<GREE_INTERVALS;++j){
        difference=raw[j]>v->reference[j]?(uint16_t)(raw[j]-v->reference[j]):(uint16_t)(v->reference[j]-raw[j]);
        if(difference>v->max_diff_us){v->max_diff_us=difference;v->max_diff_index=j;}
    }
    if(same)v->status=GREE_V_PASS;
    else v->pending=GREE_V_DIFF;
}
