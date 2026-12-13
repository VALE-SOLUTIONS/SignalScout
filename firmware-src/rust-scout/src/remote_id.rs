// SPDX-License-Identifier: GPL-3.0-or-later
// Wire layouts referenced against github.com/opendroneid/opendroneid-core-c.
const MESSAGE_SIZE: usize = 25;
const ID_SIZE: usize = 20;

// Mirrors SCOUT_RID_* and scout_rid_report_t in scout_remote_id.h.
const POSITION: u8 = 1;
const ALTITUDE: u8 = 2;
const HEIGHT: u8 = 4;
const SPEED: u8 = 8;
const HEADING: u8 = 16;
const PILOT: u8 = 32;
const LOCATION_MSG: u8 = 64;
const SYSTEM_MSG: u8 = 128;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct Report {
    /// Degrees times 10^7.
    lat: i32, lon: i32, pilot_lat: i32, pilot_lon: i32,
    altitude_m: i16, height_m: i16,
    speed_cms: u16, heading: u16,
    fields: u8,
    id: [u8; ID_SIZE + 1],
    /// The pilot position is the takeoff point, not a live fix.
    takeoff: bool,
    /// Operational status: 1 ground, 2 airborne, 3 emergency, 4 Remote ID failure.
    status: u8,
    /// The ID is a CTA-2063 serial, so its prefix names the maker.
    serial: bool,
    meta: u8,
    ua_type: u8,
    operator_type: u8,
    self_type: u8,
    operator_id: [u8; 21],
    self_id: [u8; 24],
    /// Vertical speed in decimetres per second (the wire carries 0.5 m/s steps), barometric altitude,
    /// the operating area's ceiling and floor, and the operator's altitude, all in metres.
    vspeed_dms: i16, baro_m: i16, ceiling_m: i16, floor_m: i16, op_alt_m: i16,
    area_count: u16, area_radius_m: u16,
    /// Accuracy codes straight from the wire (ASTM F3411 tables); 0 is unknown.
    h_acc: u8, v_acc: u8, s_acc: u8,
    /// Classification: region (1 EU), category (1 open, 2 specific, 3 certified), class (EU C0 to C6 as 1 to 7).
    region: u8, category: u8, class: u8,
    /// Which of the groups above arrived: the MORE_* bits.
    more: u8,
    /// Latest complete wire message per Basic ID type, auth page and other message type.
    wire_mask: u64,
    wire: [[u8; 25]; 34],
    french_size: u8,
    french_wire: [u8; 251],
    counter: u8,
    has_counter: u8,
}
impl Default for Report {
    fn default() -> Self {
        // repr(C) integers, byte arrays and bools only; every all-zero representation is valid.
        unsafe { core::mem::zeroed() }
    }
}
const _: () = assert!(core::mem::size_of::<Report>() == 1232);
const MORE_VSPEED: u8 = 1;
const MORE_BARO: u8 = 2;
const MORE_ACC: u8 = 4;
const MORE_AREA: u8 = 8;
const MORE_CLASS: u8 = 16;
const MORE_OPALT: u8 = 32;

// Presence bits distinguish an explicit empty update from a missing message.
const BASIC: u8 = 1;
const OPERATOR: u8 = 2;
const SELF_ID: u8 = 4;
const DECODED: u8 = 8;

fn text<const N: usize>(source: &[u8], target: &mut [u8; N]) -> bool {
    let len = source.iter().position(|&c| c == 0).unwrap_or(source.len());
    if len >= N || !source[..len].iter().all(|c| (b' '..=b'~').contains(c)) { return false; }
    target.fill(0);
    target[..len].copy_from_slice(&source[..len]);
    true
}

fn coordinates(bytes: &[u8]) -> Option<(i32, i32)> {
    let lat = i32::from_le_bytes([bytes[0], bytes[1], bytes[2], bytes[3]]);
    let lon = i32::from_le_bytes([bytes[4], bytes[5], bytes[6], bytes[7]]);
    // 0, 0 is the format's "unknown".
    ((lat, lon) != (0, 0) && (-900_000_000..=900_000_000).contains(&lat) &&
        (-1_800_000_000..=1_800_000_000).contains(&lon)).then_some((lat, lon))
}

/// Half metres above -1000 m; -1000 m itself means unknown.
fn metres(bytes: &[u8]) -> Option<i16> {
    let raw = i32::from(u16::from_le_bytes([bytes[0], bytes[1]]));
    (raw != 0).then_some((raw / 2 - 1000) as i16)
}

