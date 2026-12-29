/* SPDX-License-Identifier: GPL-3.0-only */
#include <stdint.h>
#include <string.h>
#include "fm1_time.h"
#include "fm1_sys.h"
#include "fm1_irq.h"
#include "fm1_guard.h"
#include "fm1_audio.h"
#include "fm1_timer.h"
#include "fm1_usb.h"
#include "fm1_lcd_hw.h"
#include "lcd.c"
#include "text.h"
#include "keys.h"
#include "encoder.h"
#include "multi.h"

#define RING_BYTES 8192u
#define HALF_FRAMES 128u
#define HALF_WORDS (HALF_FRAMES*2u)
#define OUTPUT_RATE 44100u /* nominal; physical DAC ~44117.65 Hz (24 MHz / 544) */
#define TICKS_MS (FM1_TICKS_PER_US*1000u)
#define PLAY 1u
#define PREV 2u
#define NEXT 4u
#define BOTH (PREV|NEXT)
#define WHITE 0xffffu
#define BLUE 0x5e9fu
#define GREEN 0x07e0u
#define RED 0xf800u

static mf_volume vol[MD_LANES];
static mf_dir dir[MD_LANES];
static mf_entry selected[MD_LANES];
static md_player player;
static uint8_t ring[MD_LANES][RING_BYTES] __attribute__((aligned(4)));
static int32_t abuf[2u*HALF_WORDS] __attribute__((aligned(4)));
static int16_t pcm[HALF_WORDS], pcm_b[HALF_WORDS];
static int32_t mix[HALF_WORDS];
static volatile uint32_t render_gate, gain=64, audio_late, audio_max_ticks;
static volatile uint32_t live_min[MD_LANES];
static uint32_t last_half=2;
static unsigned mounted, have_mask, loop_on, index[MD_LANES], active_slot, playing, buffering;
static volatile unsigned volume_percent=50, panel_raw;
static unsigned ui_row_next, ui_valid;
static char ui_cache[9][40];
static uint16_t ui_colors[9];
static stream_encoder select_encoder;
static unsigned dirty=1, pending_stop, play_events, oct_events, oct_pending;
static unsigned raw_prev, stable;
static uint32_t scan_at, stop_at, oct_at, screen_at, media_at;
static const char *status="CONNECT FAT32 USB";
static volatile uint32_t boot_pending __attribute__((section(".noinit")));
#define BOOT_PENDING 0x5354524du

static void close_gate(void){
    render_gate=0;
    __asm__ volatile("" ::: "memory");
    md_stop(&player);
}
static void open_gate(void){
    md_start(&player);
    __asm__ volatile("" ::: "memory");
    render_gate=1;
}
extern void isr_alnk0(void);
void fm1_alnk0_irq(void){
    uint8_t p=fm1_audio_pending();
    fm1_audio_ack_aux(p);
    if(!(p&FM1_AUDIO_HALF))return;
    uint32_t t=fm1_ticks(),half=fm1_audio_free_half();
    fm1_audio_ack_half();
    if(half==last_half)audio_late++;
    last_half=half;
    uint32_t gated=render_gate;
    __asm__ volatile("" ::: "memory");
    md_render(gated?&player:0,pcm,pcm_b,mix,HALF_FRAMES);
    /* Same 24-bit codec word scale as MATRIX: at full gain, -6 dBFS. */
    int32_t *out=abuf+half*HALF_WORDS;
    uint32_t g=gain;
    for(unsigned i=0;i<HALF_WORDS;i++)out[i]=(int32_t)pcm[i]*(int32_t)g;
    if(gated)for(unsigned i=0;i<MD_LANES;i++){
        ms_stream *s=&player.lane[i].stream;
        if((player.mask&(1u<<i))&&s->produced<s->total_bytes){
            uint32_t fill=ms_buffered(s);
            if(fill<live_min[i])live_min[i]=fill;
        }
    }
    uint32_t elapsed=fm1_ticks()-t;
    if(elapsed>audio_max_ticks)audio_max_ticks=elapsed;
    if(fm1_audio_free_half()!=half)audio_late++;
}
/* TIMER5 alone owns the panel shift register after startup. Its priority
 * is below ALNK0 and it never touches USB, LCD or streaming state. */
