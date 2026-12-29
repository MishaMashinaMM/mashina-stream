/* SPDX-License-Identifier: GPL-3.0-only */
/* Panel scan adapted from MASHINA LOADER src/ui/main.c. */
#define PA(off) (*(volatile uint32_t *)(0x50000u+(off)))
#define PB(off) (*(volatile uint32_t *)(0x50040u+(off)))
#define PH(off) (*(volatile uint32_t *)(0x501c0u+(off)))
static void pa_level(unsigned pin,int high){if(high)PA(0)|=1u<<pin;else PA(0)&=~(1u<<pin);}
static void key_init(void){
    const uint32_t outs=(1u<<1)|(1u<<3)|(1u<<4)|(1u<<9)|(1u<<10), in=(1u<<6)
        |1u|(1u<<8)

        ;
    PA(0)&=~outs;PA(8)&=~outs;PA(8)|=in;PA(12)|=in;PA(16)|=in;PA(20)&=~in;
    PH(0)&=~((1u<<6)|(1u<<9));PH(8)&=~((1u<<6)|(1u<<9));
    PB(8)|=1u<<7;PB(12)|=1u<<7;PB(16)|=1u<<7;PB(20)&=~(1u<<7);
}
static void shift(uint16_t word){for(int i=15;i>=0;i--){pa_level(4,(word>>i)&1);pa_level(3,1);__asm__ volatile("csync" ::: "memory");pa_level(3,0);}pa_level(1,1);__asm__ volatile("csync" ::: "memory");pa_level(1,0);}
static int play_down(void){shift(0xfbffu);fm1_delay_us(10);int down=!(PA(4)&(1u<<6));shift(0xffffu);return down;}

/* K1=PA0 cols 8/9, K2=6/7, K3=4/5, K4=PB7 cols 0/1,
   from the hardware-tested MASHINA/Felucca FM1_ENC matrix. */
static unsigned knob_pair(unsigned a,unsigned b){
    shift(0xffffu^(1u<<a));fm1_delay_us(10);unsigned x=~PA(4)&1u;
    shift(0xffffu^(1u<<b));fm1_delay_us(10);return (x<<1)|(~PA(4)&1u);
}
static unsigned keys_scan(unsigned *enc,unsigned k[4],unsigned scan_knobs){
    shift(0xf7feu);fm1_delay_us(10);uint32_t a=~PA(4),ka=~PB(4);
    shift(0xeffdu);fm1_delay_us(10);uint32_t b=~PA(4),kb=~PB(4);
    *enc=((a&1u)<<1)|(b&1u);
    if(scan_knobs){
        k[0]=knob_pair(8,9);k[1]=knob_pair(6,7);k[2]=knob_pair(4,5);
        k[3]=((ka>>6)&2u)|((kb>>7)&1u);
    }
    return (unsigned)play_down()|((a&(1u<<8))?2u:0u)|((b&(1u<<8))?4u:0u);
}