fn location(bytes: &[u8], out: &mut Report) {
    out.fields |= LOCATION_MSG;
    out.status = bytes[1] >> 4;
    if let Some((lat, lon)) = coordinates(&bytes[5..13]) {
        (out.lat, out.lon) = (lat, lon);
        out.fields |= POSITION;
    }
    // Satellite altitude, or the barometer's when that is unknown.
    if let Some(altitude) = metres(&bytes[15..17]).or_else(|| metres(&bytes[13..15])) {
        out.altitude_m = altitude;
        out.fields |= ALTITUDE;
    }
    if let Some(height) = metres(&bytes[17..19]) {
        out.height_m = height;
        out.fields |= HEIGHT;
    }
    let fast = bytes[1] & 1 != 0;
    if !(fast && bytes[3] == 255) {
        let speed = u16::from(bytes[3]);
        out.speed_cms = if fast { speed * 75 + 6375 } else { speed * 25 };
        out.fields |= SPEED;
    }
    // 126 (63 m/s) is the format's "unknown".
    if bytes[4] as i8 != 126 {
        out.vspeed_dms = i16::from(bytes[4] as i8) * 5;
        out.more |= MORE_VSPEED;
    }
    if let Some(baro) = metres(&bytes[13..15]) {
        out.baro_m = baro;
        out.more |= MORE_BARO;
    }
    (out.v_acc, out.h_acc, out.s_acc) = (bytes[19] >> 4, bytes[19] & 15, bytes[20] & 15);
    if out.v_acc | out.h_acc | out.s_acc != 0 { out.more |= MORE_ACC; }
    let heading = u16::from(bytes[2]) + if bytes[1] & 2 != 0 { 180 } else { 0 };
    if bytes[2] != 255 && heading <= 360 {
        out.heading = heading % 360;
        out.fields |= HEADING;
    }
}

fn message(bytes: &[u8], out: &mut Report) -> bool {
    if bytes.len() != MESSAGE_SIZE || bytes[0] >> 4 == 15 {
        return false;
    }
    let kind = bytes[0] >> 4;
    let slot = match kind {
        0 => if bytes[1] >> 4 <= 4 { usize::from(bytes[1] >> 4) } else { 0 },
        1 => 5,
        2 => 6 + usize::from(bytes[1] & 15),
        3 => 22, 4 => 23, 5 => 24,
        _ => 25 + usize::from(kind - 6),
    };
    out.wire[slot].copy_from_slice(bytes);
    out.wire_mask |= 1u64 << slot;
    // Preserve future/reserved messages without claiming their fields were decoded.
    if bytes[0] & 15 > 2 || kind > 5 { return true; }
    if bytes[0] >> 4 == 0 {
        if !(1..=4).contains(&(bytes[1] >> 4)) {
            return true; // Preserve an undeclared or reserved identifier as raw data.
        }
        let text = &bytes[2..2 + ID_SIZE];
        let len = text.iter().position(|&c| c == 0).unwrap_or(ID_SIZE);
        if bytes[1] >> 4 <= 2 && len != 0 && text[..len].iter().all(|c| (b' '..=b'~').contains(c)) &&
            (out.id[0] == 0 || bytes[1] >> 4 == 1 && !out.serial) {
            out.id.fill(0);
            out.id[..len].copy_from_slice(&text[..len]);
            out.serial = bytes[1] >> 4 == 1;
        }
        // Binary UUID/session identifiers must not disappear because they are not printable text.
        if out.id[0] == 0 && matches!(bytes[1] >> 4, 3 | 4) {
            const HEX: &[u8;16] = b"0123456789ABCDEF";
            let hash = text.iter().fold(0xcbf29ce484222325u64, |h,b| (h ^ u64::from(*b)).wrapping_mul(0x100000001b3));
            out.id[0] = b'0' + (bytes[1] >> 4); out.id[1] = b':';
            for i in 0..16 {
                out.id[i+2] = HEX[((hash >> ((15-i)*4)) & 15) as usize];
            }
        }
        out.ua_type = bytes[1] & 15;
        out.meta |= BASIC;
    }
    match bytes[0] >> 4 {
        1 => location(bytes, out),
        3 => {
            if !text(&bytes[2..25], &mut out.self_id) { return true; }
            out.self_type = bytes[1];
            out.meta |= SELF_ID;
        }
        5 => {
            if !text(&bytes[2..22], &mut out.operator_id) { return true; }
            out.operator_type = bytes[1];
            out.meta |= OPERATOR;
        }
        4 => {
            out.fields |= SYSTEM_MSG;
            if let Some((lat, lon)) = coordinates(&bytes[2..10]) {
                (out.pilot_lat, out.pilot_lon) = (lat, lon);
                out.takeoff = bytes[1] & 3 == 0;
                out.fields |= PILOT;
            }
            let count = u16::from_le_bytes([bytes[10], bytes[11]]);
            if count > 1 || bytes[12] != 0 {
                (out.area_count, out.area_radius_m) = (count, u16::from(bytes[12]) * 10);
                out.ceiling_m = metres(&bytes[13..15]).unwrap_or(0);
                out.floor_m = metres(&bytes[15..17]).unwrap_or(0);
                out.more |= MORE_AREA;
            }
            (out.region, out.category, out.class) = ((bytes[1] >> 2) & 7, bytes[17] >> 4, bytes[17] & 15);
            if out.region != 0 && out.category | out.class != 0 { out.more |= MORE_CLASS; }
            if let Some(alt) = metres(&bytes[18..20]) {
                out.op_alt_m = alt;
                out.more |= MORE_OPALT;
            }
        }
        _ => {}
    }
    out.meta |= DECODED;
    true
}

