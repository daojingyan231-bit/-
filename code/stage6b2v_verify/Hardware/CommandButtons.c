#include "CommandButtons.h"
void CommandButtons_Init(CommandButton keys[2],uint32_t now)
{
    uint8_t i;for(i=0u;i<2u;++i){keys[i].raw=1u;keys[i].stable=1u;keys[i].armed=0u;keys[i].changed_ms=now;}
}
static uint8_t UpdateOne(CommandButton *key,uint8_t raw,uint32_t now)
{
    if(raw!=key->raw){key->raw=raw;key->changed_ms=now;}
    if((uint32_t)(now-key->changed_ms)<40u)return 0u;
    if(raw==1u){key->stable=1u;key->armed=1u;return 0u;}
    if(key->stable!=0u){
        key->stable=0u;
        if(key->armed){key->armed=0u;return 1u;}
    }
    return 0u;
}
uint8_t CommandButtons_Update(CommandButton keys[2],uint8_t raw_on,uint8_t raw_off,uint32_t now)
{
    uint8_t on=UpdateOne(&keys[0],raw_on,now),off=UpdateOne(&keys[1],raw_off,now);
    if((raw_on==0u&&raw_off==0u)||(on&&off))return 0u;
    if(on)return 1u;
    if(off)return 2u;
    return 0u;
}