extern void isr_timer5(void);
void fm1_panel_irq(void){
    fm1_timer5_ack();
    unsigned enc;
    panel_raw=keys_scan(&enc);
    int steps=stream_encoder_sample(&select_encoder,enc);
    if(steps){
        unsigned next=stream_volume_step(volume_percent,steps);
        volume_percent=next;
        gain=next*128u/100u;
    }
}
static void key_service(void){
    uint32_t now=fm1_ticks();
    if(now-scan_at<5u*TICKS_MS)return;
    scan_at=now;
    unsigned raw=panel_raw;
    if(raw==raw_prev&&raw!=stable){
        unsigned press=raw&~stable;
        stable=raw;
        if(press&PLAY){
            if((playing||buffering)&&!pending_stop){pending_stop=1;stop_at=now;close_gate();}
            else if(!playing&&!buffering)play_events=1;
        }
        if(press&BOTH){
            if(!oct_pending)oct_at=now;
            oct_pending|=raw&BOTH;
        }
    }
    raw_prev=raw;
    /* Short chord window: either OCT on its own browses, both toggle loop. */
    if(oct_pending&&now-oct_at>=45u*TICKS_MS){oct_events=oct_pending;oct_pending=0;}
}
/* The transfer may be stalled. STOP mutes immediately; allow a short grace
 * for the BOT transaction to finish. If aborted, USB is reset before reuse. */