fn pack(bytes: &[u8], out: &mut Report) -> bool {
    let [header, size, count, data @ ..] = bytes else { return false };
    if *header >> 4 != 15 || *size as usize != MESSAGE_SIZE ||
        !(1..=9).contains(count) || data.len() != usize::from(*count) * MESSAGE_SIZE {
        return false;
    }
    // One message we cannot read (a future type or version) must not hide the rest of the pack,
    // as long as an ID or a position decoded.
    let (mut bad, mut core) = (false, false);
    for msg in data.chunks_exact(MESSAGE_SIZE) {
        if message(msg, out) { core |= msg[0] >> 4 <= 1 } else { bad = true }
    }
    !bad || core
}

fn beacon(mut elements: &[u8], out: &mut Report) -> bool {
    while let [tag, len, tail @ ..] = elements {
        let Some((value, rest)) = tail.split_at_checked(usize::from(*len)) else { return false };
        if *tag == 221 {
            if let [0xfa, 0x0b, 0xbc, 0x0d, counter, bytes @ ..] = value {
                out.counter = *counter; out.has_counter = 1;
                return pack(bytes, out);
            }
            if let [0x6a, 0x5c, 0x35, 0x01, tlvs @ ..] = value {
                return french(tlvs, out);
            }
        }
        elements = rest;
    }
    false
}

/// Big-endian two's complement, 1 to 4 bytes.
fn signed(bytes: &[u8]) -> i32 {
    let raw = bytes.iter().fold(0u32, |acc, &b| acc << 8 | u32::from(b));
    let shift = 32 - 8 * bytes.len() as u32;
    ((raw << shift) as i32) >> shift
}

/// Degrees times 10^5 to times 10^7; 0, 0 is "no fix".
fn french_point(lat: Option<i32>, lon: Option<i32>) -> Option<(i32, i32)> {
    let (lat, lon) = (lat?, lon?);
    ((lat, lon) != (0, 0) && (-9_000_000..=9_000_000).contains(&lat) &&
        (-18_000_000..=18_000_000).contains(&lon)).then(|| (lat * 100, lon * 100))
}

