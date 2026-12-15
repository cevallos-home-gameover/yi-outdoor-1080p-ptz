/**********
This library is free software; you can redistribute it and/or modify it under
the terms of the GNU Lesser General Public License as published by the
Free Software Foundation; either version 3 of the License, or (at your
option) any later version. (See <http://www.gnu.org/copyleft/lesser.html>.)

This library is distributed in the hope that it will be useful, but WITHOUT
ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
FOR A PARTICULAR PURPOSE.  See the GNU Lesser General Public License for
more details.

You should have received a copy of the GNU Lesser General Public License
along with this library; if not, write to the Free Software Foundation, Inc.,
51 Franklin Street, Fifth Floor, Boston, MA 02110-1301  USA
**********/
// "liveMedia"
// Copyright (c) 1996-2022 Live Networks, Inc.  All rights reserved.
// A source object for AAC audio files in ADTS format
// Implementation

#include "ADTSAudioFifoSource.hh"
#include "presentationTime.hh"
#include "InputFile.hh"
#include "GroupsockHelper.hh"

#include <fcntl.h>
#include <sys/file.h>
#include <poll.h>
#include <time.h>

////////// ADTSAudioFifoSource //////////

extern int debug;

static unsigned const samplingFrequencyTable[16] = {
    96000, 88200, 64000, 48000,
    44100, 32000, 24000, 22050,
    16000, 12000, 11025, 8000,
    7350, 0, 0, 0
};

static long long nowMs() {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC,&ts)) return -1;
    return (long long)ts.tv_sec*1000 + ts.tv_nsec/1000000;
}

ADTSAudioFifoSource*
ADTSAudioFifoSource::createNew(UsageEnvironment& env, char const* fileName) {
    int fd = open(fileName, O_RDONLY | O_NONBLOCK);
    if (fd < 0) {env.setResultMsg("T2 AAC FIFO open failed"); return NULL;}
    FILE* fid = fdopen(fd,"rb");
    if (!fid) {::close(fd); return NULL;}
    FullhanAdtsParser parser;
    long long start=nowMs();
    bool locked=false;
    // The RTSP service must not hang indefinitely waiting for AAC at startup.
    while (start >= 0 && nowMs() >= start && nowMs()-start < 5000) {
        if (!locked) {
            if (flock(fd,LOCK_EX|LOCK_NB)) {
                if (errno != EAGAIN && errno != EWOULDBLOCK) break;
                usleep(10000); continue;
            }
            locked=true;
        }
        int result=parser.readFrame(fd);
        if (result==1) {
            unsigned char* h=parser.data;
            unsigned profile=h[2]>>6, sf=(h[2]>>2)&15;
            unsigned ch=((h[2]&1)<<2)|(h[3]>>6);
            flock(fd,LOCK_UN);
            fprintf(stderr,"T2 AAC detected: sample=%u channels=%u\n",samplingFrequencyTable[sf],ch);
            return new ADTSAudioFifoSource(env,fid,profile,sf,ch);
        }
        if (result==-1) break;
        if (result==-2) {parser.reset(); usleep(20000); continue;}
        struct pollfd p={fd,POLLIN,0};
        poll(&p,1,20);
    }
    fclose(fid);
    env.setResultMsg("T2 AAC: no valid ADTS frame within startup deadline");
    return NULL;
}

ADTSAudioFifoSource
::ADTSAudioFifoSource(UsageEnvironment& env, FILE* fid, u_int8_t profile,
                      u_int8_t samplingFrequencyIndex, u_int8_t channelConfiguration)
    : FramedFileSource(env, fid), fHaveStartedReading(False), fReadLock(False), fLastDiscardLog(0), fClockBaseMono(-1), fClockBaseWall(0),
      fNextAudioUs(0), fAudioRemainder(0) {
    fSamplingFrequency = samplingFrequencyTable[samplingFrequencyIndex];
    fNumChannels = channelConfiguration == 0 ? 2 : channelConfiguration;
    fuSecsPerFrame
        = (1024/*samples-per-frame*/*1000000) / fSamplingFrequency/*samples-per-second*/;

    // Construct the 'AudioSpecificConfig', and from it, the corresponding ASCII string:
    unsigned char audioSpecificConfig[2];
    u_int8_t const audioObjectType = profile + 1;
    audioSpecificConfig[0] = (audioObjectType<<3) | (samplingFrequencyIndex>>1);
    audioSpecificConfig[1] = (samplingFrequencyIndex<<7) | (channelConfiguration<<3);
    sprintf(fConfigStr, "%02X%02X", audioSpecificConfig[0], audioSpecificConfig[1]);

#ifndef READ_FROM_FILES_SYNCHRONOUSLY
    makeSocketNonBlocking(fileno(fFid));
#endif
}

