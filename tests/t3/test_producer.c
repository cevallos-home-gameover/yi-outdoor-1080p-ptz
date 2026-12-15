#define main fullhan_producer_main
#include "../../src/fshare2fifo/fshare2fifo.c"
#undef main
#include <assert.h>
struct args{int fd;size_t size;};
static void *delayed_drain(void *v){struct args *a=v;unsigned char b[8192];size_t n=0;usleep(700000);while(n<a->size){ssize_t k=read(a->fd,b+n,a->size-n);assert(k>0);n+=k;}for(size_t i=1;i<n;i++)assert(b[i]==0x5a);return NULL;}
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
    audio_mode=0;
    int f[2]; assert(pipe(f)==0); assert(fcntl(f[1],F_SETFL,O_NONBLOCK)==0); assert(fcntl(f[1],F_SETPIPE_SZ,8192)==8192); g_pipe_size=fcntl(f[1],F_GETPIPE_SZ);
    unsigned char large[8191]; memset(large,0x5a,sizeof large);
    // Fully occupied FIFO: rejection before the first byte, no prefix left behind.
    unsigned char filler[8192]; memset(filler,0x33,sizeof filler);
    assert(write(f[1],filler,sizeof filler)==sizeof filler);
    int64_t start=tick_ms(); assert(write_video_fd(f[1],large,sizeof large,1)==-1); int64_t elapsed=tick_ms()-start;
    assert(elapsed>=450&&elapsed<1500); assert(ioctl(f[0],FIONREAD,&n)==0 && n==8192);
    assert(read(f[0],filler,sizeof filler)==sizeof filler);
    assert(write_video_fd(f[1],large,sizeof large,0)==0);
    assert(read(f[0],filler,sizeof large)==sizeof large && !memcmp(filler,large,sizeof large));
    // Fragmented page: 8192 written, 8191 consumed, apparent free=8191.
    // Large write must either finish after delayed drain or be rejected with zero prefix.
    assert(write(f[1],filler,8192)==8192); assert(read(f[0],filler,8191)==8191);
    struct args arg={f[0],sizeof large+1}; pthread_t reader;
    assert(pthread_create(&reader,NULL,delayed_drain,&arg)==0);
    start=tick_ms(); unsigned before=g_partial;
    assert(write_video_fd(f[1],large,sizeof large,1)==0); pthread_join(reader,NULL);
    assert(g_partial>before); assert(tick_ms()-start>=650);
    close(f[0]);close(f[1]);
    assert(stall_elapsed(16,1)); assert(!stall_elapsed(1,16)); assert(!stall_elapsed(0,1));
    unsigned char adts[]={0xff,0xf9,0x60,0x40,0x01,0x1f,0xfc,0x55}; assert(valid_adts_record(adts,sizeof adts)); adts[0]=0; assert(!valid_adts_record(adts,sizeof adts));
    printf("PASS video: no prefix on full FIFO (%lld ms); partial completed byte-for-byte after >500 ms; monotonic and ADTS checks\n",(long long)elapsed);
}
