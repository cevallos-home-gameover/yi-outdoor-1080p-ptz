#ifndef FULLHAN_MEDIA_CLOCK_HH
#define FULLHAN_MEDIA_CLOCK_HH
#include <sys/time.h>
#include <time.h>
#include <stdio.h>
struct FullhanClockState { long long mono,wall,lastWarning,lastValue; FullhanClockState():mono(-1),wall(0),lastWarning(-1),lastValue(0){} };
inline long long fullhanMonoUs(){struct timespec t;if(clock_gettime(CLOCK_MONOTONIC,&t))return -1;return (long long)t.tv_sec*1000000+t.tv_nsec/1000;}
// Shared epoch for the single-threaded RTSP event loop, including RTCP SR.
inline long long fullhanMediaUs(){static FullhanClockState state;struct timeval w;gettimeofday(&w,0);long long wall=(long long)w.tv_sec*1000000+w.tv_usec,m=fullhanMonoUs();if(m<0)return state.mono>=0?state.lastValue:wall;if(state.mono<0){state.mono=m;state.wall=wall;}long long v=state.wall+m-state.mono;if(v<state.lastValue)v=state.lastValue;state.lastValue=v;long long d=wall-v;if((d>1000000||d< -1000000)&&(state.lastWarning<0||m-state.lastWarning>=60000000)){fprintf(stderr,"T3 clock wall offset=%lldms; media epoch preserved\n",d/1000);state.lastWarning=m;}return v;}
inline void fullhanMediaTime(struct timeval* t){long long u=fullhanMediaUs();t->tv_sec=u/1000000;t->tv_usec=u%1000000;}
struct FullhanMediaStats{unsigned long long audioFrames,videoBytes;long long audioPts,videoPts;unsigned audioGaps;FullhanMediaStats():audioFrames(0),videoBytes(0),audioPts(0),videoPts(0),audioGaps(0){}};
inline FullhanMediaStats& fullhanStats(){static FullhanMediaStats s;return s;}
#endif
