#define main fullhan_producer_main
#include "../../src/fshare2fifo/fshare2fifo.c"
#undef main
#include <assert.h>
static void *drainer(void *v) { int fd=*(int*)v; unsigned char b[16384]; size_t n=0; while(n<sizeof b){ssize_t r=read(fd,b+n,sizeof b-n);if(r>0)n+=r;else usleep(1000);} for(unsigned i=0;i<sizeof b;i++)assert(b[i]==0x5a); return NULL; }
int main(void){
    char name[]="/tmp/fullhan-t2-test-XXXXXX"; int temp=mkstemp(name); assert(temp>=0); close(temp); unlink(name); assert(mkfifo(name,0600)==0);
    int a=open(name,O_RDONLY|O_NONBLOCK),b=open(name,O_RDONLY|O_NONBLOCK),w=open(name,O_WRONLY|O_NONBLOCK); assert(a>=0&&b>=0&&w>=0);
    assert(flock(a,LOCK_EX|LOCK_NB)==0); assert(flock(b,LOCK_EX|LOCK_NB)==-1 && (errno==EAGAIN||errno==EWOULDBLOCK));
    // Exercise the actual purger while the active RTSP reader holds the lock.
    audio_mode=1; g_fifo_name=name; pthread_t t; assert(pthread_create(&t,NULL,fifo_purger_thread,(void*)(long)b)==0);
    unsigned char small[171]; memset(small,0x4a,sizeof small); assert(write_whole_fd(w,small,sizeof small)==0); usleep(550000);
    unsigned char outbuf[171]; assert(read(a,outbuf,sizeof outbuf)==sizeof outbuf && !memcmp(outbuf,small,sizeof small));
    assert(flock(a,LOCK_UN)==0); assert(write_whole_fd(w,small,sizeof small)==0); usleep(550000); int n=-1; assert(ioctl(a,FIONREAD,&n)==0 && n==0);
    stop_flag=1; pthread_join(t,NULL); stop_flag=0; close(a);close(w);unlink(name);
    puts("PASS FIFO: actual purger excluded while active; idle drains after unlock");
    int f[2]; assert(pipe(f)==0); assert(fcntl(f[1],F_SETFL,O_NONBLOCK)==0); assert(fcntl(f[1],F_SETPIPE_SZ,4096)==4096); g_pipe_size=fcntl(f[1],F_GETPIPE_SZ); assert(g_pipe_size>0);
    unsigned char large[16384]; memset(large,0x5a,sizeof large); pthread_t reader; assert(pthread_create(&reader,NULL,drainer,&f[0])==0);
    assert(write_video_fd(f[1],large,sizeof large,1)==0); pthread_join(reader,NULL);
    int64_t start=tick_ms(); assert(write_video_fd(f[1],large,sizeof large,1)==-1); int64_t elapsed=tick_ms()-start; assert(elapsed>=450&&elapsed<1500);
    assert(write_video_fd(f[1],large,sizeof large,0)==-1); close(f[0]);close(f[1]);
    assert(stall_elapsed(16,1)); assert(!stall_elapsed(1,16)); assert(!stall_elapsed(0,1));
    unsigned char adts[]={0xff,0xf9,0x60,0x40,0x01,0x1f,0xfc,0x55}; assert(valid_adts_record(adts,sizeof adts)); adts[0]=0; assert(!valid_adts_record(adts,sizeof adts));
    printf("PASS video: complete large write with reader; bounded backpressure %lld ms; monotonic and ADTS checks\n",(long long)elapsed);
}