/// The French "signalement électronique" beacon (arrêté of 27 December 2019, drones of 800 g and up):
/// vendor IE 6A:5C:35 type 1, then type-length-value fields. Layout from github.com/khancyr/droneID_FR
/// (GPL-3.0), cross-checked against RFSentinel's decoder (GPL-3.0, github.com/CIS-C0/RFSentinel).
fn french(mut tlvs: &[u8], out: &mut Report) -> bool {
    if tlvs.len() > out.french_wire.len() { return false; }
    out.french_size = tlvs.len() as u8;
    out.french_wire[..tlvs.len()].copy_from_slice(tlvs);
    let (mut fr_id, mut serial): (&[u8], &[u8]) = (&[], &[]);
    let (mut lat, mut lon, mut home_lat, mut home_lon) = (None, None, None, None);
    while let [kind, len, tail @ ..] = tlvs {
        let Some((v, rest)) = tail.split_at_checked(usize::from(*len)) else { return false };
        match (*kind, v.len()) {
            (2, _) => fr_id = v,
            (3, _) => serial = v,
            (4, 4) => lat = Some(signed(v)),
            (5, 4) => lon = Some(signed(v)),
            (6, 2) => { out.altitude_m = signed(v) as i16; out.fields |= ALTITUDE; }
            (7, 2) => { out.height_m = signed(v) as i16; out.fields |= HEIGHT; }
            (8, 4) => home_lat = Some(signed(v)),
            (9, 4) => home_lon = Some(signed(v)),
            (10, 1) => { out.speed_cms = u16::from(v[0]) * 100; out.fields |= SPEED; }
            (11, 2) if (0..360).contains(&signed(v)) => { out.heading = signed(v) as u16; out.fields |= HEADING; }
            _ => {}
        }
        tlvs = rest;
    }
    if let Some((a, b)) = french_point(lat, lon) {
        (out.lat, out.lon) = (a, b);
        out.fields |= POSITION;
    }
    if let Some((a, b)) = french_point(home_lat, home_lon) {
        (out.pilot_lat, out.pilot_lon, out.takeoff) = (a, b, true);
        out.fields |= PILOT | SYSTEM_MSG;
    }
    out.fields |= LOCATION_MSG;
    let trim = |t: &[u8]| -> usize { t.iter().position(|&c| c == 0).unwrap_or(t.len()) };
    let printable = |t: &[u8]| !t.is_empty() && t.iter().all(|c| (b' '..=b'~').contains(c));
    let serial = &serial[..trim(serial)];
    let fr_id = &fr_id[..trim(fr_id)];
    if printable(serial) && serial.len() <= ID_SIZE {
        // A CTA-2063 serial fits and names the maker.
        out.id[..serial.len()].copy_from_slice(serial);
        out.serial = true;
    } else if printable(fr_id) {
        // 30 characters: maker (3), model (3), serial padded with leading zeros (24). Drop the padding,
        // and keep the tail of a serial that still does not fit, since the tail is what differs.
        let (head, number) = fr_id.split_at(fr_id.len().min(6));
        let number = &number[number.iter().position(|&c| c != b'0').unwrap_or(number.len())..];
        let number = &number[number.len().saturating_sub(ID_SIZE - head.len())..];
        out.id[..head.len()].copy_from_slice(head);
        out.id[head.len()..head.len() + number.len()].copy_from_slice(number);
    }
    if out.id[0] != 0 { out.meta |= BASIC; }
    out.meta |= DECODED;
    out.id[0] != 0 || out.fields & POSITION != 0
}

fn nan(mut attributes: &[u8], out: &mut Report) -> bool {
    while let [tag, lo, hi, tail @ ..] = attributes {
        let len = u16::from_le_bytes([*lo, *hi]);
        let Some((value, rest)) = tail.split_at_checked(usize::from(len)) else { return false };
        if *tag == 3 {
            if let [0x88, 0x69, 0x19, 0x9d, 0x92, 0x09, _, _, 0x10, info_len, counter, bytes @ ..] = value {
                out.counter = *counter; out.has_counter = 1;
                return usize::from(*info_len) == 1 + bytes.len() && pack(bytes, out);
            }
        }
        attributes = rest;
    }
    false
}

/// Recognize the transport envelope independently of our supported RID decoder.
/// A name, MAC prefix, or incomplete information element is never sufficient.
#[no_mangle]
pub unsafe extern "C" fn rust_scout_rid_wifi_heard(frame: *const u8, len: usize) -> u8 {
    if frame.is_null() || !(36..=2304).contains(&len) { return 0; }
    let f = core::slice::from_raw_parts(frame, len);
    if f[1] & 0xc7 != 0 || f[22] & 15 != 0 { return 0; }
    if f[0] == 0x80 {
        let mut elements = &f[36..];
        while let [tag, len, tail @ ..] = elements {
            let Some((value, rest)) = tail.split_at_checked(usize::from(*len)) else { return 0; };
            if *tag == 221 && matches!(value, [0xfa,0x0b,0xbc,0x0d,_,_,..] | [0x6a,0x5c,0x35,0x01,_,_,..]) { return 1; }
            elements = rest;
        }
    } else if f[0] == 0xd0 && f[24..].starts_with(&[4,9,0x50,0x6f,0x9a,0x13]) {
        let mut attributes = &f[30..];
        while let [tag, lo, hi, tail @ ..] = attributes {
            let Some((value, rest)) = tail.split_at_checked(usize::from(u16::from_le_bytes([*lo,*hi]))) else { return 0; };
            if *tag == 3 {
                if let [0x88,0x69,0x19,0x9d,0x92,0x09,_,_,0x10,info_len,_,payload @ ..] = value {
                    if !payload.is_empty() && usize::from(*info_len) == 1 + payload.len() { return 2; }
                }
            }
            attributes = rest;
        }
    }
    0
}

