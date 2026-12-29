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
#include "pitch.h"
#include "midi.h"
#include "fm1_uart.h"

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

static mf_volume vol[PV_TRACKS];
static mf_dir dir[PV_TRACKS];
static mf_entry selected[PV_TRACKS];
static pv_player player;
static uint8_t pages[PV_PAGES][PV_PAGE] __attribute__((aligned(4)));
static int32_t abuf[2u*HALF_WORDS] __attribute__((aligned(4)));
static int16_t pcm[HALF_WORDS];
static int32_t mix[HALF_FRAMES];
static volatile uint32_t render_gate, gain=64, audio_late, audio_max_ticks;
#define MIDI_RING 128u
#define MIDI_QUEUE 64u
static volatile uint8_t uart_ring[MIDI_RING] __attribute__((aligned(16)));
static uint32_t uart_rd;
static stream_midi midi_parser;
static uint16_t midi_events[MIDI_QUEUE];
static volatile uint32_t midi_wr,midi_rd,midi_drops;
static uint32_t midi_seen_drops;
static volatile unsigned gate_mode;

static uint32_t last_half=2;
static unsigned mounted, have_mask, enabled_mask, root[PV_TRACKS], channel[PV_TRACKS], edit_field, index[PV_TRACKS], active_slot, playing, buffering;
static volatile unsigned volume_percent=50, panel_raw;
static unsigned ui_row_next, ui_valid;
static char ui_cache[10][40];
static uint16_t ui_colors[10];
static stream_encoder select_encoder;
static unsigned dirty=1, pending_stop, play_events, oct_events, oct_pending, oct_held;
static unsigned raw_prev, stable;
static uint32_t scan_at, stop_at, oct_at, screen_at, media_at;
static const char *status="CONNECT FAT32 USB";
static volatile uint32_t boot_pending __attribute__((section(".noinit")));
#define BOOT_PENDING 0x5354524du

static void close_gate(void){
    render_gate=0;
    __asm__ volatile("" ::: "memory");
    pv_stop(&player);
}
static void midi_poll(void){
    uint32_t n=fm1_uart1_rx_take();
    if(n>MIDI_RING){
        uart_rd=(uart_rd+n)&(MIDI_RING-1u);
        memset(&midi_parser,0,sizeof midi_parser);
        midi_drops+=n;return;
    }
    while(n--){
        unsigned e=midi_pitched_byte(&midi_parser,uart_ring[uart_rd]);
        uart_rd=(uart_rd+1u)&(MIDI_RING-1u);
        if(e&&render_gate){
            uint32_t w=midi_wr;
            if(w-midi_rd>=MIDI_QUEUE)midi_drops++;
            else{
                midi_events[w&(MIDI_QUEUE-1u)]=(uint16_t)e;
                __asm__ volatile("" ::: "memory");midi_wr=w+1u;
            }
        }
    }
}
static void midi_dispatch(unsigned gated){
    uint32_t w=midi_wr,r=midi_rd;
    if(midi_seen_drops!=midi_drops){
        midi_seen_drops=midi_drops;midi_rd=w;
        if(gated)pv_stop(&player);
        return;
    }
    __asm__ volatile("" ::: "memory");
    while(r!=w){
        unsigned e=midi_events[r&(MIDI_QUEUE-1u)];
        if(gated)pv_event(&player,e,gate_mode);
        r++;
    }
    __asm__ volatile("" ::: "memory");midi_rd=r;
}
static unsigned active_count(void){
    return pv_active(&player);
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
    midi_dispatch(gated);
    pv_render(gated?&player:0,pcm,mix,HALF_FRAMES);
    /* Same 24-bit codec word scale as MATRIX: at full gain, -6 dBFS. */
    int32_t *out=abuf+half*HALF_WORDS;
    uint32_t g=gain;
    for(unsigned i=0;i<HALF_WORDS;i++)out[i]=(int32_t)pcm[i]*(int32_t)g;
    uint32_t elapsed=fm1_ticks()-t;
    if(elapsed>audio_max_ticks)audio_max_ticks=elapsed;
    if(fm1_audio_free_half()!=half)audio_late++;
}
/* TIMER5 alone owns the panel shift register after startup. Its priority
 * is below ALNK0; MIDI UART polling only publishes events. No USB/LCD. */
