# Decisions

- **2026-12-15 — first increment is CLUB LIMITER.** It needs no `rbp` patching, runs in the already
  wrapped master ALSA write, can be host-tested and has the lowest regression risk. The theme and the
  analysis engine need reverse engineering we do not have yet.
- **Sample-peak, not true-peak.** The limiter does not oversample. It is documented as a safety net,
  not a mastering limiter, so nobody relies on it to catch inter-sample peaks.
- **Soft knee + 1 ms attack / 150 ms release.** Transparent on normal material, protective on boosts.
- **One-period dry/wet ramp.** Enabling/disabling cannot click; the DSP keeps running while the ramp
  is above zero.
- **25 Hz 2nd-order Butterworth high-pass.** Removes DC and inaudible subsonic energy without touching
  the audible bass; Q = 0.707 (no boost at the corner).
- **Master only.** Booth is a separate PCM (`hw:…,2`) and is left untouched, matching the request.
- **`expected.json` install stays `null`.** The branch is a development build; the install MD5 changes
  with every library change. R1's published MD5 is kept because R1 does not contain the library.
- **No public `rbp` 2.21 symbol map.** The web search found none; future hooks must be derived from the
  user's own firmware and verified byte by byte.