#[no_mangle]
pub unsafe extern "C" fn rust_scout_rid_ble_heard(data: *const u8, len: usize) -> bool {
    if data.is_null() || !(1..=1650).contains(&len) { return false; }
    let mut fields = core::slice::from_raw_parts(data, len);
    while let [len, tail @ ..] = fields {
        let Some((field, rest)) = tail.split_at_checked(usize::from(*len)) else { return false; };
        if field.is_empty() { break; }
        if matches!(field, [0x16,0xfa,0xff,0x0d,_,_,..]) { return true; }
        fields = rest;
    }
    false
}

#[no_mangle]
pub unsafe extern "C" fn rust_scout_rid_wifi(frame: *const u8, len: usize, out: *mut Report) -> u8 {
    if frame.is_null() || out.is_null() || !(24..=2304).contains(&len) {
        return 0;
    }
    let frame = core::slice::from_raw_parts(frame, len);
    *out = Report::default();
    let report = &mut *out;
    if frame[1] & 0xc7 != 0 || frame[22] & 15 != 0 {
        return 0;
    }
    let transport = match (frame[0], &frame[24..]) {
        (0x80, [_, _, _, _, _, _, _, _, _, _, _, _, elements @ ..]) if beacon(elements, report) => 1,
        (0xd0, [0x04, 0x09, 0x50, 0x6f, 0x9a, 0x13, attributes @ ..]) if nan(attributes, report) => 2,
        _ => return 0,
    };
    transport
}

#[no_mangle]
pub unsafe extern "C" fn rust_scout_rid_ble(data: *const u8, len: usize, out: *mut Report) -> bool {
    if data.is_null() || out.is_null() || !(1..=1650).contains(&len) {
        return false;
    }
    let mut fields = core::slice::from_raw_parts(data, len);
    while let [len, tail @ ..] = fields {
        let Some((field, rest)) = tail.split_at_checked(usize::from(*len)) else { return false };
        if field.is_empty() { break; }
        if let [0x16, 0xfa, 0xff, 0x0d, counter, payload @ ..] = field {
            *out = Report::default();
            let report = &mut *out;
            report.counter = *counter; report.has_counter = 1;
            let valid = match payload.first() {
                Some(header) if header >> 4 == 15 => pack(payload, report),
                _ => message(payload, report),
            };
            if valid {
                return true;
            }
        }
        fields = rest;
    }
    false
}

// Serial prefixes and product names from Fieldwatch (MIT), see licenses/Fieldwatch-LICENSE.txt.
const MAKERS: [(&[u8], &[u8]); 8] = [
    (b"1581F", b"DJI\0"), (b"1748C", b"Autel\0"), (b"1668B", b"Skydio\0"), (b"1817", b"Freefly\0"),
    (b"1914", b"BRINC\0"), (b"1839", b"Teal\0"), (b"1701A", b"Percepto\0"), (b"1587A", b"AgEagle\0"),
];

/// Wi-Fi and Bluetooth names that start like this, and the card title for each.
const NAMES: [(&[u8], &[u8]); 25] = [
    (b"DJI", b"Possible DJI\0"), (b"TELLO", b"Possible Tello\0"), (b"RMTT", b"Possible Tello\0"),
    // A19: older DJI and FIMI hotspot names. "Spark-" with the dash, so a "Sparkle" home network stays out.
    (b"Mavic", b"Possible DJI\0"), (b"Phantom", b"Possible DJI\0"), (b"Spark-", b"Possible DJI\0"),
    (b"FIMI", b"Possible FIMI\0"),
    (b"ANAFI", b"Possible Parrot\0"), (b"Bebop", b"Possible Parrot\0"), (b"Skycontroller", b"Possible Parrot\0"),
    (b"Skydio", b"Possible Skydio\0"), (b"Autel", b"Possible Autel\0"), (b"Potensic", b"Possible Potensic\0"),
    (b"HolyStone", b"Possible Holy Stone\0"), (b"Holy Stone", b"Possible Holy Stone\0"),
    (b"Hubsan", b"Possible Hubsan\0"), (b"Yuneec", b"Possible Yuneec\0"), (b"SwellPro", b"Possible SwellPro\0"),
    (b"HOVERAir", b"Possible HOVERAir\0"), (b"HoverX1", b"Possible HOVERAir\0"),
    (b"WIFI_UFO", b"Possible toy drone\0"), (b"FLY-UFO-", b"Possible toy drone\0"),
    (b"Contixo-F22-", b"Possible Contixo\0"),
    (b"ExpressLRS", b"ExpressLRS setup\0"), (b"TBS_XF_AP_", b"TBS Crossfire\0"),
];

