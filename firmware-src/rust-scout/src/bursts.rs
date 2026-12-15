// SPDX-License-Identifier: GPL-3.0-or-later
//! Control-link family from burst timing (A26).
//!
//! Input is a spectrogram of one slice (CSPEC-style u8 lines, 0.5 dB steps). Bursts are boxes of
//! cells 6 dB over a per-bin floor; bursts with the same length and width are one emitter
//! wherever they hop; the emitter's frame period is the largest period whose multiples explain
//! its gaps (a hopper visits one slice only every few frames). Bandwidth, burst length and period
//! are then scored against the periodic emitters of xng's drone-rf profiles (`link_profiles.rs`).
//! Method after xng `drone-rf` (airframesio/xng, MIT): segment.rs, track.rs, profiles.rs.

use crate::link_profiles::{DEVICES, FAMILIES, PROFILES};

pub const MAX_BINS: usize = 256;
const MAX_OPEN: usize = 12;
const MAX_EMITTERS: usize = 8;
const MAX_STARTS: usize = 64;
/// Cells this far over the floor are on, in 0.5 dB steps. A line is one unaveraged FFT, so a
/// noise cell's power is exponential: its 25th percentile (the floor) sits 5.4 dB under its mean,
/// and 14 dB over the floor is 8.6 dB over the mean, which noise passes in 1 cell of 2,900.
const ON: u16 = 28;
/// A burst's width is the bins within 15 dB of its peak.
const EDGE: u8 = 30;
const WARMUP_LINES: u32 = 64;
/// A strong burst leaks into every bin through the window's sidelobes: cells more than 20 dB
/// under the line's peak are not part of any burst.
const LEAK: u8 = 40;
/// Longer than this is a continuous carrier, not a control burst.
const MAX_BURST_US: u32 = 30_000;
const MIN_PERIOD_US: u32 = 800;
/// mean z² under 2·ln 2 is xng's score exp(-z²/2) over 0.5.
const MATCH_Z2: f32 = 1.386;

#[derive(Clone, Copy)]
struct Open { start_us: u32, last_us: u32, lo: u16, hi: u16, peak: u8, peak_bin: u16, seen: bool, prof: [u8; MAX_BINS] }

#[derive(Clone, Copy)]
struct Emitter { bursts: u32, burst_us: u32, width: u32, starts: [u32; MAX_STARTS], n: u16, head: u16, bins: [u64; 4], last_us: u32 }

#[repr(C)]
pub struct Bursts {
    nfft: u32, bin_hz: u32, line_us: u32, lines: u32, last_t: u32,
    floor: [u16; MAX_BINS], warm: [u32; MAX_BINS], open: [Open; MAX_OPEN], n_open: u32,
    emitters: [Emitter; MAX_EMITTERS], n_emitters: u32,
}

#[repr(C)]
#[derive(Clone, Copy, Default, Debug)]
pub struct LinkTiming {
    pub period_us: u32, pub burst_us: u32, pub bw_khz: u32,
    pub bursts: u16, pub hops: u16,
    /// Indexes into the family and device name tables, -1 when not named.
    pub family: i8, pub device: i8,
    /// 0-100, 100 = indistinguishable from the profile.
    pub score: u8, pub _pad: u8,
}
const _: () = assert!(core::mem::size_of::<LinkTiming>() == 20);

fn rel(a: f32, b: f32) -> f32 { 2.0 * (a - b) / (a + b) }

impl Default for Emitter {
    fn default() -> Self { Emitter { bursts: 0, burst_us: 0, width: 0, starts: [0; MAX_STARTS], n: 0, head: 0, bins: [0; 4], last_us: 0 } }
}

impl Emitter {
    fn push(&mut self, t: u32) {
        self.starts[(self.head as usize + self.n as usize) % MAX_STARTS] = t;
        if (self.n as usize) < MAX_STARTS { self.n += 1 } else { self.head = (self.head + 1) % MAX_STARTS as u16 }
    }
    fn start(&self, i: usize) -> u32 { self.starts[(self.head as usize + i) % MAX_STARTS] }

