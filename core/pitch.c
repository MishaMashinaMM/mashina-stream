/* SPDX-License-Identifier: GPL-3.0-only */
#include "pitch.h"
#include <string.h>
#define BARRIER() __asm__ volatile("" ::: "memory")
static const uint32_t ratios[49]={16384u, 17358u, 18390u, 19484u, 20643u, 21870u, 23170u, 24548u, 26008u, 27554u, 29193u, 30929u, 32768u, 34716u, 36781u, 38968u, 41285u, 43740u, 46341u, 49097u, 52016u, 55109u, 58386u, 61858u, 65536u, 69433u, 73562u, 77936u, 82570u, 87480u, 92682u, 98193u, 104032u, 110218u, 116772u, 123715u, 131072u, 138866u, 147123u, 155872u, 165140u, 174960u, 185364u, 196386u, 208064u, 220436u, 233544u, 247431u, 262144u};
static const pv_sample *sample_of(const pv_player *p,const pv_voice *a){return &p->sample[p->track[a->track].sample];}
static int16_t pcm(const uint8_t *p){return (int16_t)((uint16_t)p[0]|(uint16_t)p[1]<<8);}
int pv_prepare(pv_player *p,unsigned t,mf_volume *v,const mf_entry *e,
               uint8_t pages[PV_PAGES][PV_PAGE],unsigned root,unsigned channel){
    if(t>=PV_TRACKS||root>127||channel>15)return -1;
    unsigned i=0;
    /* Same mounted FAT volume: same directory entry cluster and size. */
    for(;i<p->samples;i++)if(p->sample[i].start.entry.cluster==e->cluster&&
        p->sample[i].start.entry.size==e->size)break;
    if(i==p->samples){
        if(i>=PV_TRACKS)return -1;
        pv_sample *s=&p->sample[i];mw_wav w;
        if(mf_open(v,&s->start,e)||mw_parse(mf_read_at,&s->start,e->size,&w))return -1;
        uint32_t bytes=w.data_bytes<PV_PAGE?w.data_bytes:PV_PAGE;
        if(mf_read_at(&s->start,w.data_offset,pages[i],bytes))return -1;
        s->attack=pages[i];s->cached=bytes/2;s->samples=w.data_bytes/2;
        s->offset=w.data_offset+bytes;s->rate=w.sample_rate;p->samples++;
    }
    p->track[t]=(pv_track){.sample=i,.root=root,.channel=channel,.min_buffered=2u*PV_PAGE};
    p->mask|=1u<<t;return 0;
}
void pv_arm(pv_player *p,uint8_t pages[PV_PAGES][PV_PAGE]){
    p->capacity=p->samples?PV_PAGES-p->samples:0;
    for(unsigned i=0;i<p->capacity;i++)p->voice[i].ring=pages[p->samples+i];
}
static void stop(pv_voice *a){a->active=0;if(++a->generation==0)a->generation=1;}
void pv_stop(pv_player *p){for(unsigned i=0;i<p->capacity;i++)stop(&p->voice[i]);}
unsigned pv_active(const pv_player *p){unsigned n=0;for(unsigned i=0;i<p->capacity;i++)n+=!!p->voice[i].active;return n;}
unsigned pv_track_active(const pv_player *p,unsigned t){unsigned n=0;for(unsigned i=0;i<p->capacity;i++)if(p->voice[i].active&&p->voice[i].track==t)n++;return n;}
static void note_on(pv_player *p,unsigned t,unsigned note){
    pv_track *tr=&p->track[t];const pv_sample *s=&p->sample[tr->sample];
    int diff=(int)note-(int)tr->root;
    if(diff< -24||diff>24){p->rejected++;return;}
    unsigned pick=p->capacity,idle=p->capacity,old=p->capacity;
    uint32_t oldest=0;
    for(unsigned i=0;i<p->capacity;i++){
        pv_voice *a=&p->voice[i];
        if(a->active){
            if(a->track==t&&a->note==note){pick=i;break;}
            uint32_t age=p->age-a->age;
            if(old==p->capacity||age>oldest){old=i;oldest=age;}
        }else if(idle==p->capacity)idle=i;
    }
    if(pick==p->capacity){
        if(idle!=p->capacity)pick=idle;
        else if(old!=p->capacity){pick=old;p->steals++;}
        else return;
    }
    pv_voice *a=&p->voice[pick];
    stop(a);a->track=t;a->note=note;a->pos=0;a->frac=0;
    a->step=ratios[diff+24]>>(s->rate==11025?2u:s->rate==22050?1u:0u);
    a->age=++p->age;tr->triggers++;BARRIER();a->active=1;
}
void pv_event(pv_player *p,unsigned e,unsigned gate){
    unsigned type=e>>11,ch=(e>>7)&15u,note=e&127u;
    if(type==PV_ON){for(unsigned t=0;t<PV_TRACKS;t++)if((p->mask&(1u<<t))&&p->track[t].channel==ch)note_on(p,t,note);}
    else if(type==PV_PANIC||(type==PV_OFF&&gate)){
        for(unsigned i=0;i<p->capacity;i++){
            pv_voice *a=&p->voice[i];
            if(a->active&&p->track[a->track].channel==ch&&(type==PV_PANIC||a->note==note))stop(a);
        }
    }
}
static uint32_t available(const pv_voice *a,const pv_sample *s){
    uint32_t pos=a->pos;
    uint32_t prefix=pos<s->cached?(s->cached-pos)*2u:0;
    uint32_t body=0;
    if(a->epoch==a->generation){
        uint32_t prod=a->produced,cons=a->consumed;
        if(prod>=cons)body=prod-cons;
    }
    return prefix+body;
}
static int all_read(const pv_voice *a,const pv_sample *s){
    return s->cached==s->samples||(a->epoch==a->generation&&a->produced==(s->samples-s->cached)*2u);
}
int pv_headroom(const pv_player *p){
    for(unsigned i=0;i<p->capacity;i++){
        const pv_voice *a=&p->voice[i];if(!a->active)continue;
        const pv_sample *s=sample_of(p,a);
        if(!all_read(a,s)&&available(a,s)<PV_PAGE/2u)return 0;
    }return 1;
}
int pv_service(pv_player *p){
    unsigned pick=p->capacity;uint32_t best=0,rate=0,chosen_gen=0;
    for(unsigned j=0;j<p->capacity;j++){
        unsigned i=(p->next+j)%p->capacity;pv_voice *a=&p->voice[i];
        if(!a->active)continue;
        uint32_t gen=a->generation;const pv_sample *s=sample_of(p,a);
        if(s->cached==s->samples)continue;
        if(a->epoch!=gen){
            a->epoch=0;BARRIER();
            a->file=s->start;a->offset=s->offset;a->produced=a->consumed=0;
            BARRIER();a->epoch=gen;
        }
        if(!a->active||a->generation!=gen)continue;
        if(all_read(a,s)||PV_PAGE-(a->produced-a->consumed)<512u)continue;
        uint32_t fill=available(a,s),r=a->step;
        if(pick==p->capacity||fill*rate<best*r){pick=i;best=fill;rate=r;chosen_gen=gen;}
    }
    if(pick==p->capacity)return 0;
    pv_voice *a=&p->voice[pick];p->next=(pick+1u)%p->capacity;
    if(!a->active||a->generation!=chosen_gen||a->epoch!=chosen_gen)return 0;
    /* Use the file cursor, not mutable track/note, after this point.
       A retrigger during read cannot consume this stale epoch. */
    uint32_t prod=a->produced,cons=a->consumed,off=a->offset;
    const pv_sample *s=sample_of(p,a);
    uint32_t total=(s->samples-s->cached)*2u;
    if(a->generation!=chosen_gen)return 0;
    if(prod>=total)return 0;
    uint32_t n=512u-(off&511u),at=prod&(PV_PAGE-1u),free=PV_PAGE-(prod-cons);
    if(n>PV_PAGE-at)n=PV_PAGE-at;
    if(n>free)n=free;
    if(n>total-prod)n=total-prod;
    if(!n)return 0;
    if(mf_read_at(&a->file,off,a->ring+at,n))return -1;
    a->offset=off+n;BARRIER();a->produced=prod+n;return (int)n;
}
static int peek(const pv_voice *a,const pv_sample *s,uint32_t i,int16_t *out){
    if(i<s->cached){*out=pcm(s->attack+2u*i);return 1;}
    uint32_t off=2u*(i-s->cached);
    if(a->epoch!=a->generation||off<a->consumed||off+2u>a->produced)return 0;
    BARRIER();*out=pcm(a->ring+(off&(PV_PAGE-1u)));return 1;
}
void pv_render(pv_player *p,int16_t *out,int32_t *mix,uint32_t frames){
    if(!p){for(uint32_t j=0;j<2u*frames;j++)out[j]=0;return;}
    for(uint32_t j=0;j<frames;j++)mix[j]=0;
    unsigned count=0;
    for(unsigned i=0;i<p->capacity;i++){
        pv_voice *a=&p->voice[i];if(!a->active)continue;
        count++;const pv_sample *s=sample_of(p,a);pv_track *t=&p->track[a->track];
        uint32_t pos=a->pos,frac=a->frac;
        for(uint32_t j=0;j<frames;j++){
            if(pos>=s->samples){a->active=0;break;}
            int16_t x,y;
            if(!peek(a,s,pos,&x)){t->underruns++;continue;}
            int32_t val=x;
            if(frac&&pos+1u<s->samples){
                if(!peek(a,s,pos+1u,&y)){t->underruns++;continue;}
                val+=((int32_t)y-x)*(int32_t)(frac>>1)/32768;
            }
            mix[j]+=val;
            uint32_t f=frac+a->step;pos+=f>>16;frac=f&65535u;
            if(pos>=s->cached&&a->epoch==a->generation){
                uint32_t c=((pos>s->samples?s->samples:pos)-s->cached)*2u;
                if(c>a->produced)c=a->produced;
                a->consumed=c;
            }
        }
        a->pos=pos;a->frac=frac;
        if(pos>=s->samples)a->active=0;
        if(a->active&&!all_read(a,s)){uint32_t fill=available(a,s);if(fill<t->min_buffered)t->min_buffered=fill;}
    }
    if(!count)count=1;
    for(uint32_t j=0;j<frames;j++)out[2u*j]=out[2u*j+1u]=(int16_t)(mix[j]/(int32_t)count);
}