/// IEEE address blocks registered to drone and drone-electronics makers, as hex digits: 6 for a
/// large block, 7 or 9 for the medium and small ones. List from RFSentinel (GPL-3.0) plus DJI Baiwang
/// C8A162, Zero Zero (HOVERAir) and XAG; every
/// registrant re-checked against the IEEE registry as Wireshark's manuf-data.c carries it (2026-12).
/// DJI Osmo and DJI Ronin blocks are left out: those are handheld cameras and gimbals.
const PREFIXES: [(&[u8], &[u8]); 42] = [
    (b"60601F", b"Possible DJI MAC\0"), (b"34D262", b"Possible DJI MAC\0"),
    (b"481CB9", b"Possible DJI MAC\0"), (b"E47A2C", b"Possible DJI MAC\0"),
    (b"58B858", b"Possible DJI MAC\0"), (b"04A85A", b"Possible DJI MAC\0"),
    (b"8C5823", b"Possible DJI MAC\0"), (b"0C9AE6", b"Possible DJI MAC\0"),
    (b"882985", b"Possible DJI MAC\0"), (b"4C43F6", b"Possible DJI MAC\0"),
    (b"9C5A8A", b"Possible DJI MAC\0"), (b"EC72F7", b"Possible DJI MAC\0"),
    (b"3491F0", b"Possible DJI MAC\0"), (b"C8A162", b"Possible DJI MAC\0"),
    (b"00121C", b"Possible Parrot MAC\0"), (b"00267E", b"Possible Parrot MAC\0"),
    (b"9003B7", b"Possible Parrot MAC\0"), (b"903AE6", b"Possible Parrot MAC\0"),
    (b"A0143D", b"Possible Parrot MAC\0"),
    (b"381D14", b"Possible Skydio MAC\0"), (b"EC5BCDE", b"Possible Autel MAC\0"),
    (b"E0B6F58", b"Possible Yuneec MAC\0"), (b"EC715E", b"Possible Freefly MAC\0"),
    (b"B030C8", b"Possible Teal MAC\0"), (b"001AF9", b"Possible AeroVironment MAC\0"),
    (b"8C1F64B07", b"Possible AeroVironment MAC\0"), (b"34B5F32", b"Possible Inspired Flight MAC\0"),
    (b"AC86D17", b"Possible Quantum Sys MAC\0"), (b"8C1F640F1", b"Possible ideaForge MAC\0"),
    (b"8C1F64A2D", b"Possible ACSL MAC\0"), (b"74B80F", b"Possible Zipline MAC\0"),
    (b"24A10D7", b"Possible Cyon MAC\0"), (b"B44D43A", b"Possible UAV Navigation MAC\0"),
    (b"14DD48", b"Possible Shield AI MAC\0"), (b"E8B470C", b"Possible Anduril MAC\0"),
    (b"98AAFC7", b"Possible Hubsan MAC\0"), (b"6CDFFBE", b"Possible FIMI MAC\0"),
    (b"848319", b"Possible HOVERAir MAC\0"), (b"C863144", b"Possible HOVERAir MAC\0"),
    (b"A45129", b"Possible XAG MAC\0"),
    // uAvionix builds add-on Remote ID and ADS-B modules.
    (b"04714B1", b"Possible uAvionix module\0"), (b"546F71", b"Possible uAvionix module\0"),
];