    /// Largest period whose multiples explain the gaps, refined by least squares.
    fn period(&self, line_us: u32) -> Option<u32> {
        let n = self.n as usize;
        if n < 5 { return None; }
        let mut gaps = [0u32; MAX_STARTS];
        for i in 1..n { gaps[i - 1] = self.start(i).wrapping_sub(self.start(i - 1)); }
        let gaps = &gaps[..n - 1];
        let fits = |t: f32, g: u32| -> Option<f32> {
            let k = (g as f32 / t + 0.5) as u32;
            let tol = 1.5 * line_us as f32 + 0.005 * g as f32;
            (k >= 1 && k <= 32 && (g as f32 - k as f32 * t).abs() <= tol).then_some(k as f32)
        };
        let (mut best_score, mut best_t) = (0usize, 0f32);
        for &g in gaps {
            for k in 1..=16u32 {
                let t = g as f32 / k as f32;
                if t < MIN_PERIOD_US as f32 { break; }
                let score = gaps.iter().filter(|&&h| fits(t, h).is_some()).count();
                // Every divisor of the frame also fits, so keep the largest near-best period.
                if score > best_score + best_score / 10 || (score + score / 10 >= best_score && t > best_t) {
                    if score > best_score { best_score = score; }
                    best_t = t;
                }
            }
        }
        if best_score < 4 || best_score * 4 < gaps.len() * 3 { return None; }
        let (mut num, mut den) = (0f32, 0f32);
        for &g in gaps { if let Some(k) = fits(best_t, g) { num += g as f32 * k; den += k * k; } }
        Some((num / den + 0.5) as u32)
    }
}

impl Bursts {
    pub fn init(&mut self, nfft: u32, bin_hz: u32, line_us: u32) -> bool {
        if nfft == 0 || nfft as usize > MAX_BINS || bin_hz == 0 || line_us == 0 { return false; }
        self.nfft = nfft; self.bin_hz = bin_hz; self.line_us = line_us;
        self.lines = 0; self.last_t = 0; self.n_open = 0; self.n_emitters = 0;
        self.floor = [0; MAX_BINS];
        self.warm = [0; MAX_BINS];
        true
    }

    pub fn line(&mut self, v: &[u8], t_us: u32) {
        let n = (self.nfft as usize).min(v.len());
        if self.lines > 0 && t_us.wrapping_sub(self.last_t) > 2 * self.line_us {
            // A gap in the capture: lengths of open bursts are unknown, so drop them.
            self.n_open = 0;
        }
        self.last_t = t_us;
        self.lines += 1;
        if self.lines <= WARMUP_LINES {
            for (w, &x) in self.warm[..n].iter_mut().zip(v) { *w += u32::from(x); }
            if self.lines == WARMUP_LINES {
                // The mean of the dB of exponential noise power sits 2.9 dB over its 25th percentile.
                for (f, &w) in self.floor[..n].iter_mut().zip(&self.warm[..n]) {
                    *f = ((w * 16 / WARMUP_LINES).saturating_sub(6 * 16)) as u16;
                }
            }
            return;
        }
        let cut = v[..n].iter().copied().max().unwrap_or(0).saturating_sub(LEAK);
        for o in self.open[..self.n_open as usize].iter_mut() { o.seen = false; }
        let mut bin = 0;
        while bin < n {
            if !self.on(v, bin) { self.track(v[bin], bin); bin += 1; continue; }
            if v[bin] < cut { bin += 1; continue; }
            let lo = bin;
            let mut hi = bin;
            let lit = |b: usize| self.on(v, b) && v[b] >= cut;
            // One quiet bin inside a run (an FSK tone gap) does not split it.
            while bin + 1 < n && (lit(bin + 1) || (bin + 2 < n && lit(bin + 2))) { bin += 1; hi = bin; }
            bin += 1;
            self.run(v, lo, hi, t_us);
        }
        let mut i = 0;
        while i < self.n_open as usize {
            if self.open[i].seen { i += 1; continue; }
            let o = self.open[i];
            self.open[i] = self.open[self.n_open as usize - 1];
            self.n_open -= 1;
            self.close(&o);
        }
    }

    fn on(&self, v: &[u8], bin: usize) -> bool { u16::from(v[bin]) * 16 >= self.floor[bin].saturating_add(ON * 16) }

    /// Track the 25th percentile of a quiet bin: up one step, down three.
    fn track(&mut self, x: u8, bin: usize) {
        let x = u16::from(x) * 16;
        let f = &mut self.floor[bin];
        if x > *f { *f += 1 } else if x < *f { *f = f.saturating_sub(3).max(x) }
    }