ADTSAudioFifoSource::~ADTSAudioFifoSource() {
    doStopGettingFrames();
    if (fFid != NULL) CloseInputFile(fFid);
}

void ADTSAudioFifoSource::doGetNextFrame() {
    if (!fHaveStartedReading) {
        envir().taskScheduler().setBackgroundHandling(fileno(fFid), SOCKET_READABLE,
            (TaskScheduler::BackgroundHandlerProc*)&fileReadableHandler, this);
        fHaveStartedReading=True;
    }
}

void ADTSAudioFifoSource::doStopGettingFrames() {
    envir().taskScheduler().unscheduleDelayedTask(nextTask());
    nextTask()=NULL;
    if (fFid != NULL) {
        envir().taskScheduler().disableBackgroundHandling(fileno(fFid));
        if (fReadLock) flock(fileno(fFid),LOCK_UN);
    }
    fReadLock=False;
    fHaveStartedReading=False;
    fParser.reset(); // idle purger may consume bytes after unlocking
}

void ADTSAudioFifoSource::retryRead(void* data) {
    ADTSAudioFifoSource* source=(ADTSAudioFifoSource*)data;
    source->nextTask()=NULL;
    if (source->isCurrentlyAwaitingData()) source->doGetNextFrame();
}

void ADTSAudioFifoSource::fileReadableHandler(ADTSAudioFifoSource* source, int /*mask*/) {
    if (!source->isCurrentlyAwaitingData()) {
        // Active replica may be pacing its next read. Keep lock until stop.
        source->envir().taskScheduler().disableBackgroundHandling(fileno(source->fFid));
        source->fHaveStartedReading=False;
        return;
    }
    source->doReadFromFile();
}

void ADTSAudioFifoSource::doReadFromFile() {
    int fd=fileno(fFid);
    if (!fReadLock) {
        if (flock(fd,LOCK_EX|LOCK_NB)) {
            if (errno!=EAGAIN && errno!=EWOULDBLOCK) {doStopGettingFrames();handleClosure();}
            return;
        }
        fReadLock=True;
    }
    int result=fParser.readFrame(fd);
    if (fParser.discarded != fLastDiscardLog &&
        (!fLastDiscardLog || fParser.discarded-fLastDiscardLog>=256)) {
        fprintf(stderr,"T2 AAC resync: discarded=%u\n",fParser.discarded);
        fLastDiscardLog=fParser.discarded;
    }
    if (result==0) return;
    if (result<0) {
        // Writer temporarily gone: avoid busy-loop on FIFO EOF.
        doStopGettingFrames();
        nextTask()=envir().taskScheduler().scheduleDelayedTask(100000,retryRead,this);
        return;
    }
    unsigned bytes=fParser.length-fParser.header;
    unsigned sf=(fParser.data[2]>>2)&15;
    // Do not emit truncated or incompatible frames; keep next frame aligned.
    if (samplingFrequencyTable[sf]!=fSamplingFrequency || bytes>fMaxSize) {
        static unsigned rejected=0;
        if (++rejected==1 || rejected%256==0) fprintf(stderr,"T2 AAC incompatible frame: total=%u\n",rejected);
        fParser.reset(); return;
    }
    memcpy(fTo,fParser.data+fParser.header,bytes);
    fParser.reset();
    fFrameSize=bytes;
    fNumTruncatedBytes=0;
    // AAC packets may arrive in bursts. Timestamp by actual AAC sample
    // count, anchored to a wall epoch and a monotonic elapsed clock.
    // Re-anchor forward after real gaps; never emit duplicate/backward PTS.
    long long mono=nowMs();
    if (!fNextAudioUs) {
        struct timeval wall; gettimeofday(&wall,NULL);
        fClockBaseWall=(long long)wall.tv_sec*1000000+wall.tv_usec;
        fClockBaseMono=mono;
        fNextAudioUs=fClockBaseWall;
    }
    if (fClockBaseMono>=0 && mono>=fClockBaseMono) {
        long long arrival=fClockBaseWall+(mono-fClockBaseMono)*1000;
        if (arrival>fNextAudioUs+250000) {
            fNextAudioUs=arrival;
            fAudioRemainder=0;
        }
    }
    fPresentationTime.tv_sec=fNextAudioUs/1000000;
    fPresentationTime.tv_usec=fNextAudioUs%1000000;
    unsigned samples=1024000000u+fAudioRemainder;
    fDurationInMicroseconds=samples/fSamplingFrequency;
    fAudioRemainder=samples%fSamplingFrequency;
    fNextAudioUs+=fDurationInMicroseconds;
    FramedSource::afterGetting(this);
}
