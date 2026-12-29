#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

typedef unsigned __int128 u128;
static uint32_t T[8][256];
static const uint32_t TARGET[8] = {0xe315252f,0x11add54c,0xe53d5101,0xca404808,0x676796cf,0xca1b935f,0xc3666fc6,0x0eca48fa};

static uint32_t cfb(uint32_t r){ for(int i=0;i<8;i++) r = ((r&1)?0xEDB88320u:0) ^ (r>>1); return r; }

static inline uint32_t crc16(uint64_t lo, uint64_t hi){
    /* slice-by-8 over two 64-bit little-endian words, init crc = 0 (same as binary's variant) */
    uint32_t crc = 0xFFFFFFFFu;
    uint64_t w = lo ^ (uint64_t)crc;
    crc = T[7][w & 0xff] ^ T[6][(w>>8)&0xff] ^ T[5][(w>>16)&0xff] ^ T[4][(w>>24)&0xff]
        ^ T[3][(w>>32)&0xff] ^ T[2][(w>>40)&0xff] ^ T[1][(w>>48)&0xff] ^ T[0][(w>>56)&0xff];
    w = hi ^ (uint64_t)crc;
    crc = T[7][w & 0xff] ^ T[6][(w>>8)&0xff] ^ T[5][(w>>16)&0xff] ^ T[4][(w>>24)&0xff]
        ^ T[3][(w>>32)&0xff] ^ T[2][(w>>40)&0xff] ^ T[1][(w>>48)&0xff] ^ T[0][(w>>56)&0xff];
    return ~crc;
}

static int chain(uint64_t lo, uint64_t hi){
    for(int i=0;i<8;i++){
        u128 p = (u128)lo * hi;
        lo = (uint64_t)p; hi = (uint64_t)(p>>64);
        if (crc16(lo,hi) != TARGET[i]) return 0;
    }
    return 1;
}

int main(void){
    for(int i=0;i<256;i++) T[0][i] = cfb(i);
    for(int i=0;i<256;i++) for(int k=1;k<8;k++) T[k][i] = (T[k-1][i] >> 8) ^ T[0][T[k-1][i] & 0xff];

    FILE *f = fopen("lows.bin","rb"); fseek(f,0,SEEK_END); long nl = ftell(f)/8; fseek(f,0,SEEK_SET);
    uint64_t *L = malloc(nl*8); fread(L,8,nl,f); fclose(f);
    f = fopen("highs.bin","rb"); fseek(f,0,SEEK_END); long nh = ftell(f)/8; fseek(f,0,SEEK_SET);
    uint64_t *H = malloc(nh*8); fread(H,8,nh,f); fclose(f);
    fprintf(stderr,"lows=%ld highs=%ld\n", nl, nh);

    long first_hits = 0;
    for(long i=0;i<nl;i++){
        uint64_t lo = L[i];
        for(long j=0;j<nh;j++){
            uint64_t hi = H[j];
            u128 p = (u128)lo * hi;
            if (crc16((uint64_t)p, (uint64_t)(p>>64)) == TARGET[0]) {
                first_hits++; { char pw[17]; memcpy(pw,&lo,8); memcpy(pw+8,&hi,8); pw[16]=0; printf("STAGE1 HIT: %s\n", pw); fflush(stdout); }
                if (chain(lo,hi)) {
                    char pw[17]; memcpy(pw,&lo,8); memcpy(pw+8,&hi,8); pw[16]=0;
                    printf("FOUND: %s\n", pw); fflush(stdout);
                }
            }
        }
    }
    fprintf(stderr,"first-stage hits=%ld\n", first_hits);
    return 0;
}
