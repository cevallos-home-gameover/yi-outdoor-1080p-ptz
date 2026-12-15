#include "FullhanAdtsParser.hh"
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
static void frame(unsigned char *f, unsigned size, bool crc) {
    memset(f,0x55,size); f[0]=0xff; f[1]=crc?0xf8:0xf9; f[2]=0x60;
    f[3]=0x40|((size>>11)&3); f[4]=(size>>3)&255; f[5]=((size&7)<<5)|31; f[6]=0xfc;
}
int main(){
    int f[2]; assert(pipe(f)==0); assert(fcntl(f[0],F_SETFL,O_NONBLOCK)==0);
    unsigned char a[171],b[201]; frame(a,sizeof a,false); frame(b,sizeof b,true);
    FullhanAdtsParser p;
    unsigned char junk[]={0x12,0xff,0x01,0x44,0x22}; assert(write(f[1],junk,sizeof junk)==sizeof junk);
    assert(write(f[1],a,3)==3); assert(p.readFrame(f[0])==0);
    assert(write(f[1],a+3,20)==20); assert(p.readFrame(f[0])==0);
    assert(write(f[1],a+23,sizeof a-23)==sizeof a-23); assert(write(f[1],b,sizeof b)==sizeof b);
    assert(p.readFrame(f[0])==1); assert(p.length==sizeof a && p.header==7 && !memcmp(p.data,a,sizeof a)); assert(p.discarded==sizeof junk);
    p.reset(); assert(p.readFrame(f[0])==1); assert(p.length==sizeof b && p.header==9 && !memcmp(p.data,b,sizeof b));
    p.reset(); assert(p.readFrame(f[0])==0); close(f[1]); assert(p.readFrame(f[0])==-2); close(f[0]);
    puts("PASS ADTS: garbage, split header/payload, consecutive frames, CRC, EAGAIN, EOF");
}