    fn run(&mut self, v: &[u8], lo: usize, hi: usize, t_us: u32) {
        let (peak_bin, peak) = (lo..=hi).map(|b| (b, v[b])).max_by_key(|&(_, x)| x).unwrap();
        let hit = self.open[..self.n_open as usize].iter()
            .position(|o| lo as u16 <= o.hi + 1 && hi as u16 + 1 >= o.lo);
        let o = match hit {
            Some(i) => &mut self.open[i],
            None => {
                if self.n_open as usize == MAX_OPEN { return; }
                self.n_open += 1;
                let o = &mut self.open[self.n_open as usize - 1];
                *o = Open { start_us: t_us, last_us: t_us, lo: lo as u16, hi: hi as u16, peak: 0, peak_bin: 0, seen: false, prof: [0; MAX_BINS] };
                o
            }
        };
        o.seen = true;
        o.last_us = t_us;
        o.lo = o.lo.min(lo as u16);
        o.hi = o.hi.max(hi as u16);
        if peak > o.peak { o.peak = peak; o.peak_bin = peak_bin as u16; }
        for b in lo..=hi { o.prof[b] = o.prof[b].max(v[b]); }
    }

    fn close(&mut self, o: &Open) {
        let dur = o.last_us.wrapping_sub(o.start_us) + self.line_us;
        if dur < 2 * self.line_us || dur > MAX_BURST_US { return; }
        let edge = o.peak.saturating_sub(EDGE);
        let (mut a, mut b) = (o.peak_bin as usize, o.peak_bin as usize);
        while a > o.lo as usize && o.prof[a - 1] >= edge { a -= 1; }
        while b < o.hi as usize && o.prof[b + 1] >= edge { b += 1; }
        let width = (b - a + 1) as u32;
        let centre = (a + b) / 2;
        let same = |e: &Emitter| {
            rel(dur as f32, e.burst_us as f32).abs() <= 0.25
                && (width.abs_diff(e.width) <= 1 || rel(width as f32, e.width as f32).abs() <= 0.25)
        };
        let k = match self.emitters[..self.n_emitters as usize].iter().position(same) {
            Some(k) => k,
            None if (self.n_emitters as usize) < MAX_EMITTERS => {
                // A slot from before the last init still holds that run's bursts.
                self.emitters[self.n_emitters as usize] = Emitter::default();
                self.n_emitters += 1;
                self.n_emitters as usize - 1
            }
            None => {
                // Replace the emitter with the fewest bursts, the oldest on a tie.
                let k = (0..MAX_EMITTERS).min_by_key(|&k| (self.emitters[k].bursts, self.emitters[k].last_us)).unwrap();
                self.emitters[k] = Emitter::default();
                k
            }
        };
        let e = &mut self.emitters[k];
        // Running means, weighted toward the first bursts so one outlier cannot drag them.
        let n = e.bursts.min(15);
        e.burst_us = (e.burst_us * n + dur) / (n + 1);
        e.width = if e.bursts == 0 { width } else { (e.width * n + width + n / 2) / (n + 1) };
        e.bursts += 1;
        e.last_us = o.start_us;
        e.bins[centre / 64] |= 1 << (centre % 64);
        e.push(o.start_us);
    }

    /// The best periodic emitter seen so far, named against the profiles where they agree.
    pub fn result(&self) -> Option<LinkTiming> {
        let mut best: Option<(LinkTiming, u32)> = None;
        for e in &self.emitters[..self.n_emitters as usize] {
            let Some(period) = e.period(self.line_us) else { continue };
            let mut r = LinkTiming {
                period_us: period, burst_us: e.burst_us, bw_khz: e.width * self.bin_hz / 1000,
                bursts: e.bursts.min(u16::MAX as u32) as u16,
                hops: e.bins.iter().map(|m| m.count_ones()).sum::<u32>() as u16,
                family: -1, device: -1, score: 0, _pad: 0,
            };
            self.name(&mut r);
            let rank = e.bursts + if r.family >= 0 { 1 << 20 } else { 0 };
            if best.map_or(true, |(_, b)| rank > b) { best = Some((r, rank)); }
        }
        best.map(|(r, _)| r)
    }

