/* SPDX-License-Identifier: LGPL-2.1-or-later
 * Gree protocol reference: IRremoteESP8266, ir_Gree.cpp/h + ir_Kelvinator.cpp.
 * Copyright 2017 Ville Skytta (scop); Copyright 2016-2022 David Conran.
 * 2026-12-13: independent STM32 C adaptation with strict length/status checks.
 * See NOTICE_GREE.md and LICENSE_GREE.md for pinned sources and notices.
 */
#include "GreeProtocol.h"

static uint8_t Near(uint16_t actual,uint16_t expected)
{
    uint32_t tolerance=(uint32_t)expected/4u+100u;
    return ((uint32_t)actual+tolerance>=expected && actual<=(uint32_t)expected+tolerance)?1u:0u;
}
static uint8_t Checksum(const uint8_t *data)
{
    uint16_t sum=10u;
    uint8_t i;
    for(i=0u;i<4u;++i)sum+=(data[i]&15u);
    for(i=4u;i<7u;++i)sum+=(data[i]>>4);
    return (uint8_t)(sum&15u); /* 最后一个字节不参与，只比较其高4位。 */
}
uint8_t GreeProtocol_Valid(const uint8_t data[8])
{
    return data!=0 && (data[7]>>4)==Checksum(data);
}
uint8_t GreeProtocol_Power(const uint8_t data[8]) {return (data[0]>>3)&1u;}
uint8_t GreeProtocol_TempC(const uint8_t data[8])
{
    uint8_t t=(data[1]&15u)+16u;
    return ((data[3]&8u)==0u && t<=30u)?t:0u;
}
uint8_t GreeProtocol_Decode(const uint16_t *raw,uint16_t n,uint8_t out[8])
{
    uint8_t data[8]={0u},block,bit,one,footer=0u;
    uint16_t pos=2u;
    if(raw==0||out==0||n!=GREE_INTERVALS)return 1u;
    if(!Near(raw[0],9000u)||!Near(raw[1],4500u))return 2u;
    for(block=0u;block<2u;++block){
        for(bit=0u;bit<32u;++bit){
            if(!Near(raw[pos++],620u))return 3u;
            if(Near(raw[pos],540u))one=0u;
            else if(Near(raw[pos],1600u))one=1u;
            else return 4u;
            ++pos;
            data[block*4u+bit/8u]|=(uint8_t)(one<<(bit%8u));
        }
        if(block==0u){
            for(bit=0u;bit<3u;++bit){
                if(!Near(raw[pos++],620u))return 3u;
                if(Near(raw[pos],540u))one=0u;
                else if(Near(raw[pos],1600u))one=1u;
                else return 4u;
                ++pos;footer|=(uint8_t)(one<<bit);
            }
            if(footer!=2u)return 5u;
            if(!Near(raw[pos++],620u))return 3u;
            if(!Near(raw[pos++],19980u))return 6u;
        }
    }
    if(!Near(raw[pos],620u))return 3u;
    if(!GreeProtocol_Valid(data))return 7u;
    for(bit=0u;bit<8u;++bit)out[bit]=data[bit];
    return 0u;
}
uint16_t GreeProtocol_Encode(const uint8_t data[8],uint16_t *raw,uint16_t capacity)
{
    uint8_t block,bit;
    uint16_t pos=0u;
    if(raw==0||capacity<GREE_INTERVALS||!GreeProtocol_Valid(data))return 0u;
    raw[pos++]=9000u;raw[pos++]=4500u;
    for(block=0u;block<2u;++block){
        for(bit=0u;bit<32u;++bit){
            raw[pos++]=620u;
            raw[pos++]=(data[block*4u+bit/8u]&(1u<<(bit%8u)))?1600u:540u;
        }
        if(block==0u){
            for(bit=0u;bit<3u;++bit){raw[pos++]=620u;raw[pos++]=(2u&(1u<<bit))?1600u:540u;}
            raw[pos++]=620u;raw[pos++]=19980u;
        }
    }
    raw[pos++]=620u;
    return pos;
}
