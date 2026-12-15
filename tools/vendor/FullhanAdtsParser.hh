// Fullhan T2: bounded ADTS stream parser; one complete frame at a time.
#ifndef FULLHAN_ADTS_PARSER_HH
#define FULLHAN_ADTS_PARSER_HH
#include <stddef.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
struct FullhanAdtsParser {
    unsigned char data[8191];
    unsigned used, length, header, discarded;
    FullhanAdtsParser(): used(0), length(0), header(0), discarded(0) {}
    void reset() { used = length = header = 0; }
    // Returns 1 full frame, 0 incomplete, -1 real I/O error, -2 EOF.
    // Never read beyond the current frame; retain short reads across events.
    int readFrame(int fd) {
        for (unsigned steps=0; steps<128; ++steps) {
            if (!length && used >= 7) {
                unsigned f = ((data[3]&3u)<<11)|(data[4]<<3)|(data[5]>>5);
                unsigned h = (data[1]&1) ? 7 : 9;
                unsigned sf = (data[2]>>2)&15;
                if (data[0] != 0xff || (data[1]&0xf6) != 0xf0 ||
                    sf >= 13 || (data[2]>>6) == 3 || (data[6]&3) || f <= h) {
                    memmove(data,data+1,--used); ++discarded; continue;
                }
                length=f; header=h;
            }
            if (length && used==length) return 1;
            unsigned want = length ? length-used : 7-used;
            ssize_t n = read(fd,data+used,want);
            if (n>0) {used+=(unsigned)n; continue;}
            if (n==0) return -2;
            if (errno==EINTR) continue;
            if (errno==EAGAIN || errno==EWOULDBLOCK) return 0;
            return -1;
        }
        return length && used==length ? 1 : 0;
    }
};
#endif
