# XDJ-RX `rbp` 2.21 — mapa funkcji, adresów i możliwości

Ten dokument opisuje **dokładnie ten** plik `rbp`, który jest w oficjalnym firmware XDJ-RX 2.21:

- `XDJ-RX_v221.zip` → `XDJRX.UPD` → `pioneer/pioneer/rbp`
- SHA-256: `4f62aa71ef8c7246536e87950939cc081b1850b22502a3780851c20c35b18dd7`
- rozmiar: 4 623 728 bajtów
- ARM32 EABI5, soft-float, non-PIE, stripped, ARM mode (bez Thumb)

Wszystkie adresy są **adresami wirtualnymi (VA) w `rbp`**, tak jak je widzi procesor po załadowaniu. Nie są to offsety pliku. Plik ma `.text` pod `0xeda0`, więc offset pliku = VA − 0x8000 dla `.text`.

> **Ważne:** ten plik jest analizą statyczną. Adresy funkcji i klas są sprawdzone; role funkcji są wpisane tylko tam, gdzie potwierdza je dokumentacja tego samego binarium, RTTI albo jednoznaczny string. Puste/„—" oznacza **brak dowodu**, nie zgadywanie.

---

## 1. Co jest w folderze `docs/re/`

| Plik | Zawartość |
|---|---|
| `RBP_2.21_FUNCTIONS.md` | **główny indeks**: 14 796 funkcji, adres, rozmiar, sekcja, dowód, pewność, klasa/slot RTTI, potwierdzona rola, pierwsza instrukcja, wywołania, stringi |
| `RBP_2.21_ALL_FUNCTION_ADDRESSES.md` | zwarta lista wszystkich 14 796 adresów (ta sama numeracja i pewność) |
| `RBP_2.21_FULL_DISASSEMBLY.md` | **pełny disassembly** wszystkich funkcji, instrukcja po instrukcji (ok. 27 MB) |
| `RBP_2.21_CLASSES.md` | 497 klas RTTI, 693 vtable i 3 303 funkcje wirtualne |
| `RBP_2.21_STRINGS.md` | 3 948 stringów ASCII z `.rodata`/`.data` wraz z VA |
| `RBP_2.21_KEY_XREFS.md` | stringi kluczowe (BPM, LOOP, LINK, SCREEN, …) i funkcje, które je adresują |
| `RBP_2.21_VALIDATION.md` | wyniki kontroli: SHA, sekcje, liczby, znane bajty, RTTI, powtarzalność |

`RBP_2.21_FUNCTIONS.md` jest **źródłem prawdy** dla listy funkcji. Pozostałe pliki są z niego wyprowadzone albo go uzupełniają.

---

## 2. Jak powstała analiza (odtwarzalnie)

Wszystko robimy na **własnej, legalnej kopii** firmware; nic z Pioneer nie jest w repo.

```sh
# 1. klucz AES z opublikowanego przez Pioneer źródła GPL 1.50
uv run tools/fetch_key.py            # zapisuje build/aes256.key i .env (git-ignored)

# 2. rozpakowanie firmware
crates/xdj-fw/target/release/xdj fw unpack build/XDJ-RX_v221.zip build/unpacked
sha256sum build/unpacked/pioneer/pioneer/rbp
# 4f62aa71ef8c7246536e87950939cc081b1850b22502a3780851c20c35b18dd7

# 3. funkcje + RTTI (narzędzia z thomas-alrek/xdj-rx-tools)
cd decomp
python3 ../tools/decomp/split.py rbp.orig fstarts_all.txt split_all
python3 ../tools/decomp/rtti.py rbp.orig split_all/functions.txt rtti_all

# 4. raport
uv run --with capstone python3 tools/re/analyze_rbp.py \
  --rbp decomp/rbp.orig --functions decomp/split_all/functions.txt \
  --labels decomp/split_all/labels.txt --vfuncs decomp/rtti_all/vfuncs.txt \
  --classes decomp/rtti_all/classes.txt --out docs/re --artifacts "$CEZ_ARTIFACTS_DIR"
```