static int usb_cancel_requested(void){
    if(playing||buffering)key_service();
    return pending_stop&&fm1_ticks()-stop_at>=100u*TICKS_MS;
}
static void probe_status(const char *s){ui_valid&=~1u;textline(42,s,WHITE,1);}
#include "usb.h"
static uint32_t ticks_cb(void *ctx){(void)ctx;return fm1_ticks();}
static int read_sector(void *ctx,uint32_t lba,uint8_t *dst){
    (void)ctx;
    if(us_read(lba)||sie_fault)return -1;
    memcpy(dst,us_sec,512);
    return 0;
}
static void disconnect(const char *why){
    close_gate();playing=0;buffering=0;pending_stop=0;mounted=0;have_mask=0;active_slot=0;player.mask=0;
    fm1_usb_host_off();status=why;dirty=1;
}
static void mount_usb(void){
    disconnect("MOUNTING USB");
    sie_fault=0;
    probe_status(status);
    if(us_mount()||sie_fault){disconnect(us_err?us_err:"USB ERROR");return;}
    if(mf_mount(&vol[0],read_sector,ticks_cb,0,us_blocks)){disconnect("FAT32 REQUIRED");return;}
    /* Read-only geometry is identical. Cache storage and counters are
       independent; transport remains serialized on the one USB controller. */
    mounted=1;
    mf_dir cursor;mf_root(&vol[0],&cursor);
    for(unsigned i=0;i<MD_LANES;i++){
        index[i]=0;
        int rc=mf_next_wav(&cursor,&selected[i]);
        if(rc<0){disconnect("DIRECTORY ERROR");return;}
        if(i)vol[i]=vol[0];
        if(rc==1){
            have_mask|=1u<<i;index[i]=i;
            dir[i]=cursor;dir[i].v=&vol[i];
        }else mf_root(&vol[i],&dir[i]);
    }
    status=have_mask?"READY":"NO WAV IN USB ROOT";dirty=1;
}
static void browse(int direction){
    if(!mounted||!(have_mask&MD_A)||playing||buffering)return;
    unsigned i=active_slot,bit=1u<<i;
    mf_entry e;mf_dir candidate=dir[i];int rc;
    if(!(have_mask&bit)){
        if(direction<0)return;
        mf_root(&vol[i],&candidate);rc=mf_next_wav(&candidate,&e);
        if(rc==1){dir[i]=candidate;selected[i]=e;index[i]=0;have_mask|=bit;}
    }else if(direction>0){
        rc=mf_next_wav(&candidate,&e);
        if(rc==1){dir[i]=candidate;selected[i]=e;index[i]++;}
    }else{
        if(!index[i]){
            if(i){have_mask&=~bit;player.mask&=~bit;mf_root(&vol[i],&dir[i]);status="TRACK OFF";dirty=1;}
            return;
        }
        mf_root(&vol[i],&candidate);rc=0;
        for(unsigned j=0;j<index[i];j++){rc=mf_next_wav(&candidate,&e);if(rc!=1)break;}
        if(rc==1){dir[i]=candidate;selected[i]=e;index[i]--;}
    }
    if(rc<0){disconnect("DIRECTORY ERROR");return;}
    if(rc==1)player.mask&=~bit;
    status=rc==1?"READY":"END OF LIST";dirty=1;
}
static void begin_play(void){
    close_gate();
    if(!mounted||!(have_mask&MD_A))return;
    buffering=1;status="BUFFERING";probe_status(status);
    for(unsigned i=0;i<MD_LANES;i++){
        vol[i].max_read_ticks=0;vol[i].reads=0;vol[i].errors=0;
    }
    uint8_t *rings[MD_LANES];
    for(unsigned i=0;i<MD_LANES;i++)rings[i]=ring[i];
    unsigned failed=md_prepare(&player,vol,selected,have_mask,rings,RING_BYTES,OUTPUT_RATE);
    if(failed){
        buffering=0;
        unsigned errors=sie_fault;
        for(unsigned i=0;i<MD_LANES;i++)errors|=vol[i].errors;
        if(errors){disconnect("USB READ ERROR");return;}
        active_slot=failed-1;status=pending_stop?"STOPPED":"UNSUPPORTED WAV";
        pending_stop=0;dirty=1;return;
    }
    dirty=1;
}
static void finish_buffering(void){
    buffering=0;
    /* The audio ISR is still serving silence while the file is opened.
       Publish new state only after the prefill finishes. */
    uint32_t ie=fm1_icfg();fm1_irq_off();
    audio_late=0;audio_max_ticks=0;
    for(unsigned i=0;i<MD_LANES;i++)live_min[i]=(player.mask&(1u<<i))?ms_buffered(&player.lane[i].stream):0;
    fm1_icfg_set(ie);fm1_irq_on();
    open_gate();playing=1;pending_stop=0;status="PLAYING";ui_row_next=0;dirty=1;
}
static void stop_play(const char *why){
    close_gate();playing=0;buffering=0;pending_stop=0;status=why;dirty=1;
}
static void str_add(char *s,unsigned *i,const char *v){while(*v&&*i<39u)s[(*i)++]=*v++;s[*i]=0;}
static void num_add(char *s,unsigned *i,uint32_t n){
    char tmp[10];unsigned j=0;
    do {tmp[j++]=(char)('0'+n%10u);n/=10u;}while(n);
    while(j&&*i<39u)s[(*i)++]=tmp[--j];
    s[*i]=0;
}
static void ui_static(void){
    textline(8,"MASHINA STREAM",BLUE,2);
    lcd_fill(0,31,240,1,BLUE);lcd_sync();
    textline(183,"PLAY: MOUNT / PLAY / STOP",WHITE,1);
    textline(198,"OCT-/+: FILE  BOTH: NEXT TRACK",WHITE,1);
    textline(211,"PLAYING+BOTH OCT: LOOP  SEL:VOL",WHITE,1);
    textline(225,"HOLD BOTH OCT AT BOOT: UPDATE",BLUE,1);
}
static void ui_row(unsigned row){
    char s[40]={0};unsigned i=0,y;uint16_t color=WHITE;
    if(row==0){
        y=42;str_add(s,&i,status);color=playing?GREEN:WHITE;
        if(playing){unsigned n=0;for(unsigned j=0;j<MD_LANES;j++)if(player.mask&(1u<<j))n++;
            str_add(s,&i,"  ");num_add(s,&i,n);str_add(s,&i," TRACKS");}
    }else if(row<=MD_LANES){
        unsigned lane=row-1,bit=1u<<lane;
        y=57+15u*lane;
        str_add(s,&i,active_slot==lane?"> ":"  ");
        s[i++]=(char)('A'+lane);s[i++]= ':';s[i]=0;
        str_add(s,&i,(have_mask&bit)?selected[lane].name:lane?"OFF":"NO FILE");
        color=active_slot==lane?BLUE:WHITE;
        if(have_mask&bit){
            unsigned enabled=(player.mask&bit);
            str_add(s,&i," U:");num_add(s,&i,enabled?player.lane[lane].stream.underruns:0);
            str_add(s,&i," M:");num_add(s,&i,enabled?live_min[lane]:0);
        }
    }else if(row==7){
        y=148;uint32_t max=0;
        for(unsigned j=0;j<MD_LANES;j++)if(vol[j].max_read_ticks>max)max=vol[j].max_read_ticks;
        str_add(s,&i,"USB MAX:");num_add(s,&i,max/FM1_TICKS_PER_US);
        str_add(s,&i,"US  DMA LATE:");num_add(s,&i,audio_late);
    }else{
        y=161;
        str_add(s,&i,"VOL ");num_add(s,&i,volume_percent);str_add(s,&i,"% LOOP ");
        str_add(s,&i,loop_on?"ON":"OFF");str_add(s,&i," ISR:");
        num_add(s,&i,audio_max_ticks/FM1_TICKS_PER_US);str_add(s,&i,"US");
    }
    if(!(ui_valid&(1u<<row))||ui_colors[row]!=color||memcmp(ui_cache[row],s,sizeof s)){
        textline(y,s,color,1);memcpy(ui_cache[row],s,sizeof s);ui_colors[row]=color;ui_valid|=1u<<row;
    }
}
static void ui_draw(void){for(unsigned row=0;row<9;row++)ui_row(row);}
static void fm1_fault(const fm1_crash_t *c){
    (void)c;fm1_audio_stop();fm1_usb_host_off();fm1_enter_uboot();
}
extern uint32_t _bss_start[],_bss_end[],_data_load[],_data_start[],_data_end[];
void fm1_cstart(void){
    fm1_core1_stop();
    for(uint32_t *d=_bss_start;d<_bss_end;d++)*d=0;
    for(uint32_t *s=_data_load,*d=_data_start;d<_data_end;d++,s++)*d=*s;
    fm1_time_init();fm1_wdt_arm(0x0D);
    if(boot_pending==BOOT_PENDING){boot_pending=0;fm1_enter_uboot();}
    boot_pending=BOOT_PENDING;
    fm1_irq_init();fm1_mailbox_clear();
    fm1_guard_enable(FM1_GUARD_STACK|FM1_GUARD_WRITE|FM1_GUARD_BUS|FM1_GUARD_PC);
    fm1_usb_host_off();lcd_init();key_init();
    unsigned enc;
    panel_raw=keys_scan(&enc);
    if((panel_raw&BOTH)==BOTH){boot_pending=0;fm1_enter_uboot();}
    (void)stream_encoder_sample(&select_encoder,enc);
    fm1_audio_init(abuf,HALF_WORDS,isr_alnk0,3);
    fm1_timer5_start(isr_timer5,1);
    fm1_guard_lock_top();fm1_irq_enable_all();
    ui_static();ui_draw();
    boot_pending=0;
    for(;;){
        fm1_wdt_feed();key_service();
        if(pending_stop&&(playing||buffering))stop_play("STOPPED");
        if(play_events){
            play_events=0;
            if(!mounted)mount_usb();else if((have_mask&MD_A)&&!playing&&!buffering)begin_play();
        }
        if(oct_events){
            unsigned e=oct_events;oct_events=0;
            if(e==BOTH){if(playing||buffering)loop_on^=1;else active_slot=(active_slot+1u)%MD_LANES;dirty=1;}
            else if(!playing&&!buffering)browse(e==NEXT?1:-1);
        }
        if(buffering){
            md_service(&player,1);
            if(md_failed(&player))disconnect(pending_stop?"STOPPED - REMOUNT USB":"USB READ ERROR");
            else if(pending_stop)stop_play("STOPPED");
            else if(md_prefilled(&player))finish_buffering();
        }
        if(playing){
            if(md_finished(&player)){
                stop_play("END OF FILE");
                if(loop_on)begin_play();
            }else if(md_failed(&player)){
                disconnect("USB READ ERROR");
            }else{
                md_service(&player,0);
                if(md_failed(&player)){
                    disconnect(pending_stop?"STOPPED - REMOUNT USB":"USB READ ERROR");
                }else if(pending_stop)stop_play("STOPPED");
            }
        }
        uint32_t now=fm1_ticks();
        /* Detect removed media while stopped, before accepting cached data. */
        if(mounted&&!playing&&!buffering&&now-media_at>=100u*TICKS_MS){
            media_at=now;
            if(!(sie_rd(US_DEVCTL)&0x40u)||sie_fault)disconnect("USB REMOVED");
        }
        /* During playback refresh at most one changed row, only with
           headroom on every live stream. Do not let LCD updates starve USB. */
        if(playing){
            if(md_ui_headroom(&player)&&now-screen_at>=100u*TICKS_MS){
                screen_at=now;ui_row(ui_row_next);ui_row_next=(ui_row_next+1u)%9u;
            }
        }else if(dirty||now-screen_at>=250u*TICKS_MS){
            dirty=0;screen_at=now;ui_draw();
        }
        if(!playing&&!buffering)fm1_delay_ms(1);
    }
}
