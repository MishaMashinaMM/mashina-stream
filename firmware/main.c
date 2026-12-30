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

static mf_volume vol;
static mf_dir dir[PV_TRACKS];
static mf_entry selected[PV_TRACKS];
static pv_player player;
static pv_memory memory __attribute__((aligned(4)));
static int32_t abuf[2u*HALF_WORDS] __attribute__((aligned(4)));
static int32_t mix[HALF_FRAMES];
static volatile uint32_t render_gate, gain=64, audio_late, audio_max_ticks,audio_clipped;
#define MIDI_RING 128u
#define MIDI_QUEUE 64u
static volatile uint8_t uart_ring[MIDI_RING] __attribute__((aligned(16)));
static uint32_t uart_rd;
static stream_midi midi_parser;
static uint16_t midi_events[MIDI_QUEUE];
static volatile uint32_t midi_wr,midi_rd,midi_drops;
static uint32_t midi_seen_drops;
static volatile unsigned gate_mode,mix_mode=PV_MIX_SUM;

static uint32_t last_half=2;
static unsigned mounted, have_mask, enabled_mask, root[PV_TRACKS], channel[PV_TRACKS], index[PV_TRACKS], active_slot, playing, buffering;
static unsigned single_root,instrument_root,multi_mask,edit_page;
static volatile unsigned volume_percent=50, panel_raw;
static unsigned ui_row_next, ui_valid;
static char ui_cache[10][40];
static uint16_t ui_colors[10];
static stream_encoder select_encoder,knob_encoder[4];
static volatile int32_t knob_steps[4];
static unsigned knobs_were_scanned;
static uint32_t read_at,read_base,read_peak;
static unsigned dirty=1, pending_stop, play_events, oct_events, oct_pending;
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
    /* Wide accumulation preserves fixed per-voice levels in SUM mode.
       Master gain precedes the final signed 24-bit clamp. */
    audio_clipped+=pv_render_bus(gated?&player:0,abuf+half*HALF_WORDS,mix,
                                HALF_FRAMES,mix_mode,gain);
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
    unsigned enc,k[4],scan_knobs=!render_gate;
    panel_raw=keys_scan(&enc,k,scan_knobs);
    if(scan_knobs){
        for(unsigned i=0;i<4;i++){
            int32_t n=knob_steps[i]+stream_encoder_sample(&knob_encoder[i],k[i]);
            knob_steps[i]=n>127?127:n< -127?-127:n;
        }
    }else if(knobs_were_scanned){
        for(unsigned i=0;i<4;i++){knob_encoder[i].ready=0;knob_steps[i]=0;}
    }
    knobs_were_scanned=scan_knobs;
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
    /* Chord toggles gate; individual OCT presses select an editing page. */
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
    close_gate();playing=0;buffering=0;pending_stop=0;mounted=0;have_mask=0;enabled_mask=0;active_slot=0;player.mask=0;read_peak=0;
    fm1_usb_host_off();status=why;dirty=1;
}
static unsigned source_root(unsigned lane){return (multi_mask&(1u<<lane))?instrument_root:single_root;}
static int source_next(unsigned lane,mf_dir *cursor,mf_entry *e){
    return (multi_mask&(1u<<lane))?mf_next_dir(cursor,e):mf_next_wav(cursor,e);
}
static void mount_usb(void){
    disconnect("MOUNTING USB");
    sie_fault=0;probe_status(status);
    if(us_mount()||sie_fault){disconnect(us_err?us_err:"USB ERROR");return;}
    if(mf_mount(&vol,read_sector,ticks_cb,0,us_blocks)){disconnect("FAT32 REQUIRED");return;}
    mf_entry folder;int rc=mf_find_dir(&vol,vol.root,"STREAMER",&folder);
    if(rc<0){disconnect("DIRECTORY ERROR");return;}
    single_root=rc?folder.cluster:vol.root;instrument_root=0;multi_mask=0;
    if(rc){
        rc=mf_find_dir(&vol,single_root,"INSTRUMENTS",&folder);
        if(rc<0){disconnect("DIRECTORY ERROR");return;}
        if(rc)instrument_root=folder.cluster;
    }
    mounted=1;mf_dir cursor;
    if(mf_open_dir(&vol,single_root,&cursor)){disconnect("DIRECTORY ERROR");return;}
    /* Prefer existing single-WAV workflow; a pure instrument stick opens
       directly in MULTI. Empty tracks can be assigned on the ASSIGN page. */
    rc=mf_next_wav(&cursor,&selected[0]);
    if(rc<0){disconnect("DIRECTORY ERROR");return;}
    if(!rc&&instrument_root){
        multi_mask=(1u<<PV_TRACKS)-1u;
        if(mf_open_dir(&vol,instrument_root,&cursor)){disconnect("DIRECTORY ERROR");return;}
        rc=mf_next_dir(&cursor,&selected[0]);
        if(rc<0){disconnect("DIRECTORY ERROR");return;}
    }
    for(unsigned i=0;i<PV_TRACKS;i++){
        index[i]=0;root[i]=60;channel[i]=0;
        if(i)rc=source_next(i,&cursor,&selected[i]);
        if(rc<0){disconnect("DIRECTORY ERROR");return;}
        if(rc==1){
            have_mask|=1u<<i;enabled_mask|=1u<<i;index[i]=i;
            dir[i]=cursor;
        }else (void)mf_open_dir(&vol,source_root(i),&dir[i]);
    }
    status=have_mask?"READY":"NO WAV OR INSTRUMENT";dirty=1;
}
static void browse(int delta){
    if(!mounted||playing||buffering||!delta)return;
    unsigned i=active_slot,bit=1u<<i,base=source_root(i);
    if(!base){status="NO INSTRUMENTS FOLDER";dirty=1;return;}
    mf_entry e;mf_dir candidate=dir[i];int rc=0;
    uint32_t target=index[i];
    if(!(have_mask&bit)){if(delta<0)return;target=(unsigned)delta-1u;}
    else if(delta<0){unsigned n=(unsigned)-delta;target=n>target?0:target-n;}
    else if(target<=UINT32_MAX-(unsigned)delta)target+=(unsigned)delta;
    if(!(have_mask&bit)||target<index[i]){
        if(mf_open_dir(&vol,base,&candidate)){disconnect("DIRECTORY ERROR");return;}
        for(uint32_t j=0;j<=target;j++){
            rc=source_next(i,&candidate,&e);if(rc!=1)break;
            dir[i]=candidate;selected[i]=e;index[i]=j;
            if(!(have_mask&bit))enabled_mask|=bit;
            have_mask|=bit;
        }
    }else{
        while(index[i]<target){
            rc=source_next(i,&candidate,&e);if(rc!=1)break;
            dir[i]=candidate;selected[i]=e;index[i]++;
        }
    }
    if(rc<0){disconnect("DIRECTORY ERROR");return;}
    player.mask&=~bit;status=rc==1?"READY":delta<0?"FIRST SOURCE":"END OF LIST";dirty=1;
}
static void change_source_mode(unsigned lane,unsigned multi){
    unsigned bit=1u<<lane;
    if(!!(multi_mask&bit)==multi)return;
    uint32_t base=multi?instrument_root:single_root;
    if(!base){status="NO INSTRUMENTS FOLDER";dirty=1;return;}
    mf_dir candidate;mf_entry e;
    if(mf_open_dir(&vol,base,&candidate)){disconnect("DIRECTORY ERROR");return;}
    int rc=multi?mf_next_dir(&candidate,&e):mf_next_wav(&candidate,&e);
    if(rc<0){disconnect("DIRECTORY ERROR");return;}
    if(!rc){status=multi?"NO INSTRUMENTS":"NO SINGLE WAVS";dirty=1;return;}
    if(multi)multi_mask|=bit;else multi_mask&=~bit;
    if(!(have_mask&bit))enabled_mask|=bit;
    have_mask|=bit;selected[lane]=e;dir[lane]=candidate;index[lane]=0;
    player.mask&=~bit;status="READY";dirty=1;
}
static unsigned clamped(unsigned value,int delta,unsigned max){
    int n=(int)value+delta;return n<0?0u:(unsigned)n>max?max:(unsigned)n;
}
static void knob_service(void){
    if(playing||buffering)return;
    int32_t k[4];uint32_t ie=fm1_icfg();fm1_irq_off();
    for(unsigned i=0;i<4;i++){k[i]=knob_steps[i];knob_steps[i]=0;}
    fm1_icfg_set(ie);fm1_irq_on();
    if(!mounted)return;
    if(k[0]){active_slot=clamped(active_slot,k[0],PV_TRACKS-1u);dirty=1;}
    if(edit_page==0u){
        if(k[2])change_source_mode(active_slot,k[2]>0);
        if(k[1])browse(k[1]);
        if(k[3]){channel[active_slot]=clamped(channel[active_slot],k[3],15);dirty=1;}
    }else if(edit_page==1u){
        unsigned bit=1u<<active_slot;
        if(k[1]){
            if(k[1]>0&&(have_mask&bit))enabled_mask|=bit;
            else if(k[1]<0)enabled_mask&=~bit;
            dirty=1;
        }
        if(k[2]&&!(multi_mask&bit)){root[active_slot]=clamped(root[active_slot],k[2],127);dirty=1;}
        if(k[3]){gate_mode=k[3]>0;dirty=1;}
    }else{
        if(k[3]){mix_mode=k[3]>0?PV_MIX_SUM:PV_MIX_AVG;dirty=1;}
    }
}
static void prepare_failed(unsigned lane,int rc){
    buffering=0;
    if(vol.errors||sie_fault){disconnect(pending_stop?"STOPPED - REMOUNT USB":"USB READ ERROR");return;}
    active_slot=lane;status=pending_stop?"STOPPED":rc==-2?"INSTRUMENT RAM LIMIT":
        rc==-3?"DUPLICATE MIDI NOTE":rc==-4?"NO NUMBERED WAVS":"INVALID WAV OR FOLDER";
    pending_stop=0;dirty=1;
}
static void begin_play(void){
    close_gate();
    if(!mounted||!(have_mask&enabled_mask))return;
    buffering=1;status="CACHING ATTACKS";probe_status(status);
    memset(&player,0,sizeof player);
    vol.max_read_ticks=0;vol.reads=0;vol.errors=0;
    /* Single attack pages before multi source records and shared attacks. */
    for(unsigned multi=0;multi<2;multi++){
        for(unsigned i=0;i<PV_TRACKS;i++){
            unsigned bit=1u<<i;
            if(!(have_mask&enabled_mask&bit)||!!(multi_mask&bit)!=multi)continue;
            int rc=multi?pv_prepare_multi(&player,i,&vol,selected[i].cluster,&memory,channel[i]):
                pv_prepare(&player,i,&vol,&selected[i],&memory,root[i],channel[i]);
            if(rc||pending_stop){prepare_failed(i,rc);return;}
        }
    }
    if(player.multi_samples){
        status="CACHING INSTRUMENTS";probe_status(status);
        if(pv_cache_multi(&player)||pending_stop){prepare_failed(active_slot,-1);return;}
    }
    pv_arm(&player,&memory);
    read_peak=0;read_at=fm1_ticks();read_base=vol.reads;
    buffering=0;
    /* Publish cached attacks and clear run counters atomically. */
    uint32_t ie=fm1_icfg();fm1_irq_off();
    audio_late=0;audio_max_ticks=0;audio_clipped=0;midi_drops=0;midi_seen_drops=0;midi_rd=midi_wr;
    __asm__ volatile("" ::: "memory");render_gate=1;
    fm1_icfg_set(ie);fm1_irq_on();
    playing=1;pending_stop=0;status="MIDI ARMED";ui_row_next=0;dirty=1;
}
static void stop_play(const char *why){
    close_gate();playing=0;buffering=0;pending_stop=0;status=why;dirty=1;
}
static void str_add(char *s,unsigned *i,const char *v){while(*v&&*i<39u)s[(*i)++]=*v++;s[*i]=0;}
static void name_add(char *s,unsigned *i,const char *v,unsigned max){
    while(*v&&*i<39u&&max--){char c=*v++;s[(*i)++]=c>='a'&&c<='z'?c-'a'+'A':c;}
    s[*i]=0;
}
static void num_add(char *s,unsigned *i,uint32_t n){
    char tmp[10];unsigned j=0;
    do {tmp[j++]=(char)('0'+n%10u);n/=10u;}while(n);
    while(j&&*i<39u)s[(*i)++]=tmp[--j];
    s[*i]=0;
}
static void ui_page(void){
    const char *hint=edit_page==0u?"K1 TRK K2 FILE K3 S/M K4 CH":
        edit_page==1u?"K1 TRK K2 ON/OFF K3 ROOT K4 GATE":"K1 TRK   K4 AVG/SUM   SEL VOL";
    textline(198,hint,WHITE,1);
    textline(211,"OCT-/+: PAGE  BOTH: GATE",WHITE,1);
}
static void ui_static(void){
    textline(8,"MASHINA STREAM",BLUE,2);
    lcd_fill(0,31,240,1,BLUE);lcd_sync();
    textline(183,"PLAY: MOUNT / ARM / STOP",WHITE,1);
    ui_page();
    textline(225,"SEL:VOL  HOLD OCT AT BOOT:UPD",BLUE,1);
}
static void ui_row(unsigned row){
    char s[40]={0};unsigned i=0,y;uint16_t color=WHITE;
    if(row==0){
        y=42;if(!playing&&!buffering)str_add(s,&i,edit_page==0u?"ASSIGN ":edit_page==1u?"EDIT ":"MIX ");
        if(!playing&&!buffering&&!edit_page&&(have_mask&(1u<<active_slot))&&status[0]=='R'&&status[1]=='E'&&status[2]=='A'&&status[3]=='D'&&status[4]=='Y'&&status[5]==0)
            name_add(s,&i,selected[active_slot].name,22);
        else str_add(s,&i,status);
        color=playing?GREEN:WHITE;
        if(playing){str_add(s,&i," VOICES:");num_add(s,&i,active_count());str_add(s,&i,"/");num_add(s,&i,player.capacity);}
        else if(player.mask&(1u<<active_slot)){str_add(s,&i," T");num_add(s,&i,active_slot+1);str_add(s,&i," U:");num_add(s,&i,player.track[active_slot].underruns);str_add(s,&i," M:");num_add(s,&i,player.track[active_slot].min_buffered==UINT32_MAX?0:player.track[active_slot].min_buffered);}
    }else if(row<=PV_TRACKS){
        unsigned lane=row-1,bit=1u<<lane;
        y=57+15u*lane;
        str_add(s,&i,active_slot==lane?"+ ":"  ");
        num_add(s,&i,lane+1u);str_add(s,&i," " );
        str_add(s,&i,(multi_mask&bit)?"M ":"S ");
        if(have_mask&bit){
            /* Reserve columns for settings and counters on the small LCD. */
            name_add(s,&i,selected[lane].name,12);
        }else str_add(s,&i,"-");
        color=pv_track_active(&player,lane)?GREEN:active_slot==lane?BLUE:WHITE;
        if(have_mask&bit){
            /* The WAV header selects the rate independently for every track.
               Show it once prepared, retaining it after STOP until reassigned. */
            uint32_t rate=pv_track_rate(&player,lane);
            if(rate)str_add(s,&i,rate==11025u?" 11K":rate==22050u?" 22K":" 44K");
            else if((player.mask&bit)&&(multi_mask&bit))str_add(s,&i," MIX");
            if(playing){
                str_add(s,&i," U:");num_add(s,&i,player.track[lane].underruns);
                str_add(s,&i," M:");num_add(s,&i,player.track[lane].min_buffered==UINT32_MAX?0:player.track[lane].min_buffered);
            }else{
                if(edit_page==1u){
                    if(multi_mask&bit)str_add(s,&i," EXACT");
                    else{str_add(s,&i," R:");num_add(s,&i,root[lane]);}
                }else{str_add(s,&i," CH:");num_add(s,&i,channel[lane]+1u);}
                if((multi_mask&bit)&&(player.mask&bit)){str_add(s,&i," N:");num_add(s,&i,player.track[lane].count);}
            }
            str_add(s,&i,(enabled_mask&bit)?" ON":" OFF");

        }
    }else if(row==7){
        y=148;str_add(s,&i,"USB:");num_add(s,&i,vol.max_read_ticks/FM1_TICKS_PER_US);
        str_add(s,&i,"US R/S:");num_add(s,&i,read_peak);str_add(s,&i," DMA:");num_add(s,&i,audio_late);
    }else if(row==8){
        y=161;
        str_add(s,&i,"V:");num_add(s,&i,volume_percent);str_add(s,&i,"% ");
        str_add(s,&i,mix_mode==PV_MIX_SUM?"SUM ":"AVG ");
        str_add(s,&i,gate_mode?"GATE":"SHOT");str_add(s,&i," ISR:");
        num_add(s,&i,audio_max_ticks/FM1_TICKS_PER_US);
        str_add(s,&i," CLP:");num_add(s,&i,audio_clipped);
    }else{y=174;str_add(s,&i,"LOST:");num_add(s,&i,midi_drops);str_add(s,&i," STEAL:");num_add(s,&i,player.steals);str_add(s,&i," MISS:");num_add(s,&i,player.rejected);str_add(s,&i," WAIT:");num_add(s,&i,player.waits);}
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
    unsigned enc,k[4];
    panel_raw=keys_scan(&enc,k,1);
    if((panel_raw&BOTH)==BOTH){boot_pending=0;fm1_enter_uboot();}
    (void)stream_encoder_sample(&select_encoder,enc);
    for(unsigned i=0;i<4;i++)(void)stream_encoder_sample(&knob_encoder[i],k[i]);
    fm1_audio_init(abuf,HALF_WORDS,isr_alnk0,3);
    fm1_uart1_midi_init(uart_ring,MIDI_RING);
    fm1_timer5_start(isr_timer5,1);
    fm1_guard_lock_top();fm1_irq_enable_all();
    ui_static();ui_draw();
    boot_pending=0;
    for(;;){
        fm1_wdt_feed();key_service();
        if(pending_stop&&(playing||buffering))stop_play("STOPPED");
        knob_service();
        if(play_events){
            play_events=0;
            if(!mounted)mount_usb();else if((have_mask&enabled_mask)&&!playing&&!buffering)begin_play();
        }
        if(oct_events){
            unsigned e=oct_events;oct_events=0;
            if(e==BOTH){gate_mode^=1;dirty=1;}
            else if(!playing&&!buffering&&mounted){
                edit_page=clamped(edit_page,e==NEXT?1:-1,2);ui_page();dirty=1;
            }
        }
        if(playing){
            if(pv_service(&player)<0)disconnect(pending_stop?"STOPPED - REMOUNT USB":"USB READ ERROR");
            else if(pending_stop)stop_play("STOPPED");
        }
        uint32_t now=fm1_ticks();
        if(playing&&now-read_at>=1000u*TICKS_MS){
            uint32_t ms=(now-read_at)/TICKS_MS,r=(vol.reads-read_base)*1000u/ms;
            if(r>read_peak)read_peak=r;
            read_at=now;read_base=vol.reads;
        }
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
