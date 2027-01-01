#!/usr/bin/env python3
"""Exercise the actual current WS2812 driver, sharing platform stubs with receive tests."""
import ast
from pathlib import Path
import os,shutil,subprocess,tempfile,sys
R=Path(__file__).resolve().parents[1]
# Reuse the same LEDC/GPIO/timer/audio platform boundary, not a second stale driver API.
tree=ast.parse((R/'tools/test_receive_alerts.py').read_text())
platform=next(ast.literal_eval(node.value) for node in tree.body if isinstance(node,ast.Assign) and any(isinstance(t,ast.Name) and t.id=='harness' for t in node.targets))
platform=platform.replace('#define CYD_PIN_LED -1','#define CYD_PIN_LED 27')
platform=platform.replace('typedef struct { unsigned unused; } rmt_symbol_word_t;','typedef struct { unsigned level0,duration0,level1,duration1; } rmt_symbol_word_t;')
old='static int rmt_transmit(void*a,void*b,const void*c,size_t d,const rmt_transmit_config_t*e) { return 0; }'
assert old in platform,'Receive test platform changed; update the counted RMT boundary'
platform=platform.replace(old,r'''
static unsigned attempts,accepted,last_grb;
static bool busy;
static int rmt_transmit(void *channel,void *encoder,const void *data,size_t bytes,const rmt_transmit_config_t *cfg) {
    assert(channel && encoder && bytes==25*sizeof(rmt_symbol_word_t) && cfg->flags.queue_nonblocking);
    attempts++;if(busy)return 1;
    const rmt_symbol_word_t *symbols=data;unsigned grb=0;
    for(unsigned i=0;i<24;i++) {
        assert(symbols[i].level0==1 && symbols[i].level1==0 && symbols[i].duration0+symbols[i].duration1==12);
        assert(symbols[i].duration0==4 || symbols[i].duration0==8);
        grb=(grb<<1)|(symbols[i].duration0==8);
    }
    assert(!symbols[24].level0 && !symbols[24].level1 && symbols[24].duration0+symbols[24].duration1==3000);
    last_grb=grb;accepted++;return 0;
}
''')
platform+=r'''
#define RMT_CLK_SRC_DEFAULT 0
typedef struct {int gpio_num,clk_src,resolution_hz,mem_block_symbols,trans_queue_depth;} rmt_tx_channel_config_t;
typedef struct {int unused;} rmt_copy_encoder_config_t;
static int rmt_new_tx_channel(const rmt_tx_channel_config_t *cfg,void **out) {
    assert(cfg->gpio_num==27 && cfg->resolution_hz==10000000 && cfg->mem_block_symbols==48);*out=(void*)1;return 0;
}
static int rmt_new_copy_encoder(const rmt_copy_encoder_config_t *cfg,void **out){(void)cfg;*out=(void*)2;return 0;}
static int rmt_enable(void *channel){assert(channel);return 0;}
static int rmt_disable(void *channel){(void)channel;return 0;}
static int rmt_del_channel(void *channel){(void)channel;return 0;}
static int rmt_del_encoder(void *encoder){(void)encoder;return 0;}
'''
driver=(R/'firmware-src/components/cyd_c5/cyd_indicator.c').read_text()
driver='\n'.join(line for line in driver.splitlines() if not line.startswith('#include'))
code=platform+driver+r'''
static void advance(unsigned ticks){while(ticks--){clock_us+=8333;tick(NULL);}}
int main(void) {
    assert(cyd_indicator_init()==ESP_OK);assert(cyd_indicator_init()==ESP_OK);
    advance(1);assert(last_grb==0);
    static const unsigned colors[]={0,0x182000,0x082000,0x200000,0x000028};
    for(unsigned kind=1;kind<=4;kind++) {
        cyd_indicator_hits(1u<<(kind-1));advance(1);assert(last_grb==colors[kind]);
        advance(3);assert(last_grb==0);
    }
    busy=true;unsigned before=accepted;
    cyd_indicator_hits(2);advance(1);assert(accepted==before);
    busy=false;advance(1);assert(accepted==before+1 && last_grb==colors[2]);
    advance(3);
    cyd_indicator_enable(false,true);cyd_indicator_hits(4);advance(1);assert(last_grb==0);
    advance(3);cyd_indicator_enable(true,false);
    unsigned rates[]={0,900,0,0,0};cyd_indicator_signals(rates);
    assert((atomic_load(&rates_now)&255)==30);
    assert(attempts>accepted && accepted>=9);
    puts("PASS: actual WS2812 four-color/off bitstreams, reset timing, nonblocking retry, LED disable and current API rate clamp");
}
'''
with tempfile.TemporaryDirectory(prefix='scout-indicator-') as temp:
    t=Path(temp);(t/'test.c').write_text(code)
    cc=shutil.which('cc') or shutil.which('gcc') or shutil.which('clang')
    if not cc:raise SystemExit('Activate a host C compiler')
    exe=t/('test.exe' if os.name=='nt' else 'test')
    includes=[R/'firmware-src/components/cyd_c5/include',R/'firmware-src/main/families/c5_c6_c61']
    subprocess.run([cc,'-std=c11','-O1','-UNDEBUG',*['-I'+str(p) for p in includes],str(t/'test.c'),'-o',str(exe)],check=True)
    if '--compile-only' not in sys.argv:subprocess.run([str(exe)],check=True)
    else:print('PASS: WS2812 driver harness compiled (execution not attempted)')