Narzędzia RE, które są w `thomas-alrek/xdj-rx-tools` (i których użyliśmy):

- `tools/fetch_key.py` — wyciąga klucz AES z GPL Pioneer (bez niego nie ma `rbp`).
- `tools/decomp/split.py` — dzieli `rbp` na funkcje, etykiety, pool-e literalne; źródło adresów.
- `tools/decomp/rtti.py` — odzyskuje klasy C++ z RTTI, vtable i funkcje wirtualne.
- `tools/decomp/hiddenstarts.py` — znajduje funkcje bez wpisu w `.ARM.exidx` (tylko przez vtable/wskaźnik).
- `tools/decomp/findsig.py`, `match.py`, `graft.py` — dopasowanie skompilowanych funkcji do bajtów.
- `tools/decomp/autoclass.py`, `autodtor.py`, `autoleaf.py`, `autoshape.py`, `autoglobal.py`, `autothunk.py`, `autoinit.py`, `autotemplate.py` — generatory szkieletów C++ z kształtu instrukcji.
- `tools/decomp/elfinfo.py`, `listing.py`, `emu_switch.py`, `peep2pad.py` — ELF, listing, emulacja switchy, dopasowanie rejestrów.
- `tools/xdj-panel/debug/` — `rsp.py`, `mon.py`, `ledprobe.py`, `sweep_*.py` — żywe debugowanie przez gdbstub/RSP w emulatorze.
- dokumentacja: `docs/decomp.md`, `docs/key-codes.md`, `docs/rbp-and-panel-protocol.md`, `docs/subucom-frame-map.md`, `docs/subucom-led-map.md`, `docs/firmware-mods.md`, `docs/emulator-status.md`.

---

## 3. Kontrola poprawności (skrót; pełna w `RBP_2.21_VALIDATION.md`)

