#!/bin/sh
# Linux/macOS twin of tools/test_rust.cmd: build the Rust core for the host and run the C host tests.
set -eu
cd "$(dirname "$0")/.."
cargo build --manifest-path firmware-src/rust-scout/Cargo.toml --release --locked --offline
out=build-rust-host
mkdir -p "$out"
# The host staticlib still names the unwinding personality although the core aborts on panic.
echo 'void rust_eh_personality(void) {}' > "$out/eh.c"
for t in clock battery occupancy scout navigation spectrum indicator composite digital link_timing drfsr remote_id rid_full fleet_storage jamming sightings hunt video usb_log zero; do
    [ -f "firmware-src/tests/scout/test_$t.c" ] || continue
    extra=""
    [ "$t" = video ] && extra="firmware-src/components/cyd_c5/cyd_font_smooth.c"
    cc -std=c11 -O2 -DSCOUT_RUST_CORE -Ifirmware-src/tests/scout/stubs -Ifirmware-src/components/cyd_c5/include \
        -o "$out/test_$t" "firmware-src/tests/scout/test_$t.c" $extra "$out/eh.c" \
        firmware-src/rust-scout/target/release/libsignal_scout_core.a -lm
    "./$out/test_$t" > /dev/null
    echo "ok $t"
done
