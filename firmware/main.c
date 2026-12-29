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
#include "player.h"

#define RING_BYTES 16384u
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

static mf_volume vol;
static mf_dir dir;
static mf_entry selected;
static mp_player player;
static uint8_t ring[RING_BYTES] __attribute__((aligned(4)));
static int32_t abuf[2u*HALF_WORDS] __attribute__((aligned(4)));
static int16_t pcm[HALF_WORDS];
static volatile uint32_t render_gate, gain=64, audio_late, audio_max_ticks;
static volatile uint32_t live_min;
static uint32_t last_half=2;
static unsigned mounted, have_file, loop_on, index, playing, buffering;
static volatile unsigned volume_percent=50, panel_raw;
static unsigned ui_volume=101;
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
    ms_stop(&player.stream);
}
static void open_gate(void){
    ms_start(&player.stream);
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
    ms_render(gated?&player.stream:0,pcm,HALF_FRAMES);
    /* Same 24-bit codec word scale as MATRIX: at full gain, -6 dBFS. */
    int32_t *out=abuf+half*HALF_WORDS;
    uint32_t g=gain;
    for(unsigned i=0;i<HALF_WORDS;i++)out[i]=(int32_t)pcm[i]*(int32_t)g;
    if(gated&&player.stream.produced<player.stream.total_bytes){
        uint32_t fill=ms_buffered(&player.stream);
        if(fill<live_min)live_min=fill;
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
static void probe_status(const char *s){textline(76,s,WHITE,1);}
#include "usb.h"
static uint32_t ticks_cb(void *ctx){(void)ctx;return fm1_ticks();}
static int read_sector(void *ctx,uint32_t lba,uint8_t *dst){
    (void)ctx;
    if(us_read(lba)||sie_fault)return -1;
    memcpy(dst,us_sec,512);
    return 0;
}
static void disconnect(const char *why){
    close_gate();playing=0;buffering=0;pending_stop=0;mounted=0;have_file=0;
    fm1_usb_host_off();status=why;dirty=1;
}
static void mount_usb(void){
    disconnect("MOUNTING USB");
    sie_fault=0;
    textline(76,status,WHITE,1);
    if(us_mount()||sie_fault){disconnect(us_err?us_err:"USB ERROR");return;}
    if(mf_mount(&vol,read_sector,ticks_cb,0,us_blocks)){disconnect("FAT32 REQUIRED");return;}
    mounted=1;index=0;mf_root(&vol,&dir);
    int rc=mf_next_wav(&dir,&selected);
    if(rc<0){disconnect("DIRECTORY ERROR");return;}
    have_file=rc==1;status=have_file?"READY":"NO WAV IN USB ROOT";dirty=1;
}
static void browse(int direction){
    if(!mounted||!have_file||playing||buffering)return;
    mf_entry e;mf_dir candidate=dir;int rc;
    if(direction>0){
        rc=mf_next_wav(&candidate,&e);
        if(rc==1){dir=candidate;selected=e;index++;}
    }else{
        if(!index)return;
        mf_root(&vol,&candidate);rc=0;
        for(unsigned i=0;i<index;i++){rc=mf_next_wav(&candidate,&e);if(rc!=1)break;}
        if(rc==1){dir=candidate;selected=e;index--;}
    }
    if(rc<0){disconnect("DIRECTORY ERROR");return;}
    status=rc==1?"READY":"END OF LIST";dirty=1;
}
static void begin_play(void){
    close_gate();
    if(!mounted||!have_file)return;
    buffering=1;status="BUFFERING";textline(76,status,WHITE,1);
    vol.max_read_ticks=0;vol.reads=0;vol.errors=0;
    if(mp_prepare(&player,&vol,&selected,ring,RING_BYTES,OUTPUT_RATE)){
        buffering=0;
        if(vol.errors||sie_fault){disconnect("USB READ ERROR");return;}
        status=pending_stop?"STOPPED":"UNSUPPORTED WAV";pending_stop=0;dirty=1;return;
    }
    dirty=1;
}
static void finish_buffering(void){
    buffering=0;
    /* The audio ISR is still serving silence while the file is opened.
       Publish new state only after the prefill finishes. */
    uint32_t ie=fm1_icfg();fm1_irq_off();
    audio_late=0;audio_max_ticks=0;live_min=ms_buffered(&player.stream);
    fm1_icfg_set(ie);fm1_irq_on();
    open_gate();playing=1;pending_stop=0;status="PLAYING";dirty=1;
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
static void number_line(unsigned y,const char *label,uint32_t n,const char *suffix){
    char s[40];unsigned i=0;str_add(s,&i,label);num_add(s,&i,n);str_add(s,&i,suffix);textline(y,s,WHITE,1);
}
static void ui_static(void){
    textline(8,"MASHINA STREAM",BLUE,2);
    lcd_fill(0,31,240,1,BLUE);lcd_sync();
    textline(43,"USB WAV PLAYER",WHITE,1);
    textline(183,"PLAY: MOUNT / PLAY / STOP",WHITE,1);
    textline(198,"OCT- / OCT+: PREV / NEXT",WHITE,1);
    textline(211,"BOTH OCT: LOOP  SELECT: VOL",WHITE,1);
    textline(225,"HOLD BOTH OCT AT BOOT: UPDATE",BLUE,1);
}
static void ui_volume_line(void){
    char s[40];unsigned i=0;
    unsigned shown_volume=volume_percent;
    ui_volume=shown_volume;
    str_add(s,&i,"VOL ");num_add(s,&i,shown_volume);str_add(s,&i,"%     LOOP ");str_add(s,&i,loop_on?"ON":"OFF");
    textline(91,s,WHITE,1);
}
static void ui_draw(void){
    textline(60,have_file?selected.name:"NO FILE",WHITE,2);
    textline(76,status,playing?GREEN:WHITE,1);
    ui_volume_line();
    uint32_t fill=(playing||buffering)?ms_buffered(&player.stream):0;
    lcd_fill(0,105,240,5,0x2104);
    if(fill)lcd_fill(0,105,(fill*240u)/RING_BYTES,5,GREEN);
    lcd_sync();
    number_line(116,"UNDERRUN FRAMES: ",player.stream.underruns,"");
    number_line(129,"DMA LATE: ",audio_late,"");
    number_line(142,"MAX USB READ: ",vol.max_read_ticks/FM1_TICKS_PER_US," US");
    number_line(155,"MIN LIVE BUFFER: ",live_min," B");
    number_line(168,"SOURCE: ",player.wav.sample_rate," HZ");
}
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
            if(!mounted)mount_usb();else if(have_file&&!playing&&!buffering)begin_play();
        }
        if(oct_events){
            unsigned e=oct_events;oct_events=0;
            if(e==BOTH){loop_on^=1;dirty=1;}
            else if(!playing&&!buffering)browse(e==NEXT?1:-1);
        }
        if(buffering){
            mp_service(&player);
            if(player.stream.io_failed)disconnect(pending_stop?"STOPPED - REMOUNT USB":"USB READ ERROR");
            else if(pending_stop)stop_play("STOPPED");
            else if(ms_buffered(&player.stream)==RING_BYTES||
                    player.stream.produced==player.stream.total_bytes)finish_buffering();
        }
        if(playing){
            if(player.stream.eof){
                stop_play("END OF FILE");
                if(loop_on)begin_play();
            }else if(player.stream.io_failed){
                disconnect("USB READ ERROR");
            }else if(ms_buffered(&player.stream)<=RING_BYTES-512u){
                mp_service(&player);
                if(player.stream.io_failed){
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
        /* Only slow UI refresh when the ring has enough headroom, or the
           final bytes are already buffered. Never redraw on every refill. */
        if(!playing||ms_buffered(&player.stream)>=RING_BYTES/2u||
           player.stream.produced==player.stream.total_bytes){
            if(dirty||now-screen_at>=250u*TICKS_MS){
                dirty=0;screen_at=now;ui_draw();
            }else if(volume_percent!=ui_volume){
                ui_volume_line();
            }
        }
        if(!playing&&!buffering)fm1_delay_ms(1);
    }
}
