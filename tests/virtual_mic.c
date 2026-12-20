/* Host-side test PCM for QEMU. No access to microphone hardware.
 * The null/file plugin can supply minutes of samples per real second. */
#include <alsa/asoundlib.h>
#include <alsa/pcm_external.h>
#include <stdint.h>
#include <poll.h>
#include <math.h>
#include <sys/timerfd.h>
#include <time.h>
#include <unistd.h>
typedef struct {
    snd_pcm_ioplug_t io;
    uint64_t start;
    unsigned phase;
} Signal;
static uint64_t ticks(void){
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return (uint64_t)t.tv_sec*1000000000+t.tv_nsec;
}
static int enable(snd_pcm_ioplug_t *io){
    Signal *s=io->private_data;
    struct itimerspec cycle={{0,5000000},{0,5000000}};
    s->start=ticks();s->phase=0;
    return timerfd_settime(io->poll_fd,0,&cycle,NULL);
}
static int disable(snd_pcm_ioplug_t *io){
    Signal *s=io->private_data;
    s->start=0;
    struct itimerspec stop={0};
    return timerfd_settime(io->poll_fd,0,&stop,NULL);
}
static snd_pcm_sframes_t position(snd_pcm_ioplug_t *io){
    Signal *s=io->private_data;
    uint64_t expired;
    while(read(io->poll_fd,&expired,sizeof expired)>0){}
    if(!s->start||!io->buffer_size)return 0;
    return ((ticks()-s->start)*48/1000000)%io->buffer_size;
}
static snd_pcm_sframes_t transfer(snd_pcm_ioplug_t *io,const snd_pcm_channel_area_t *areas,
                                  snd_pcm_uframes_t offset,snd_pcm_uframes_t count){
    Signal *s=io->private_data;
    int16_t *dest=(int16_t*)areas[0].addr+offset*2;
    for(unsigned i=0;i<count;i++){
        double t=2*M_PI*s->phase/48000;
        *dest++=lrint(13000*sin(960*t));
        *dest++=lrint(11000*sin(1250*t));
        s->phase=(s->phase+1)%48000;
    }
    return count;
}
static int done(snd_pcm_ioplug_t *io){
    close(io->poll_fd);
    free(io->private_data);
    return 0;
}
static const snd_pcm_ioplug_callback_t callbacks={
    .start=enable,.stop=disable,.pointer=position,.transfer=transfer,.close=done
};
SND_PCM_PLUGIN_DEFINE_FUNC(pruvatone){
    (void)conf;(void)root;
    if(stream!=SND_PCM_STREAM_CAPTURE)return -EINVAL;
    Signal *s=calloc(1,sizeof *s);
    if(!s)return -ENOMEM;
    snd_pcm_ioplug_t *io=&s->io;
    *io=(snd_pcm_ioplug_t){.version=SND_PCM_IOPLUG_VERSION,.name="Synthetic ADC",
        .callback=&callbacks,.private_data=s,.poll_events=POLLIN,
        .poll_fd=timerfd_create(CLOCK_MONOTONIC,TFD_NONBLOCK|TFD_CLOEXEC)};
    if(io->poll_fd<0){free(s);return -EIO;}
    int ret=snd_pcm_ioplug_create(io,name,stream,mode);
    if(ret<0){done(io);return ret;}
    unsigned access=SND_PCM_ACCESS_RW_INTERLEAVED,format=SND_PCM_FORMAT_S16_LE;
    if(snd_pcm_ioplug_set_param_list(io,SND_PCM_IOPLUG_HW_ACCESS,1,&access)<0||
       snd_pcm_ioplug_set_param_list(io,SND_PCM_IOPLUG_HW_FORMAT,1,&format)<0||
       snd_pcm_ioplug_set_param_minmax(io,SND_PCM_IOPLUG_HW_CHANNELS,2,2)<0||
       snd_pcm_ioplug_set_param_minmax(io,SND_PCM_IOPLUG_HW_RATE,48000,48000)<0||
       snd_pcm_ioplug_set_param_minmax(io,SND_PCM_IOPLUG_HW_PERIOD_BYTES,256,65536)<0||
       snd_pcm_ioplug_set_param_minmax(io,SND_PCM_IOPLUG_HW_BUFFER_BYTES,1024,262144)<0||
       snd_pcm_ioplug_set_param_minmax(io,SND_PCM_IOPLUG_HW_PERIODS,2,128)<0){
        snd_pcm_ioplug_delete(io);return -EINVAL;
    }
    *pcmp=io->pcm;
    return 0;
}
SND_PCM_PLUGIN_SYMBOL(pruvatone)