extern void isr_timer5(void);
void fm1_panel_irq(void){
    fm1_timer5_ack();
    midi_poll();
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
        if((press&BOTH)&&!oct_held){
            if(!oct_pending)oct_at=now;
            oct_pending|=raw&BOTH;
        }
    }
    raw_prev=raw;
    /* Short chord window: either OCT on its own browses, both switch mode/slot. */
    if(oct_pending&&now-oct_at>=45u*TICKS_MS){
        if(oct_pending==BOTH){oct_held=1;oct_at=now;}
        else oct_events=oct_pending;
        oct_pending=0;
    }
    if(oct_held){
        if((stable&BOTH)!=BOTH){if(oct_held==1)oct_events=BOTH;oct_held=0;}
        else if(oct_held==1&&now-oct_at>=600u*TICKS_MS){oct_events=8u;oct_held=2;}
    }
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
    close_gate();playing=0;buffering=0;pending_stop=0;mounted=0;have_mask=0;enabled_mask=0;active_slot=0;edit_field=0;player.mask=0;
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
    for(unsigned i=0;i<PV_TRACKS;i++){
        index[i]=0;root[i]=60;channel[i]=0;
        int rc=mf_next_wav(&cursor,&selected[i]);
        if(rc<0){disconnect("DIRECTORY ERROR");return;}
        if(i)vol[i]=vol[0];
        if(rc==1){
            have_mask|=1u<<i;enabled_mask|=1u<<i;index[i]=i;
            dir[i]=cursor;dir[i].v=&vol[i];
        }else mf_root(&vol[i],&dir[i]);
    }
    status=have_mask?"READY":"NO WAV IN USB ROOT";dirty=1;
}
static void browse(int direction){
    if(!mounted||playing||buffering)return;
    unsigned i=active_slot,bit=1u<<i;
    if(edit_field==2){int n=(int)root[i]+direction;if(n>=0&&n<=127)root[i]=(unsigned)n;dirty=1;return;}
    if(edit_field==3){int n=(int)channel[i]+direction;if(n>=0&&n<=15)channel[i]=(unsigned)n;dirty=1;return;}
    if(edit_field==1){if(direction<0)enabled_mask&=~bit;else if(have_mask&bit)enabled_mask|=bit;dirty=1;return;}
    mf_entry e;mf_dir candidate=dir[i];int rc;
    if(!(have_mask&bit)){
        if(direction<0)return;
        mf_root(&vol[i],&candidate);rc=mf_next_wav(&candidate,&e);
        if(rc==1){dir[i]=candidate;selected[i]=e;index[i]=0;have_mask|=bit;enabled_mask|=bit;}
    }else if(direction>0){
        rc=mf_next_wav(&candidate,&e);
        if(rc==1){dir[i]=candidate;selected[i]=e;index[i]++;}
    }else{
        if(!index[i]){
            status="FIRST FILE";dirty=1;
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
    if(!mounted||!(have_mask&enabled_mask))return;
    buffering=1;status="CACHING ATTACKS";probe_status(status);
    memset(&player,0,sizeof player);
    for(unsigned i=0;i<PV_TRACKS;i++){
        vol[i].max_read_ticks=0;vol[i].reads=0;vol[i].errors=0;
        if(!(have_mask&enabled_mask&(1u<<i)))continue;
        if(pv_prepare(&player,i,&vol[i],&selected[i],pages,root[i],channel[i])){
            buffering=0;
            if(vol[i].errors||sie_fault){disconnect(pending_stop?"STOPPED - REMOUNT USB":"USB READ ERROR");return;}
            active_slot=i;status="UNSUPPORTED WAV";pending_stop=0;dirty=1;return;
        }
        if(pending_stop){buffering=0;pending_stop=0;status="STOPPED";dirty=1;return;}
    }
    pv_arm(&player,pages);
    buffering=0;
    /* Publish cached attacks and clear run counters atomically. */
    uint32_t ie=fm1_icfg();fm1_irq_off();
    audio_late=0;audio_max_ticks=0;midi_drops=0;midi_seen_drops=0;midi_rd=midi_wr;
    __asm__ volatile("" ::: "memory");render_gate=1;
    fm1_icfg_set(ie);fm1_irq_on();
    playing=1;pending_stop=0;status="MIDI ARMED";ui_row_next=0;dirty=1;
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
    textline(183,"PLAY: MOUNT / ARM / STOP",WHITE,1);
    textline(198,"OCT-/+: EDIT  BOTH: NEXT TRACK",WHITE,1);
    textline(211,"HOLD BOTH: FIELD / ARMED: MODE",WHITE,1);
    textline(225,"SEL:VOL  HOLD OCT AT BOOT:UPD",BLUE,1);
}
static void ui_row(unsigned row){
    char s[40]={0};unsigned i=0,y;uint16_t color=WHITE;
    if(row==0){
        y=42;str_add(s,&i,status);color=playing?GREEN:WHITE;
        if(playing){str_add(s,&i," VOICES:");num_add(s,&i,active_count());str_add(s,&i,"/");num_add(s,&i,player.capacity);}
        else{str_add(s,&i,"  EDIT:");str_add(s,&i,edit_field==0?"FILE":edit_field==1?"ON/OFF":edit_field==2?"ROOT":"CH");}
    }else if(row<=PV_TRACKS){
        unsigned lane=row-1,bit=1u<<lane;
        y=57+15u*lane;
        str_add(s,&i,active_slot==lane?"> ":"  ");
        num_add(s,&i,lane+1u);str_add(s,&i," " );
        str_add(s,&i,(have_mask&bit)?selected[lane].name:"OFF");
        color=pv_track_active(&player,lane)?GREEN:active_slot==lane?BLUE:WHITE;
        if(have_mask&bit){
            if(playing||(edit_field==0&&player.mask&bit&&player.track[lane].triggers)){
                str_add(s,&i," U:");num_add(s,&i,player.track[lane].underruns);
                str_add(s,&i," M:");num_add(s,&i,player.track[lane].triggers?player.track[lane].min_buffered:0);
            }else{
                str_add(s,&i," R:");num_add(s,&i,root[lane]);
                str_add(s,&i," CH:");num_add(s,&i,channel[lane]+1u);
            }
            str_add(s,&i,(enabled_mask&bit)?" ON":" OFF");

        }
    }else if(row==7){
        y=148;uint32_t max=0;
        for(unsigned j=0;j<PV_TRACKS;j++)if(vol[j].max_read_ticks>max)max=vol[j].max_read_ticks;
        str_add(s,&i,"USB MAX:");num_add(s,&i,max/FM1_TICKS_PER_US);
        str_add(s,&i,"US  DMA LATE:");num_add(s,&i,audio_late);
    }else if(row==8){
        y=161;
        str_add(s,&i,"VOL ");num_add(s,&i,volume_percent);str_add(s,&i,"% ");
        str_add(s,&i,gate_mode?"GATE":"ONE SHOT");str_add(s,&i," ISR:");
        num_add(s,&i,audio_max_ticks/FM1_TICKS_PER_US);str_add(s,&i,"US");
    }else{y=174;str_add(s,&i,"LOST:");num_add(s,&i,midi_drops);str_add(s,&i," STEAL:");num_add(s,&i,player.steals);str_add(s,&i," PITCH:");num_add(s,&i,player.rejected);}
    if(!(ui_valid&(1u<<row))||ui_colors[row]!=color||memcmp(ui_cache[row],s,sizeof s)){
        textline(y,s,color,1);memcpy(ui_cache[row],s,sizeof s);ui_colors[row]=color;ui_valid|=1u<<row;
    }
}
static void ui_draw(void){for(unsigned row=0;row<10;row++)ui_row(row);}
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
    fm1_uart1_midi_init(uart_ring,MIDI_RING);
    fm1_timer5_start(isr_timer5,1);
    fm1_guard_lock_top();fm1_irq_enable_all();
    ui_static();ui_draw();
    boot_pending=0;
    for(;;){
        fm1_wdt_feed();key_service();
        if(pending_stop&&(playing||buffering))stop_play("STOPPED");
        if(play_events){
            play_events=0;
            if(!mounted)mount_usb();else if((have_mask&enabled_mask)&&!playing&&!buffering)begin_play();
        }
        if(oct_events){
            unsigned e=oct_events;oct_events=0;
            if(e==BOTH){if(playing||buffering)gate_mode^=1;else active_slot=(active_slot+1u)%PV_TRACKS;dirty=1;}
            else if(e==8u){if(!playing&&!buffering){edit_field=(edit_field+1u)%4u;dirty=1;}}
            else if(!playing&&!buffering)browse(e==NEXT?1:-1);
        }
        if(playing){
            if(pv_service(&player)<0)disconnect(pending_stop?"STOPPED - REMOUNT USB":"USB READ ERROR");
            else if(pending_stop)stop_play("STOPPED");
        }
        uint32_t now=fm1_ticks();
        /* Detect removed media when idle, before accepting cached data. */
        if(mounted&&!buffering&&!active_count()&&now-media_at>=100u*TICKS_MS){
            media_at=now;
            if(!(sie_rd(US_DEVCTL)&0x40u)||sie_fault)disconnect("USB REMOVED");
        }
        /* During playback refresh at most one changed row, only with
           headroom on every live stream. Do not let LCD updates starve USB. */
        if(playing){
            if(pv_headroom(&player)&&now-screen_at>=100u*TICKS_MS){
                screen_at=now;ui_row(ui_row_next);ui_row_next=(ui_row_next+1u)%10u;
            }
        }else if(dirty||now-screen_at>=250u*TICKS_MS){
            dirty=0;screen_at=now;ui_draw();
        }
        if(!playing&&!buffering)fm1_delay_ms(1);
    }
}
