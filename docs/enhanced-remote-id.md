# Enhanced Remote ID

Operator ID (20 bytes plus terminator), Self ID (23 plus terminator), description type,
operator ID type and Basic ID UA type are decoded using the wire layouts in
[OpenDroneID core](https://github.com/opendroneid/opendroneid-core-c/blob/master/libopendroneid/opendroneid.h).
The C/Rust report ABI is 100 bytes, asserted on both sides. Single-message Bluetooth
reports merge into the existing aircraft without erasing fields whose message did not arrive.
An explicit empty operator/self message clears its old value. Nonprintable text is rejected.

Recognized Wi-Fi Beacon, NAN and Bluetooth service envelopes can produce a
**Remote ID heard, not decoded** card. An unsupported version or payload is not
treated as an absence of Remote ID. Truncated envelopes, SSIDs and MAC prefixes
alone do not qualify. Name-only matches remain labelled as such.

On the Remote ID page, **Fleet** opens up to 12 saved operators. Tap an operator
to friend/unfriend it; **Next** pages the list; **Live** returns to reception.
An operator is keyed by its complete ID plus ID type. Multiple aircraft and
radio-address changes retain the same friend status; they remain separate live
aircraft contacts. A missing operator ID never creates a persistent friend.
Holding the Remote ID warning card also saves operators as friends when available;
its old transient Zero behavior remains for aircraft without operator IDs.
Friends remain quiet below the existing contact-imminent threshold.
Holding an empty Remote ID warning card clears saved friend flags as well as transient
Remote ID friends, but keeps the observed fleet list.

The fleet retains only operator ID, latest aircraft ID, UA type and friend flag;
no operator coordinates. It is stored in the existing NVS settings partition as
`fleet_v1`, with version, size, count and string-bound checks on load. Observations
checkpoint at most once per minute; explicit friend changes commit immediately.
A full fleet rejects new operators rather than silently removing friends.
Broadcast operator IDs are unauthenticated and can be copied: friendship is a
user convenience, not proof of identity.

A confirmed DJI control or O4 detection can reach the highest alert priority after
15 seconds with at least 5 seconds of actual Remote ID listening and no fresh
Remote ID envelope received. Scan gaps do not count as listening. Any recent Remote ID
suppresses this heuristic, because this receiver cannot associate a particular link
with an aircraft. The readout says **DJI / NO RID HEARD**; it does not claim proximity,
hostility, regulatory noncompliance or intentional concealment. This uses the strongest
existing vibration pattern and alert priority, while retaining the user's volume,
mute and Stealth choices. The spoken confidence suffix is omitted for this alert.
There is no new recorded "no Remote ID" voice clip.

Validation: the C/Rust host suite covers maximum-length text, explicit clearing,
merge behavior, same-operator/new-aircraft persistence, different operator types,
address changes, capacity, future-version envelopes, truncation and absence timing.
The firmware workflow builds CYD, Waveshare 1.47 (no PSRAM) and Waveshare 1.69.
Live over-the-air decoding, reboot persistence and alert timing require hardware
checks with a known transmitter; synthetic tests alone do not establish those results.