    /// Name the emitter. A slice that holds only one or two of a hopper's channels sees it every
    /// few hop cycles, so its gaps fit a multiple of the frame; try the divisors of the period too
    /// and keep the one that matches a profile best.
    fn name(&self, r: &mut LinkTiming) {
        let mut best: Option<(u32, (i8, i8, f32))> = None;
        for k in 1..=16 {
            let period = r.period_us / k;
            if period < MIN_PERIOD_US { break; }
            if let Some(m) = self.score(r.bw_khz * 1000, r.burst_us, period) {
                if best.map_or(true, |(_, b)| m.2 < b.2) { best = Some((k, m)); }
            }
        }
        let Some((k, (family, device, z2))) = best else { return };
        r.period_us /= k;
        r.family = family;
        // A divided period can land on another model's second emitter: family only.
        r.device = if k == 1 { device } else { -1 };
        // exp(-z²/2) without libm: 1 - z²/2 + z⁴/8 is within 2 points of it below MATCH_Z2.
        r.score = ((1.0 - z2 / 2.0 + z2 * z2 / 8.0).clamp(0.0, 1.0) * 100.0) as u8;
    }

    /// Family (and device, when only one matches) of the 2.4 GHz profiles within tolerance, or
    /// None when nothing matches or the matches disagree on the family.
    fn score(&self, bw_hz: u32, burst_us: u32, period_us: u32) -> Option<(i8, i8, f32)> {
        let (bw, burst, period) = (bw_hz.max(self.bin_hz) as f32, burst_us as f32, period_us as f32);
        let (bin, line) = (self.bin_hz as f32, self.line_us as f32);
        let sq = |x: f32| x * x;
        let mut by_device = [f32::MAX; DEVICES.len()];
        for p in PROFILES.iter().filter(|p| p.ghz24) {
            let (pb, pl, pp) = (p.bw_hz as f32, p.burst_us as f32, p.period_us as f32);
            let z2 = (sq(rel(bw, pb)) / (0.0144 + sq(bin / pb))
                + sq(rel(burst, pl)) / (0.0225 + sq(line / pl))
                + sq(rel(period, pp)) / (0.0001 + sq(line / pp))) / 3.0;
            let d = p.device as usize;
            by_device[d] = by_device[d].min(z2);
        }
        let mut matched = (0..DEVICES.len()).filter(|&d| by_device[d] < MATCH_Z2);
        let first = matched.next()?;
        let (mut best, family, mut one) = (first, family_of(first), true);
        for d in matched {
            one = false;
            if family_of(d) != family { return None; }
            if by_device[d] < by_device[best] { best = d; }
        }
        Some((family, if one { best as i8 } else { -1 }, by_device[best]))
    }
}

fn family_of(device: usize) -> i8 {
    PROFILES.iter().find(|p| p.device as usize == device).map_or(-1, |p| p.family as i8)
}

#[no_mangle]
pub extern "C" fn scout_bursts_size() -> usize { core::mem::size_of::<Bursts>() }

/// `state` points to at least scout_bursts_size() bytes, 8-byte aligned.
#[no_mangle]
pub unsafe extern "C" fn scout_bursts_init(state: *mut Bursts, nfft: u32, bin_hz: u32, line_us: u32) -> bool {
    state.as_mut().is_some_and(|s| s.init(nfft, bin_hz, line_us))
}

#[no_mangle]
pub unsafe extern "C" fn scout_bursts_line(state: *mut Bursts, line: *const u8, t_us: u32) {
    let Some(s) = state.as_mut() else { return };
    if line.is_null() || s.nfft == 0 { return; }
    s.line(core::slice::from_raw_parts(line, s.nfft as usize), t_us);
}

#[no_mangle]
pub unsafe extern "C" fn scout_bursts_result(state: *const Bursts, out: *mut LinkTiming) -> bool {
    let Some(out) = out.as_mut() else { return false };
    *out = LinkTiming { family: -1, device: -1, ..LinkTiming::default() };
    match state.as_ref().and_then(Bursts::result) { Some(r) => { *out = r; true } None => false }
}

#[no_mangle]
pub extern "C" fn scout_link_family_name(i: i32) -> *const u8 {
    usize::try_from(i).ok().and_then(|i| FAMILIES.get(i)).map_or(b"\0".as_ptr(), |s| s.as_ptr())
}

#[no_mangle]
pub extern "C" fn scout_link_device_name(i: i32) -> *const u8 {
    usize::try_from(i).ok().and_then(|i| DEVICES.get(i)).map_or(b"\0".as_ptr(), |s| s.as_ptr())
}