fn prefix_title(mac: &[u8]) -> Option<&'static [u8]> {
    // A locally administered (randomized) address says nothing about its maker.
    if mac.len() < 5 || mac[0] & 2 != 0 { return None; }
    let hex = |n: u8| b"0123456789ABCDEF"[usize::from(n & 15)];
    let mut digits = [0u8; 9];
    for (i, d) in digits.iter_mut().enumerate() { *d = hex(mac[i / 2] >> if i % 2 == 0 { 4 } else { 0 }); }
    PREFIXES.iter().find(|(prefix, _)| digits.starts_with(prefix)).map(|(_, title)| *title)
}

/// DJI and other makers share blocks with handheld cameras, gimbals, microphones and power stations.
fn not_aircraft(name: &[u8]) -> bool {
    [b"osmo" as &[u8], b"mic", b"power", b"ronin", b"pocket"].iter()
        .any(|word| name.windows(word.len()).any(|part| part.eq_ignore_ascii_case(word)))
}

fn starts(text: &[u8], prefix: &[u8]) -> bool {
    text.get(..prefix.len()).is_some_and(|head| head.eq_ignore_ascii_case(prefix))
}

fn name_title(name: &[u8]) -> Option<&'static [u8]> {
    let (prefix, title) = NAMES.iter().find(|(prefix, _)| starts(name, prefix))?;
    if *prefix == b"DJI" {
        // DJI also makes microphones, cameras and power stations.
        if name.get(3).is_some_and(u8::is_ascii_alphabetic) || not_aircraft(name) {
            return None;
        }
    }
    Some(title)
}

fn keep_name(name: &[u8], out: &mut Report) {
    *out = Report::default();
    for (to, &from) in out.id[..ID_SIZE].iter_mut().zip(name) {
        *to = if (b' '..=b'~').contains(&from) { from } else { b'?' };
    }
}

/// The maker behind a serial number as a C string, or null.
#[no_mangle]
pub unsafe extern "C" fn rust_scout_rid_maker(report: *const Report) -> *const u8 {
    match report.as_ref() {
        Some(report) if report.serial => MAKERS.iter().find(|(prefix, _)| starts(&report.id, prefix))
            .map_or(core::ptr::null(), |(_, maker)| maker.as_ptr()),
        _ => core::ptr::null(),
    }
}

/// A beacon or probe response from a known drone family: its title as a C string, or null.
/// The network name goes to the report's ID.
#[no_mangle]
pub unsafe extern "C" fn rust_scout_name_wifi(frame: *const u8, len: usize, out: *mut Report) -> *const u8 {
    if frame.is_null() || out.is_null() || !(36..=2304).contains(&len) { return core::ptr::null(); }
    let frame = core::slice::from_raw_parts(frame, len);
    if !matches!(frame[0], 0x80 | 0x50) || frame[1] & 0xc7 != 0 || frame[22] & 15 != 0 { return core::ptr::null(); }
    let (mut name, mut title): (&[u8], Option<&[u8]>) = (&[], None);
    let mut elements = &frame[36..];
    while let [tag, len, tail @ ..] = elements {
        let Some((value, rest)) = tail.split_at_checked(usize::from(*len)) else { break };
        match (*tag, value) {
            // A hidden network sends an empty name or zeros.
            (0, [first, ..]) if *first != 0 => {
                name = value;
                title = title.or_else(|| name_title(value));
            }
            // DJI's own DroneID beacon, from before Remote ID.
            (221, [0x26, 0x37, 0x12, ..]) => title = Some(b"DJI DroneID beacon\0"),
            _ => {}
        }
        elements = rest;
    }
    // Last resort: the transmitter's address block.
    let Some(title) = title.or_else(|| if not_aircraft(name) { None } else { prefix_title(&frame[10..16]) })
        else { return core::ptr::null() };
    keep_name(if name.is_empty() { b"Hidden network" } else { name }, &mut *out);
    title.as_ptr()
}

/// The same for a Bluetooth advertisement's short or complete name.
#[no_mangle]
pub unsafe extern "C" fn rust_scout_name_ble(data: *const u8, len: usize, out: *mut Report) -> *const u8 {
    if data.is_null() || out.is_null() || !(1..=1650).contains(&len) { return core::ptr::null(); }
    let mut fields = core::slice::from_raw_parts(data, len);
    while let [len, tail @ ..] = fields {
        let Some((field, rest)) = tail.split_at_checked(usize::from(*len)) else { break };
        if let [8 | 9, name @ ..] = field {
            if let Some(title) = name_title(name) {
                keep_name(name, &mut *out);
                return title.as_ptr();
            }
        }
        if field.is_empty() { break; }
        fields = rest;
    }
    core::ptr::null()
}
