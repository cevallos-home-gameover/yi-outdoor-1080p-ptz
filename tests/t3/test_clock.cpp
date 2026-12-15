#include <sys/time.h>
#include <time.h>
#include <assert.h>
#include <stdio.h>
static long long fakeWall=1711562082000000LL, fakeMono=1000000;
static int test_wall(struct timeval* t,void*){t->tv_sec=fakeWall/1000000;t->tv_usec=fakeWall%1000000;return 0;}
static int test_mono(clockid_t,struct timespec* t){t->tv_sec=fakeMono/1000000;t->tv_nsec=(fakeMono%1000000)*1000;return 0;}
#define gettimeofday test_wall
#define clock_gettime test_mono
#include "FullhanMediaClock.hh"
#undef gettimeofday
#undef clock_gettime
int main(){long long a=fullhanMediaUs();fakeWall+=85734524000000LL;fakeMono+=64000;long long b=fullhanMediaUs();assert(b-a==64000);fakeWall-=999999999999LL;fakeMono+=33000;struct timeval tv;fullhanMediaTime(&tv);assert((long long)tv.tv_sec*1000000+tv.tv_usec-b==33000);puts("PASS clock: forward/backward wall steps do not alter shared media delta");}
