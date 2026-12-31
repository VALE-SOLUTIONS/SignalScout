# Known security holes

Living list of security gaps on `feat/ui-signal-profiles`. Each entry says what is exposed, whether it is
open, and what closes it. Revisit before any release that advertises the security features.

Status key: **OPEN** = not mitigated, **PARTIAL** = reduced but not closed, **BY DESIGN** = accepted on purpose,
**VERIFY** = suspected from review, not yet confirmed on hardware.

## Summary of what the security features do and do not protect

The profile/security settings are **access control at the UI and serial layer**. They do not protect against
someone who can reach the chip's flash directly. Until the hardware items below are done, treat stored profile
data (names, timelines) as readable by anyone with physical access and a USB cable.

## Holes

### 1. Reflash / ROM download mode bypasses all firmware protections - OPEN (deferred to end of development)
Holding BOOT and pressing RESET starts the ROM bootloader before any SignalScout code runs. A flasher can then
read, erase or overwrite flash. The firmware cannot detect this or wipe in response, so "wipe on reflash" is not
achievable in software.

Options, cheapest and most reversible first:
1. **Accept and document** (current state).
2. **Seal sensitive data to authorized hosts**: encrypt timelines/names at logging time to the authorized hosts'
   public keys so a flash dump is unreadable without a host key. Costs: the scouter cannot show timelines on its own
   screen unless a host is connected. No eFuse changes, fully reversible.
3. **Flash encryption + NVS encryption** (eFuse, irreversible): dumps are unreadable off the chip. Does not stop an
   attacker's own firmware from reading data through the chip unless secure boot is also on.
4. **Secure boot v2** (eFuse, irreversible): only firmware signed with the project key runs. Needs a guarded signing
   key and a signed release process.
5. **Restrict or disable ROM download mode and debug interfaces** (eFuse, irreversible): blocks reflashing over USB.
   Breaks the browser flasher and normal recovery; mistakes can brick the board.
Items 3 to 5 are only effective together. Test on a spare board before use. Decision deferred.

### 2. Stored data is plaintext in flash - OPEN
Profile names, timelines, authorized-host entries and settings sit in unencrypted NVS. A flash dump reveals them.
Closed by option 2 or 3 above.

### 3. USB debug / JTAG interface - VERIFY
The ESP32-C5 USB Serial/JTAG peripheral can allow memory access unless disabled by eFuse. Confirm status and
include in the hardening decision.

### 4. Factory WIPE is available to anyone holding the device - BY DESIGN
The on-device WIPE (with confirmation) is intentionally always available. Afterwards the unit is unconfigured and
whoever holds it can authorize themselves. This destroys data but does not leak it.

### 5. No authenticated transport yet - OPEN (in progress)
`scout_authenticated_export_available()` returns false: exports stay blocked and the unauthorized-connection
policies (wipe timelines / names / alarm / wipe everything) cannot trigger, because USB attachment cannot identify a
host. Planned replacement: access codes typed into a generic serial terminal (no custom code on the connected computer), verified on the scouter against salted slow hashes.

### 6. Unauthenticated clock changes - VERIFY
A serial `TIME` command was accepted without authentication and automatic retention deletes old profiles by age.
The branch adds local approval before automatic deletion; confirm on hardware and re-test once real authorization
exists.

### 7. Code creation and shoulder surfing - OPEN until implemented
A new access code is shown on the scouter screen once at creation. Anyone watching the screen at that moment can copy it.
Creating a code is a loosening action: it needs an authorized session with the loosen privilege, or an empty registry.

### 8. SD card export - VERIFY
Exported files on the SD card are plain files. Confirm what they contain after the non-destructive export change and
whether export should require an authorized host or be hidden in Neutral Use.

### 9. Access code crosses USB in clear text - OPEN (accepted trade-off)
With no custom code on the connected computer, the code is typed into a serial terminal, so a USB tap or a compromised
host can capture it. Weak passphrases can also be brute forced offline from a flash dump; hashing only slows that.
Mitigations: scouter-generated high-entropy codes, enforced minimum length, slow salted hash, rate limiting and lockout.

### 10. Offline simulator is not a security boundary - BY DESIGN
Simulated pairing, wipes and policies run in browser storage for demonstration only.

### 11. Wrong-code wipe can be triggered on purpose or by accident - BY DESIGN (planned)
After three consecutive wrong access codes the scouter wipes profiles, timelines and names (credentials are kept so the
wipe cannot be used to take over the unit). Anyone with console access can therefore destroy the data, and a user who
mistypes three times loses it. Mitigations: on-screen and terminal warnings after each wrong attempt, a persisted
counter, a doubling lockout after a wipe, and regular archive exports.
