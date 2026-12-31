"""Compile and exercise the real firmware profile model (no ESP hardware)."""
from pathlib import Path
import os, shutil, subprocess, tempfile, sys
ROOT = Path(__file__).resolve().parents[1]
if '--source-check' in sys.argv:
    source=(ROOT/'firmware-src/main/families/c5_c6_c61/scout_signal_log.h').read_text()
    find=source[source.index('static unsigned scout_log_find_profile'):source.index('static unsigned scout_log_interval_used')]
    assert 'abs(' not in find, 'Profile identity must not fuzzy-merge adjacent frequencies'
    assert 'entry->kind == kind) return index' not in find, 'RID frequencies must remain distinct'
    assert 'strength > profile->strength' in source, 'Keep the historical peak, not the latest reading'
    assert source.index('profile->last_start = stamp;') > source.index('if (profile->open_interval == SCOUT_LOG_NONE) {'), 'Only a new detection interval changes its start'
    print('PASS: exact-identity source integration contract')
    raise SystemExit(0)
SOURCE = r'''
#include <assert.h>
#include <stdio.h>
#include "scout_signal_log.h"
int main(void) {
    scout_log_record(SCOUT_LOG_ANALOG,5800,50,1000000);
    scout_log_record(SCOUT_LOG_ANALOG,5805,40,2000000);
    scout_log_record(SCOUT_LOG_DIGITAL,5800,30,2000000);
    scout_log_record(SCOUT_LOG_O4,5800,35,2000000);
    scout_log_record(SCOUT_LOG_RID_WIFI,2412,-60,2000000);
    scout_log_record(SCOUT_LOG_RID_WIFI,2437,-65,2000000);
    assert(scout_log.profile_count==6); /* exact frequency + type, never fuzzy merge */
    scout_log_record(SCOUT_LOG_ANALOG,5800,20,3000000);
    assert(scout_log.profiles[0].strength==50);
    assert(scout_log.profiles[0].last_start.seconds==1);
    scout_log_lost(SCOUT_LOG_ANALOG,5800,4000000);
    assert(scout_log.profiles[0].last_end.seconds==4);
    scout_log_record(SCOUT_LOG_ANALOG,5800,60,5000000);
    assert(scout_log.profiles[0].last_start.seconds==5);
    assert(scout_log.profiles[0].first.seconds==1);
    assert(scout_log.profiles[0].strength==60);
    uint8_t intervals[SCOUT_LOG_INTERVAL_CAP];
    assert(scout_log_profile_intervals(0,intervals,SCOUT_LOG_INTERVAL_CAP)==2);
    assert(scout_log_alarm(SCOUT_LOG_ANALOG,5800));
    assert(scout_log_set_name(0,"Roof camera"));
    assert(scout_log_set_alarm(0,false));
    assert(!scout_log_alarm(SCOUT_LOG_ANALOG,5800));
    assert(scout_log_alarm(SCOUT_LOG_ANALOG,5805));
    scout_log_wipe_timelines();
    assert(scout_log_interval_used()==0 && scout_log.profile_count==6);
    assert(!strcmp(scout_log.preferences[0].name,"Roof camera") && scout_log.preferences[0].muted);
    assert(scout_log.profiles[0].first.seconds==1 && scout_log.profiles[0].strength==60);
    scout_log_wipe_names();
    assert(!scout_log.preferences[0].name[0] && scout_log.preferences[0].muted);
    scout_log_set_name(1,"Other");
    assert(scout_log_forget(0));
    assert(scout_log.profile_count==5 && !strcmp(scout_log.preferences[0].name,"Other"));
    assert(!scout_log_set_name(0,"1234567890123456789012345"));
    assert(!scout_log_set_name(99,"invalid"));
    puts("PASS: selective wipes, alarm isolation, name validation, profile forget/remapping");
    scout_profile_config_t c=scout_profile_config_defaults(100000,16000);
    assert(scout_profile_config_valid(&c) && c.policy==0);
    assert(c.version==3 && c.detection_timeout_s==5);   /* new default: 5 s */
    assert(c.timeline_limit==16 && c.timeline_limit!=2);   /* never the old 2-entry default */
    assert(scout_profile_config_defaults(30000,4000).timeline_limit==8);
    {scout_profile_config_t v2=c;v2.version=2;v2.timeline_limit=2;   /* saved with the old default */
     assert(scout_profile_config_valid(&v2) && scout_profile_config_migrate(&v2) && v2.version==3 && v2.timeline_limit==16);
     assert(!scout_profile_config_migrate(&v2));
     v2.version=2;v2.timeline_limit=4;assert(scout_profile_config_migrate(&v2) && v2.timeline_limit==4);   /* other values kept */
     v2.version=2;v2.timeline_limit=48;assert(scout_profile_config_migrate(&v2) && v2.timeline_limit==48);
     v2.version=1;v2.detection_timeout_s=16;v2.timeline_limit=2;   /* v1 gets both migrations */
     assert(scout_profile_config_migrate(&v2) && v2.version==3 && v2.detection_timeout_s==5 && v2.timeline_limit==16);}
    assert(scout_profile_range_ok(5362,5945) && scout_profile_range_ok(5658,5917) && !scout_profile_range_ok(5800,5800));
    assert(!scout_profile_range_ok(5900,5800) && !scout_profile_range_ok(2400,5945) && !scout_profile_range_ok(5362,5946));
    assert(scout_profile_timeout_ok(3) && scout_profile_timeout_ok(120) && !scout_profile_timeout_ok(2) && !scout_profile_timeout_ok(121));
    {unsigned v=0;assert(scout_profile_parse_number("5362",&v) && v==5362 && scout_profile_parse_number("0",&v) && !v);
     assert(!scout_profile_parse_number("",&v) && !scout_profile_parse_number("12a",&v) && !scout_profile_parse_number("123456",&v));}
    {scout_profile_config_t old=c;old.version=1;old.detection_timeout_s=16;   /* a saved version-1 config */
     assert(scout_profile_config_valid(&old) && scout_profile_config_migrate(&old) && old.version==3 && old.detection_timeout_s==5);
     old.version=1;old.detection_timeout_s=60;assert(scout_profile_config_migrate(&old) && old.detection_timeout_s==60);
     assert(!scout_profile_config_migrate(&old));}
    assert(scout_profile_config_defaults(30000,4000).profile_limit<c.profile_limit);
    c.policy=SCOUT_POLICY_WIPE_NAMES|SCOUT_POLICY_ALARM;
    assert(scout_policy_actions(&c,false)==0);
    assert(scout_policy_actions(&c,true)==(SCOUT_POLICY_WIPE_NAMES|SCOUT_POLICY_ALARM));
    c.policy|=SCOUT_POLICY_WIPE_EVERYTHING|SCOUT_POLICY_WIPE_TIMELINES;
    assert(scout_policy_actions(&c,true)==(SCOUT_POLICY_WIPE_EVERYTHING|SCOUT_POLICY_ALARM));
    assert(!scout_authenticated_export_available());
    scout_log_live_clear();
    scout_log_record(SCOUT_LOG_ANALOG,5805,5,6000000);
    scout_log_record(SCOUT_LOG_RID_WIFI,2412,-40,6000000);
    scout_type_reading_t types[10];
    scout_log_type_readings(6000000,types);
    assert(types[0].kind==SCOUT_LOG_RID_WIFI && types[0].active);
    assert(types[1].kind==SCOUT_LOG_ANALOG && types[1].percent==12);
    assert(!types[2].active && types[2].percent==0);
    scout_log_record(SCOUT_LOG_ANALOG,5805,40,7000000);
    scout_log_record(SCOUT_LOG_RID_WIFI,2412,-90,7000000);
    scout_log_type_readings(7000000,types);
    assert(types[0].kind==SCOUT_LOG_ANALOG && types[0].mhz==5805);
    assert(types[1].kind==SCOUT_LOG_RID_WIFI && types[1].strength==-90);
    scout_log_expire(200000000);
    scout_log_type_readings(200000000,types);
    for(unsigned i=0;i<10;i++) assert(types[i].kind==i && !types[i].active && types[i].percent==0);
    scout_log=(scout_log_t){.run=1};scout_log_intervals_ready=false;
    scout_profile_config=scout_profile_config_defaults(100000,16000);
    scout_log_record(SCOUT_LOG_ANALOG,5800,10,1000000);
    scout_log_lost(SCOUT_LOG_ANALOG,5800,1100000);
    scout_log_record(SCOUT_LOG_ANALOG,5800,11,1200000);
    scout_log_lost(SCOUT_LOG_ANALOG,5800,1300000);
    assert(scout_log.profiles[0].open_interval==SCOUT_LOG_NONE && scout_log_interval_used()==2);
    for(unsigned i=0;i<SCOUT_LOG_INTERVAL_CAP;i++) if(scout_log.intervals[i].profile==0) assert(scout_log.intervals[i].end.run==1);
    scout_profile_config.timeline_limit=1;
    scout_log_record(SCOUT_LOG_ANALOG,5800,12,2000000);
    assert(scout_log_interval_used()==1);
    scout_log_set_name(0,"Name with trailing bytes");
    scout_log_wipe_names();
    for(unsigned i=0;i<sizeof(scout_log.preferences[0].name);i++)assert(scout_log.preferences[0].name[i]==0);
    puts("PASS: same-second reacquisition loss, lowered timeline limit, complete in-memory name wipe");
    {   /* Regression: every detect/silent/detect cycle makes a NEW timeline entry, with default limits. */
        scout_log=(scout_log_t){.run=1};scout_log_intervals_ready=false;scout_log_live_clear();
        scout_profile_config=scout_profile_config_defaults(100000,16000);
        const int64_t T=(int64_t)scout_profile_config.detection_timeout_s*1000000;
        int64_t now=10000000;
        for(unsigned cycle=0;cycle<6;cycle++){
            scout_log_expire(now);scout_log_record(SCOUT_LOG_ANALOG,5843,20,now);
            scout_log_expire(now+T-1000000);scout_log_record(SCOUT_LOG_ANALOG,5843,20,now+T-1000000);   /* gap < T: continuous */
            assert(scout_log_interval_used()==cycle+1);
            now+=T-1000000+T;scout_log_expire(now);   /* silent for >= T: Lost */
            assert(scout_log.profiles[0].open_interval==SCOUT_LOG_NONE);
            now+=3000000;
        }
        assert(scout_log_interval_used()==6 && scout_log.profile_count==1);
        scout_log.mode=SCOUT_LOG_MODE_CHRONO;
        scout_log_row_t rows[SCOUT_LOG_INTERVAL_CAP];
        assert(scout_log_build_rows(rows,SCOUT_LOG_INTERVAL_CAP)==6);
        for(unsigned i=1;i<6;i++) assert(scout_log_stamp_key(rows[i-1].start)>scout_log_stamp_key(rows[i].start));
        for(unsigned i=0;i<6;i++) assert(rows[i].end.seconds>rows[i].start.seconds);
        uint8_t ids[SCOUT_LOG_INTERVAL_CAP];assert(scout_log_profile_intervals(0,ids,SCOUT_LOG_INTERVAL_CAP)==6);
        /* A gap of exactly T closes the entry and the next detection opens a new one. */
        scout_log=(scout_log_t){.run=1};scout_log_intervals_ready=false;scout_log_live_clear();
        scout_log_record(SCOUT_LOG_ANALOG,5843,20,10000000);
        scout_log_expire(10000000+T-1);assert(scout_log.profiles[0].open_interval!=SCOUT_LOG_NONE);
        scout_log_expire(10000000+T);assert(scout_log.profiles[0].open_interval==SCOUT_LOG_NONE);
        scout_log_record(SCOUT_LOG_ANALOG,5843,20,10000000+T);assert(scout_log_interval_used()==2);
        /* Receiver "lost" hints (analog sync, ELRS/DJI age, digital change) honor the timeout too. */
        scout_log=(scout_log_t){.run=1};scout_log_intervals_ready=false;scout_log_live_clear();
        scout_log_record(SCOUT_LOG_ANALOG,5843,20,10000000);
        scout_log_lost_timeout(SCOUT_LOG_ANALOG,5843,10000000+3000000);assert(scout_log.profiles[0].open_interval!=SCOUT_LOG_NONE);
        scout_log_lost_timeout(SCOUT_LOG_ANALOG,5843,10000000+T);assert(scout_log.profiles[0].open_interval==SCOUT_LOG_NONE);
        /* The shared pool evicts the globally oldest entry only when truly full. */
        scout_log=(scout_log_t){.run=1};scout_log_intervals_ready=false;scout_log_live_clear();
        scout_profile_config=scout_profile_config_defaults(100000,16000);scout_profile_config.timeline_limit=48;
        for(unsigned i=0;i<SCOUT_LOG_INTERVAL_CAP+4;i++){
            const int64_t at=(int64_t)(i+1)*20000000;
            scout_log_record(SCOUT_LOG_ANALOG,5843,20,at);scout_log_lost(SCOUT_LOG_ANALOG,5843,at+6000000);
            assert(scout_log_interval_used()==(i+1<SCOUT_LOG_INTERVAL_CAP?i+1:SCOUT_LOG_INTERVAL_CAP));
        }
        assert(scout_log_build_rows(rows,SCOUT_LOG_INTERVAL_CAP)==SCOUT_LOG_INTERVAL_CAP && rows[0].start.seconds==(SCOUT_LOG_INTERVAL_CAP+4)*20u);
        scout_profile_config=scout_profile_config_defaults(100000,16000);
        /* Chrono is a pure view of the same interval records: row count == sum of profile timeline lengths, through
         * new starts, losses, per-profile limit pruning and Forget. */
        scout_log=(scout_log_t){.run=1};scout_log_intervals_ready=false;scout_log_live_clear();
        scout_profile_config.timeline_limit=3;scout_log.mode=SCOUT_LOG_MODE_CHRONO;
        for(unsigned cycle=0;cycle<5;cycle++){
            const int64_t at=(int64_t)(cycle+1)*30000000;
            scout_log_record(SCOUT_LOG_ANALOG,5800,10,at);scout_log_record(SCOUT_LOG_ELRS,5700,10,at);
            unsigned total=0;for(unsigned p=0;p<scout_log.profile_count;p++)total+=scout_log_profile_intervals(p,ids,SCOUT_LOG_INTERVAL_CAP);
            assert(scout_log_build_rows(rows,SCOUT_LOG_INTERVAL_CAP)==total && total==scout_log_interval_used());
            scout_log_lost(SCOUT_LOG_ANALOG,5800,at+6000000);
        }
        assert(scout_log.profile_count==2 && scout_log_profile_intervals(0,ids,SCOUT_LOG_INTERVAL_CAP)==3);   /* pruned to the limit in both views */
        {unsigned n=scout_log_build_rows(rows,SCOUT_LOG_INTERVAL_CAP),mine=0;for(unsigned i=0;i<n;i++){if(rows[i].profile==0)mine++;}assert(mine==3);}
        assert(scout_log_forget(0));
        {unsigned n=scout_log_build_rows(rows,SCOUT_LOG_INTERVAL_CAP);assert(n==scout_log_interval_used());for(unsigned i=0;i<n;i++)assert(rows[i].profile==0);}
        scout_profile_config=scout_profile_config_defaults(100000,16000);
    }
    puts("PASS: six detect/lost cycles make six timeline+Chrono entries, sub-timeout gap is continuous, exact-timeout gap splits, pool evicts oldest only when full");
    puts("PASS: policy defaults, action isolation, master override, no action without rejection, live per-type ranking and expiry");
    puts("PASS: exact profile identity, historical peak, continuous detection start, loss/reacquisition timeline");
}
'''
with tempfile.TemporaryDirectory(prefix='scout-profiles-') as temp:
    folder=Path(temp); (folder/'test.c').write_text(SOURCE)
    cc=shutil.which('cc') or shutil.which('gcc') or shutil.which('clang')
    if not cc: raise SystemExit('Activate a host C compiler')
    exe=folder/('test.exe' if os.name=='nt' else 'test')
    subprocess.run([cc,'-std=gnu11','-O1','-I'+str(ROOT/'firmware-src/main/families/c5_c6_c61'),str(folder/'test.c'),'-o',str(exe)],check=True)
    if '--compile-only' not in sys.argv:
        subprocess.run([str(exe)],check=True)
    else:
        print('PASS: profile C harness compiled (execution not attempted)')
