/* Kolmo native prediction prototype. Apache-2.0. */
#include "klzp.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

static uint8_t raw[131073], encoded[147459], copy[147459], restored[131073];
static size_t cases;
/* Direct table and byte-at-a-time match oracle. No shared implementation. */
static size_t reference(size_t n)
{
    static uint32_t recent[16384];
    memset(recent,0,sizeof recent);
    size_t i=0, used=0, flag=0;
    unsigned bit=0;
    uint32_t context=0;
    while (i<n) {
        if (!bit) { flag=used++; copy[flag]=0; }
        size_t start=i;
        do {
            uint32_t hash=(context^(context>>13))*UINT32_C(2654435761);
            size_t prev=recent[hash>>18];
            if (i>=4) recent[hash>>18]=(uint32_t)i;
            if (i==start) {
                size_t m=0;
                if (prev) while (i+m<n && m<259 && raw[i+m]==raw[prev+m]) ++m;
                if (m>=4) {
                    copy[flag]|=(uint8_t)(1u<<bit);
                    copy[used++]=(uint8_t)(m-4);
                    start+=m;
                } else {
                    copy[used++]=raw[i];
                    ++start;
                }
            }
            context=(context<<8)|raw[i++];
        } while (i<start);
        bit=(bit+1)%8;
    }
    return used;
}

static void check(size_t n)
{
    size_t bound = n + (n+7)/8, size, again;
    assert(!klzp_encode(raw,n,encoded,bound,&size));
    assert(size <= bound);
    assert(reference(n)==size && !memcmp(encoded,copy,size));
    size_t bytes=klzp_bytes(n);
    assert(bytes<=65536);
    void *work=bytes?malloc(bytes):NULL;
    assert(!bytes || work);
    if (bytes) {
        assert(klzp_encode_work(raw,n,copy,bound,&again,work,bytes-1) && !again);
        assert(klzp_decode_work(encoded,size,restored,n,work,bytes-1));
        assert(klzp_encode_work(raw,n,copy,bound,&again,(uint8_t *)work+1,bytes));
        assert(klzp_decode_work(encoded,size,restored,n,NULL,bytes));
        memset(work,0xA5,bytes);
    }
    assert(!klzp_encode_work(raw,n,copy,size,&again,work,bytes));
    assert(again==size && !memcmp(encoded,copy,size));
    assert(!klzp_decode_work(encoded,size,restored,n,work,bytes));
    assert(!memcmp(restored,raw,n));
    free(work);
    assert(!klzp_encode(raw,n,copy,size,&again));
    assert(size == again && !memcmp(encoded,copy,size));
    assert(!klzp_decode(encoded,size,restored,n) && !memcmp(raw,restored,n));
    assert(klzp_decode(encoded,size+1,restored,n));
    if (size) {
        assert(klzp_encode(raw,n,copy,size-1,&again) && !again);
        assert(klzp_decode(encoded,size-1,restored,n));
        if (n < 40) for (size_t j=0; j<size; ++j) assert(klzp_decode(encoded,j,restored,n));
    }
    ++cases;
}
int main(void)
{
    size_t size;
    assert(!klzp_encode(NULL,0,NULL,0,&size) && size==0);
    assert(!klzp_decode(NULL,0,NULL,0));
    const uint8_t bad[] = {1,0}, trailing[] = {2,0};
    assert(klzp_decode(bad,2,restored,4));
    assert(klzp_decode(trailing,2,restored,1));
    memset(raw,'a',264);
    check(264);
    const uint8_t golden[] = {32,'a','a','a','a','a',255};
    assert(!memcmp(golden,encoded,sizeof golden));
    assert(klzp_decode(golden,sizeof golden,restored,263));
    uint32_t state = 42;
    for (unsigned kind=0; kind<5; ++kind) {
        for (size_t j=0; j<sizeof raw; ++j) {
            state=state*1664525u+1013904223u;
            raw[j] = kind==0 ? 0 : kind==1 ? j%7 : kind==2 ? state>>30 :
                     kind==3 ? state>>24 : (j%103 ? 'b' : state>>24);
        }
        for (size_t n=0; n<300; ++n) check(n);
        check(511); check(512); check(513);
        check(1023); check(1024); check(1025);
        check(2047); check(2048); check(2049);
        check(4096); check(65535); check(65536); check(65537); check(sizeof raw);
    }
    for (size_t d=1; d<=32; ++d) {
        for (size_t i=0;i<1000;++i) raw[i]=(uint8_t)(i%d);
        for (size_t split=4;split<=259;split+=7) {
            raw[d+4+split]^=128;
            check(1000);
            raw[d+4+split]^=128;
        }
    }
    assert(!klzp_bytes(8) && klzp_bytes(9)==128);
    assert(klzp_bytes(2048)==16384 && klzp_bytes(2049)==32768);
    assert(klzp_bytes(65536)==32768 && klzp_bytes(65537)==65536);
    printf("KLZP passed %zu cases\n",cases);
}