- SHA-256 binarium zgadza się z 2.21.
- 14 796 unikalnych adresów, wszystkie wyrównane do 4 B, w sekcjach wykonywalnych, żaden na końcu sekcji.
- `.ARM.exidx`: 5 107 wpisów; RTTI: 3 303 sloty vtable — **wszystkie 3 303 wskazują na pozycję z listy**.
- 11 176 funkcji ma dowód (`verified`/`plt`/`runtime`), 3 620 to `candidate` (brak wpisu exidx/vtable/prologu; mogą to być prawdziwe „leafe" albo fałszywe trafienia — dlatego są oznaczone).
- Sprawdzone ręcznie bajty kluczowych miejsc: `0x664a8` = `0xf3f91720`, `0xb3aac` = `0xe3540031`, `0x4621a4` = 16, `0x2a47c0` = `0xe92d4ff0`, `0x4b238` = `0xe5903000`, `0x1df378` = `0xe352000d`, `0x1df814` = `0xe6ef2072`, `0x54814` = `0xe92d41f0`, `0x50cc4` = `0xe92d41f0`, `0x43b38` = `0xe92d4070`, `0x6ae30` = `0xe92d47f0`, `0x6b274` = `0xe92d4070`, `0x57744` = `0xe92d40f8`, `0x66bb8` = `0xeef67a00`.

Uwaga o `0x284d44`: to **nie jest funkcja** — to słowo/instrukcja bezpośrednio przed potwierdzonym prologiem `Base::setBinaryData` pod `0x284d48`; została wykluczona z listy. `0x283678` („POWER key decoder" z dokumentacji) jest **etykietą wewnątrz funkcji**, a nie początkiem funkcji — dlatego nie ma jej na liście funkcji; jest w mapie miejsc niżej.

---

## 4. Mapa podsystemów (adresy potwierdzone)

### 4.1 Panel, przyciski, enkodery

| Adres | Rola | Źródło |
|---|---|---|
| `0x2a47c0` | `uif::IKeyManager` — **każde zdarzenie panelu** (kod, stan, deck) przechodzi tutaj | rbp-binary-internals + RTTI |
| `0x283678` | dekoder klawisza POWER (kod `0x8001`); **etykieta wewnątrz funkcji, nie start** | rbp-binary-internals |
| `0x283dc4` | dekoder jog wheel (kod `0x4306`) | rbp-binary-internals |
| `0x282800` | dekoder bloku analogowego (EQ/TRIM/FADER/COLOR) | rbp-binary-internals |
| `0x2adee8` | ciągły blok analogowy | rbp-binary-internals |
| `0x21a4ac` | `ui::PanelComController` — konstruktor | rbp-binary-internals |
| `0x26ae7c` | dyspozytor kodów center/mixer | rbp-binary-internals |
| `0x2adfa0` | konstruktor zdarzenia enkodera | rbp-binary-internals |
| `0x283678` | POWER (`0x8001`); LOAD to **`0x420d`** | `docs/key-codes.md` |
| `0x420d` | **LOAD** (browse) — kod klawisza, nie adres kodu | `docs/key-codes.md` |
| `0x020a` | MENU (UTILITY), long-press 1000 ms | `docs/key-codes.md` |
| `0x4205` | RotarySelector (push/turn) | `docs/key-codes.md` |

Pełna tabela kodów: `docs/key-codes.md` w `xdj-rx-tools`. Kody są 16-bitowe; event niesie deck i 4-bitowy index.

### 4.2 Audio, mikser, ścieżki

| Adres | Rola | Źródło |
|---|---|---|
| `0x65350` | `mixerengine::Engine` — konstruktor silnika audio | rbp-binary-internals |
| `0x66688` | sekcja master (posiada GPIO wyjść 117/118) | rbp-binary-internals |
| `0x84e20` | `InputChannel` — kanał wejściowy (ch, deckSrc, lineSrc, graph) | rbp-binary-internals |
| `0x80a74` | router `(src_idx, chan)` | rbp-binary-internals |
| `0x80920` | inicjalizacja grafu audio | rbp-binary-internals |
| `0x85d44` | `setChannelSource` | rbp-binary-internals |
| `0x85a10` | zastosowanie tras per-frame | rbp-binary-internals |
| `0x83fcc` | `setChannelFader` (gain + krzywa) | rbp-binary-internals |
| `0x66bb8` | `setMasterVolume` | rbp-binary-internals |
| `0x836dc` | EQ kanału | rbp-binary-internals |
| `0x83df8` | poziom kanału | rbp-binary-internals |
| `0x66c2c` | crossfader | rbp-binary-internals |
| `0x65028` | bramka On-Air (master > 22, level, EQ, fader, xfader) | rbp-binary-internals |
| `0x75eb0` | `playengine::Player::render` (vtable slot 2) | RTTI + rbp-binary-internals |
| `0x43a2c` | mixdown | rbp-binary-internals |
| `0x506b0` | top-level render | rbp-binary-internals |
| `0x57744` | `DjEngineIF::setDigitalTrim` — wrapper C → `0x63e58` | nasza analiza + log string |
| `0x63e58` | właściwy `setDigitalTrim` | nasza analiza (tail-call z `0x57744`) |
| `0x59a38` | `DjEngineIF::setBoothVolume` | nasza analiza + log string |

W klasach RTTI: `mixerengine::MasterOutChannel` (vtable `0x3790f4`), `mixerengine::InputChannel` (`0x37f358`), `mixerengine::MixerChannel` (`0x37f4f8`), `mixerengine::OutputChannel` (`0x379228`), `mixerengine::HeadphoneChannel` (`0x377c74`). Pełne vtable w `RBP_2.21_CLASSES.md`.

### 4.3 Odtwarzanie, transport, pętle, hot cue

| Adres | Rola | Źródło |
|---|---|---|
| `0x50cc4` | `DjEngineIF::load` — wrapper C → `0x43b38` | nasza analiza + log string |
| `0x43b38` | `PlayEngine::load` → `0x6ae30` | nasza analiza |
| `0x6ae30` | `playengine::Player::load(track)` | nasza analiza |
| `0x6b274` | `playengine::Player::jump(player, samples)` — skok playheada (hot cue) | firmware-mods |
| `0x544f0` | `DjEngineIF::playHotCue` — wrapper hot cue / loop | nasza analiza + log string |
| `0x55d48` | `HC_SLIP_ON` — wejście w slip | device/libxdjmod/xdjmod_ext.h |
| `0x55df8` | `HC_SLIP_HOT` — hot cue w slip | device/libxdjmod/xdjmod_ext.h |
| `0x55ea8` | `HC_EXIT_SLIP` — wyjście ze slip | device/libxdjmod/xdjmod_ext.h |
| `0x54814` | `DjEngineIF::setActiveLoop` → `0x4551c` | nasza analiza + log string |
| `0x4551c` | właściwy `setActiveLoop` (cel tail-call) | nasza analiza |
| `0x548d8` | `DjEngineIF::clearActiveLoop` → `0x45550` | nasza analiza + log string |
| `0x45550` | właściwy `clearActiveLoop` | nasza analiza |
| `0x54994` | `DjEngineIF::setAutoBeatLoop` → `0x45594` | nasza analiza + log string |
| `0x45594` | właściwy `setAutoBeatLoop` | nasza analiza |
| `0x231ce4` | wywołanie `setActiveLoop` z UI | nasza analiza (caller) |
| `0x231cc0` | wywołanie `clearActiveLoop` z UI | nasza analiza (caller) |
| `0x235080` | wywołanie `setAutoBeatLoop` z UI | nasza analiza (caller) |
| `0x17ec92c` | stan decka, +0x5c na deck (`HC_DECK_STATE`) | device/libxdjmod/xdjmod_ext.h |
| `0x1824000` | snapshot pozycji; +160 na deck; `+0x5c` = ms (`POS_DECKS`) | device/libxdjmod/xdjmod_core.h |

Klasy RTTI: `playengine::Player` (`0x37ab68`, vtable slot 0/1/2 → `0x6e508`, `0x6e900`, `0x75eb0`), `playengine::Loop` (`0x37f7ec`), `playengine::LoopQuantize` (`0x37fb10`), `playengine::BpmSync` (`0x374f08`), `playengine::AudiblePause` (`0x37f728`), `playengine::LoopAdjust` (`0x37f83c`).

### 4.4 Analiza BPM / beatgrid

| Adres | Rola | Źródło |
|---|---|---|
| `0x42240`, `0x42250`, `0x423e0`, `0x423f0`, `0x42f7c` | funkcje wirtualne `dsp::BpmWaveDetectManager` | RTTI (`rtti_all`) |
| `0x374af0` | typeinfo `dsp::BpmWaveDetectManager` | RTTI |
| `0x3791b0` | typeinfo `dsp::BpmWaveDataProvider` | RTTI |
| `0x14f698` | funkcja odwołująca się do `DBC_ReAnalysisEnd` | nasza analiza (string ref) |
| `0x3a24f0` | string `DBC_ReAnalysisEnd` | nasza analiza |
| `0x1a6920` | parser ID3 (m.in. `TBPM`) | rbp-binary-internals |
| `0x1a7544` | parser tagów WAV | rbp-binary-internals |
| `0x1df378`, `0x1df814`, `0x1dfa8c`, `0x1e0df8` | formatery/ekrany BPM; stringi `%d bpm` i `%d.%01d bpm` | nasza analiza |
| `0x41c1a8` | string `%d bpm` | nasza analiza |
| `0x41c204` | string `%d.%01d bpm` | nasza analiza |
| `0x1e22ac`, `0x1e2f90` | wywołania formatera `0x1df814` | nasza analiza (callers) |
| `0x1510d4`, `0x151c38`, `0x152ca4`, `0x15a134`, `0x15aac8`, `0x160c28` | wywołania formatera `0x1dfa8c` | nasza analiza (callers) |
| `0x15a134`, `0x15aac8`, `0x1e8ac4` | wywołania formatera `0x1df378` | nasza analiza (callers) |

### 4.5 GUI, ekran, waveform, motywy

| Adres | Rola | Źródło |
|---|---|---|
| `0xb3a68` | `gui_task` — główna pętla GUI | rbp-binary-internals |
| `0x12922c` | rysowanie jednej klatki GUI | rbp-binary-internals |
| `0x12aa24` | inicjalizacja GUI | rbp-binary-internals |
| `0x1caf58` | rysowanie jednej kolumny detail-waveform | rbp-binary-internals |
| `0x1cd0f8` | wejście rysowania detail-waveform | rbp-binary-internals |
| `0x1f8518` | rysowanie overview-waveform | rbp-binary-internals |
| `0x1caf58` | `WAVE_SITE` — patch waveformu | device/libxdjmod/xdjmod_core.h |
| `0x59ec8` | `WAVE_CAVE` — jaskinia kodu waveformu | device/libxdjmod/xdjmod_core.h |
| `0x291ed0` | funkcja odwołująca się do `s_primary->SetColor(...)` (rysowanie DirectFB) | nasza analiza (string ref) |
| `0x292130` | funkcja odwołująca się do `s_primary->FillRectangle(...)` (rysowanie DirectFB) | nasza analiza (string ref) |
| `0x245098` | duża funkcja UI odwołująca się do `ScreenSaverManager` (rola dokładna niepotwierdzona) | nasza analiza (string) |
| `0x2901dc`, `0x290250`, `0x28f820`, `0x20fb1c` | funkcje vtable `ui::ScreenSaverManager` | RTTI |
| `0x20fb14`, `0x2112c4`, `0x2112cc`, `0x211338`, `0x211340` | funkcje `uif::IScreenSaverManager` | RTTI |

Brak stringów/klas `PHASE METER`, `THEME`, `SKIN`, `STEMS`, `ABLETON`, `STAGELINQ`, `OSC`, `LOGO`, `SPLASH` — to nie znaczy „nie da się", ale znaczy, że **nie ma gotowego kodu w `rbp`**.

### 4.6 Sieć / Pro DJ Link

| Adres | Rola | Źródło |
|---|---|---|
| `0x2c65c8` … `0x2c6a2c` | funkcje vtable `network::ProDjLink` | RTTI |
| `0x2c013c` … `0x2c5d48` | funkcje `network::NetworkManager` | RTTI |
| `0x42c3b0` | typeinfo `network::ProDjLink` | RTTI |
| `0x42c11c` | typeinfo `network::NetworkManager` | RTTI |
| `0x4b238` | mapowanie kodów stanu Link → `MASTER_ON_BPM`, `SLAVE_ON_BPM`, `MASTER_OFF_NORMAL`, `SLAVE_OFF_NORMAL` | nasza analiza (string refs) |
| `0x4287b0`, `0x4287d0` | stringi `PIONEER/CONNECT/LINKEVENT_A/B.DAT` | nasza analiza |
| `0x294480` | funkcja odwołująca się do `LINKEVENT_B.DAT` | nasza analiza (string ref) |

Pro DJ Link **jest** w `rbp` natywnie. Ableton Link / StageLinQ / OSC **nie występują** jako stringi/klasy.

### 4.7 Baza danych, klucze, historia, czytniki

| Adres | Rola | Źródło |
|---|---|---|
| `0x462dd8` | tabela 24 nazw tonacji (`KEY_TABLE`) | device/libxdjmod/xdjmod_ext.h |
| `0x139c4c` | `KEY_DB_NAME` — nazwa tonacji z bazy | device/libxdjmod/xdjmod_ext.h |
| `0x105e84` | `KEY_TO_ASCII` | device/libxdjmod/xdjmod_ext.h |
| `0x106e68` | `KEY_INDEX` (1..24) | device/libxdjmod/xdjmod_ext.h |
| `0x1128c8` | `KEY_SORT_BLD` | device/libxdjmod/xdjmod_ext.h |
| `0x1134bc` | `KEY_LIST_BLD` | device/libxdjmod/xdjmod_ext.h |
| `0x3dac8` | fabryka czytników plików | rbp-binary-internals |
| `0x401d8` | klasyfikacja sufiksu | rbp-binary-internals |
| `0x1f1ce4` | klasyfikator folderów w browse | rbp-binary-internals |
| `0x1a7544` | parser tagów WAV | rbp-binary-internals |
| `0x1a6920` | parser ID3 | rbp-binary-internals |
| `0x1a5f7c` | probe okładki | rbp-binary-internals |
| `0x2305d4`, `0x2305dc`, `0x230638`, `0x230640` | `ui::HistoryRegisterer` | RTTI |
| `0x3a0538`, `0x3a0554` | stringi `djdbHistory`, `djdbSongHistory` | nasza analiza |
| `0x428678`, `0x4286d0`, `0x4288b0` | `HISTORY_RBM.DAT`, `PIONEER/CONNECT/HISTORY_RBM.DAT`, `HISTORY_CDJ.DAT` | nasza analiza |

---

## 5. Żądane funkcje — werdykt i adresy

Legenda: **DONE** = już w tym modzie; **EASY/MEDIUM/HARD** = trudność przy znanej wiedzy; **NO** = brak realnego mechanizmu w 2.21.

| # | Funkcja | Werdykt | Konkretne adresy / uwagi |
|---|---|---|---|
| 1 | THEME: ORIGINAL / XDJ-RX3 / CDJ-3000 | **HARD** | Brak stringów/klas `THEME`. Jest DirectFB (`0x291ed0`, `0x292130`), `gui_task` `0xb3a68`, per-frame `0x12922c`, waveform `0x1caf58`/`0x1cd0f8`/`0x1f8518`. Pełny skin = przejęcie renderera; nie da się „przemalować" kilkoma bajtami. |
| 2 | Gate Cue | **MEDIUM / częściowo DONE** | Hot cue: `0x544f0`. Slip: `0x55d48`, `0x55df8`, `0x55ea8`. Obecny mod już robi gate-podobne zachowanie dla E–H. Dla A–D trzeba dołożyć stop/return; brak natywnego „GATE CUE" w stringach. |
| 3 | Instant Doubles | **MEDIUM/HARD** | Łańcuch load: `0x50cc4` → `0x43b38` → `0x6ae30`; skok: `0x6b274`; stan decka: `0x17ec92c`; pozycja: `0x1824000` + `0x5c`. Trzeba skopiować utwór i fazę; ryzyko regresji. |
| 4 | Load Lock | **MEDIUM** | LOAD = kod `0x420d`; dyspozytor `0x2a47c0`; `ui::KeyManager` vtable funkcje `0x2759f8`, `0x275d44`, `0x274250`. Można odrzucić LOAD, gdy deck gra / jest On-Air. |
| 5 | Active Loop | **MEDIUM (dobre API!)** | `0x54814` set → `0x4551c`; `0x548d8` clear → `0x45550`; `0x54994` auto beat loop → `0x45594`. Callery UI: `0x231ce4`, `0x231cc0`, `0x235080`. String `active loop, ` @ `0x39ff0c` (funkcja `0xeff10`). |
| 6 | Dual-decimal BPM + Key-Match | **MEDIUM (BPM) / HARD (Key-Match UI)** | BPM: funkcje `0x1df378`, `0x1df814`, `0x1dfa8c`, `0x1e0df8`; stringi `%d bpm` @ `0x41c1a8`, `%d.%01d bpm` @ `0x41c204`; callery wyżej. Key-match: baza kluczy `0x462dd8`/`0x139c4c`, ale kolorowanie wiersza BROWSE wymaga renderera listy. |
| 7 | CDJ-3000 Stacked Phase Meter | **HARD** | Brak `PHASE`/`PHASE METER`; jedyny „Phaser" to efekt. Brak klasy phase-meter. Trzeba napisać renderer od zera. |
| 8 | Vinyl Start/Brake curve | **HARD/MEDIUM** | `uif::PlayerSkeleton::VinylSpeedHandler` typeinfo `0x41fbc8`; stringi `PLAY_FWD_VINYL_SP_ADJ` @ `0x37b82c`, `PLAY_REV_VINYL_SP_ADJ` @ `0x37b878`; brak `BRAKE`. Można próbować przez handler/transport, ale bez pełnej analizy ryzykowne. |
| 9 | Bar & Phrase Countdown | **DONE** | Nasz `CUE COUNTDOWN` (HUD) + dane cue/beat; w `rbp` jest `uif::PlayerSkeleton::BeatDiffHandler` (`0x41fbf8`) i `playengine` beat/loop. |
| 10 | Club Limiter + subsonic | **DONE** | Nasz DSP w `snd_pcm_writei` (master), bez patchowania `rbp`. |
| 11 | Auto Gain / ReplayGain | **MEDIUM** | `setDigitalTrim` `0x57744` → `0x63e58`; `setMasterVolume` `0x66bb8`; `setChannelFader` `0x83fcc`; `setBoothVolume` `0x59a38`; `GainSmoother` klasy `0x37f460`/`0x37f518`/`0x37f5e8`, funkcje `0x849e8`/`0x84e20`/`0x85e40`. Można zastosować gain per kanał przy loadzie. |
| 12 | Pre-split Stems | **NO** | Brak `STEMS`/`VOCAL`/`DRUMS` stringów i klas. Brak mechanizmu równoległego dekodowania. |
| 13 | Pad Sample Player | **MEDIUM/HARD** | Brak klasy sampler; są tylko `CUE_SAMPLER_FWD/REV` (@ `0x37b8b0`…) i `SAMPLE_LAUNCH` @ `0x42b600` (beat effect). Własny sampler = miksowanie WAV w ścieżce PCM + routing padów. |
| 14 | Key Shift ±12 | **HARD** | Brak `KEY SHIFT`/`KEYLOCK`; jest tylko `BeatEffectPitch` (`0x380e70`) i tempo. Wymaga własnego DSP time-stretch/pitch-shift. |
| 15 | Fast NEON Analysis | **PARTIAL/NO** | Jest `dsp::BpmWaveDetectManager` (`0x374af0`, vfuncs `0x42240`, `0x42250`, `0x423e0`, `0x423f0`, `0x42f7c`), ale podmiana algorytmu wymaga dekompilacji środka; brak gotowych adresów funkcji analizatora w dokumentacji. |
| 16 | Browse filters | **MEDIUM/HARD** | `ui::UsbBrowser` (`0x423fac`), `ui::InfoBrowser` (`0x426b4c`), baza `db::`, key DB `0x1128c8`/`0x1134bc`. Filtrowanie listy wymaga wejścia w builder listy. |
| 17 | Played marker | **MEDIUM** | Natywna historia: `ui::HistoryRegisterer` (`0x2305d4`…), `HISTORY_RBM.DAT` (`0x428678`), `djdbHistory`/`djdbSongHistory`. Znacznik w BROWSE wymaga renderera wiersza; nasz Web Console już loguje historię. |
| 18 | Quick tag list / M3U8 | **PARTIAL / DONE (eksport)** | Nasz Web Console: **Download .M3U8** (ścieżki względem roota USB, tylko sesja). Natywna historia w `rbp` może być źródłem. „Tag while playing" wymaga UI BROWSE. |
| 19 | Pro DJ Link / Ableton / StageLinQ | **MEDIUM (Link) / HARD (Ableton)** | Pro DJ Link jest natywny: `network::ProDjLink` (`0x42c3b0`), `NetworkManager` (`0x42c11c`), mapowanie stanów `0x4b238`. Ableton Link / StageLinQ / OSC — brak. |
| 20 | LAN drive SMB/WebDAV | **NO** | Brak stringów/klas SMB/WebDAV; nie ma klienta w `rbp`. |
| 21 | Screen saver / dimmer | **MEDIUM** | `ui::ScreenSaverManager` typeinfo `0x427d6c`, vtable `0x427c90`, funkcje `0x2901dc`, `0x290250`, `0x28f820`, `0x20fb1c`; `uif::IScreenSaverManager` `0x20fb14`, `0x2112c4`, `0x2112cc`, `0x211338`, `0x211340`; `ui::Player` implementuje `IScreenSaverPermitter`. Można wywołać/hookować menedżer. |
| 22 | Custom boot splash | **MEDIUM (poza rbp)** | Brak `LOGO`/`SPLASH` w `rbp`; to zasób `gui`/`rootfs`/panel, nie aplikacja. Builder już podmienia pliki w archiwum app; trzeba zidentyfikować asset w `gui`/`rootfs`, nie w `rbp`. |

---

## 6. Co dokładnie znaczą kolumny w `RBP_2.21_FUNCTIONS.md`

- **Section** — `.text`, `.plt`, `.init`, `.fini`.
- **Address** — VA początku; **Size** — do następnego startu w tej samej sekcji (nigdy przez granicę sekcji).
- **Confidence** — `verified` (exidx/vtable/dokumentacja/prolog z LR), `plt`, `runtime` (`.init`/`.fini`), `candidate` (brak tych dowodów).
- **Evidence** — `exidx`, `vtable`, `branch`, `literal`, `dataptr`, `doc`, `prologue` (może być kilka).
- **C++ class / slot** — wyłącznie z RTTI; np. `playengine::Player#2`.
- **Known role** — tylko wpisy z sekcji 4/5; puste = brak dowodu.
- **First instruction** — pierwsza instrukcja z Capstone.
- **Calls** — bezpośrednie `bl` do innych funkcji z listy (max 6 + „…").
- **Strings** — stringi osiągane przez `ldr rX, [pc, #…]` (max 3); to nie dowód semantyki, tylko wskazówka.

---

## 7. Zasady bezpiecznego rozwijania (obowiązujące)

1. **Najpierw sprawdź bajty** w 2.21; jeśli się nie zgadzają, funkcja musi się wyłączyć (wzorzec z `xdjmod_core.h`).
2. **Wątek audio**: tylko arytmetyka i lock-free stores; żadnych alokacji, locków, plików.
3. **Nowe funkcje najpierw w emulatorze** (`xdj-rx-tools` ma QEMU i `tools/xdj-panel/debug`), potem deck.
4. **Nie commituj firmware, kluczy ani pełnego disassembly do publicznego repo** — to materiał pochodny. Ten folder jest do użytku właściciela prawnej kopii.
5. **Adresy `candidate`** traktuj jako hipotezę; przed hookiem sprawdź prolog i wywołania.

---

## 8. Szybkie odpowiedzi na pytania z projektu

- **Czy mamy dane pod 2.21?** Tak: pełny `rbp` 2.21 został rozpakowany z oficjalnego firmware i zweryfikowany SHA-256; powstała lista 14 796 funkcji, 497 klas, 693 vtable, 3 303 funkcje wirtualne i pełny disassembly.
- **Czy są narzędzia RE?** Tak: `xdj-rx-tools` ma `fetch_key.py`, `split.py`, `rtti.py`, `hiddenstarts.py`, `findsig.py`, `match.py`, `graft.py`, generatory C++ oraz debugger RSP do emulatora.
- **Czy da się zrobić theme/phase/stems?** Theme i phase meter nie mają gotowego kodu w `rbp` — trzeba pisać renderer. Stems nie mają żadnego mechanizmu w 2.21 (inne SoC/projekty). Active Loop, Load Lock, Auto Gain, Screen Saver i Pro DJ Link mają konkretne, znalezione API.
- **Co jest najbezpieczniejsze jako następne?** Active Loop (`0x54814`/`0x548d8`), Load Lock (`0x420d` + `0x2a47c0`), Auto Gain (`0x57744`) — po weryfikacji w emulatorze.

---

## 9. Pochodzenie i licencja

- Firmware, `rbp`, stringi i disassembly są własnością Pioneer DJ / AlphaTheta. Ten folder zawiera **analizę dla właściciela legalnej kopii**; nie publikuj go jako części repo publicznego.
- Kod moda (`device/libxdjmod`, `builder`, `tools/re`) jest GPL-3.0, zgodnie z `LICENSE`.
- Narzędzia `xdj-rx-tools` mają własną licencję (GPL-2.0-or-later); korzystamy z nich jako narzędzi, nie kopiujemy ich kodu do moda.
