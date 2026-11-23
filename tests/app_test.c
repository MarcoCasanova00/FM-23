/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 M-Vave-OP1 contributors
 * Copyright (C) 2026 MarcoCasanova00 */
/* Host test of the FM-23 app (firmware/app/) on the host platform (tests/host_platform.h):
 * every page drawn and the layout lint clean, lazy redraw, the LEDs, the stored settings and the
 * active pattern (SAVE, power-on, another app's data, out-of-range values), the transport
 * (play/stop), and the sound (bass key pitch, lead pitch, drums, note-off, a lost MIDI stream,
 * app_audio_stop, no clicks). Screens in build/shots/. A template: change these checks with the
 * app and prove each new one can fail (break the code once, watch it go red).
 *   cc -O1 -Ibuild/gen -Ifirmware/src -Ifirmware/app -Itests -o build/host/app_test tests/app_test.c -lm
 *   build/host/app_test */
#define APP_NO_SPLASH 1   /* skip the boot splash in host tests */
#include "host_platform.h"
#include <math.h>

#define SECS 1u
static int32_t buf[2u * FS * SECS];
static int32_t cbuf[2u * FS * 2u];   /* a two-second buffer for the song-chain test */

static int failed;
static void check(const char *what, int ok)
{
    printf("%-60s %s\n", what, ok ? "ok" : "FAIL");
    failed += !ok;
}

static uint32_t ink_rows(uint32_t y0, uint32_t y1)   /* rows in y0..y1 with anything but the background */
{
    uint32_t x, y, n = 0;
    for (y = y0; y < y1; y++)
        for (x = 0; x < 240u; x++)
            if (host_fb[y * 240u + x] != T_BG) {
                n++;
                break;
            }
    return n;
}

static void clean_input(void)
{
    uint32_t i;
    fm1_in.notes = fm1_in.buttons = 0;
    for (i = 0; i < 7u; i++)
        fm1_in.enc_steps[i] = 0;
}

static void press_label(uint32_t label, int down)
{
    host_press(label, down);
}

static void tap_label(uint32_t label)
{
    press_label(label, 1);
    host_frame();
    press_label(label, 0);
    host_frame();
}

static void go_page(uint32_t pg)
{
    static const uint32_t B_PAGE[9] = {B_HOME, B_SEQ, B_ARP, B_EDIT, B_FX, B_GLO, B_SCL,
                                       B_ENV, B_LFO};
    tap_label(B_PAGE[pg]);
}

/* ---------------------------------------------------------------- screen --- */
static void screen(void)
{
    uint32_t pg;
    clean_input();
    host_boot();
    host_frame();
    check("boot: the name drawn (large font)", ink_rows(4, 40) > 5u);
    {
        const char *c = APP_NAME;
        int all = 1;
        for (; *c; c++)
            all &= glyph_at(&AF_L, (uint8_t)*c) >= 0;
        check("boot: every character of APP_NAME is in the large font", all);
    }
    host_png("build/shots/home.png");

    /* widest values, then every page: nothing clipped, a PNG each (transport buttons left out so
     * holding every button does not toggle PLAY/REC while navigating) */
    fm1_in.notes = (1u << 27) - 1u;
    fm1_in.buttons = ((1u << 14) - 1u) & ~panel_mask(B_PLAY) & ~panel_mask(B_REC);
    cfg.bpm = 200;
    cfg.scale = NSCALES - 1u;
    cfg.pat = NPAT - 1u;
    cfg.swing = 100;
    cfg.master = 127;
    cfg.bass_cut = cfg.bass_reso = cfg.bass_drive = cfg.bass_accent = 127;
    cfg.lead_detune = 100;
    cfg.lead_lfo = cfg.lead_cut = cfg.lead_level = 127;
    cfg.kick_decay = cfg.drum_level = cfg.drum_hat = cfg.drum_perc = 127;
    cfg.fx_delay = cfg.fx_reverb = cfg.fx_drive = 127;
    cfg.arp_style = 7;
    cfg.arp_rate = 127;
    cfg.arp_oct = 4;
    cfg.arp_rhythm = 23;
    cfg.arp_on = 1;
    cfg.song_on = 1;
    cfg.midi_clk = 1;
    cfg.bass_oct = cfg.lead_oct = 4;
    lane = 5;
    sel = 3;
    ui_dirty = 1;
    for (pg = 0; pg < 9u; pg++) {
        go_page(pg);
        check("layout: nothing cut or outside its canvas", host_clipped == 0u);
        if (host_clipped)
            printf("  PAGE %u: (%u, the last: %s)\n", pg, host_clipped, host_clip_what);
    }
    host_png("build/shots/seq.png");
    fm1_in.notes = fm1_in.buttons = 0;
    clean_input();
    host_frame();                                       /* the cleaned state draws once... */
    host_frame();
    check("lazy: nothing changed, nothing sent to the panel", host_blits == 0u);
    memset(host_fb, 0, sizeof host_fb);                 /* the platform drew over the screen */
    app_redraw = 1;
    host_frame();
    check("app_redraw: the whole screen drawn again", ink_rows(4, 40) > 5u && !app_redraw);

    /* a drum pad key lights its LED and the pad fills with the accent */
    go_page(PG_HOME);
    fm1_in.notes = 1u;                                  /* key 0 = KICK pad */
    host_frame();
    check("a pad held: its LED lit (id 14), its pad accent", host_led[14] && host_fb[96u * 240u + 30u] == T_ACCENT);
    check("a pad held: its button LEDs dark", !host_led[panel.btn[B_PLAY]]);
    host_png("build/shots/home-held.png");
    fm1_in.notes = 0;
    host_frame();
    check("pad released: the LED dark", !host_led[14]);
}

/* -------------------------------------------------------------- GEN --- */
static void gen_test(void)
{
    clean_input();
    host_nor_erase();
    cfg.root = 2;
    cfg.scale = 0;
    cfg.style = 0;
    gen_pattern();                          /* the mental cell */
    seq_request_pattern_copy();
    check("GEN: kick 4/4 generated", (ed_pat.drum[0][0] & 1u) && (ed_pat.drum[0][8] & 1u));
    check("GEN: snare on 2 & 4", (ed_pat.drum[1][4] & 1u) && (ed_pat.drum[1][12] & 1u));
    check("GEN: bass cell b2 + root resolution", ed_pat.bass[0] == 1 && ed_pat.bass[3] == 2 &&
          ed_pat.bass[15] == 1);
    host_render(cbuf, CTL);
    check("GEN: the ISR copy follows", (pat_cur.drum[0][0] & 1u) == 1u);
    cfg.style = 2;
    gen_pattern();                          /* hardtekk */
    check("GEN: hardtekk adds a pickup kick", (ed_pat.drum[0][14] & 1u) == 1u);

    cfg.style = 0;
    gen_song();                             /* the A/A'/B/B' song chain */
    check("GEN: song mode builds the 8-cell chain", song_len == SONG_NPAT && cfg.song_on == 1 &&
          (ed_pat.drum[0][0] & 1u) && ed_pat.bass[15] == 1);
    seq_request_pattern_copy();
    tap_label(B_PLAY);
    host_render(cbuf, 70000);               /* > a bar per cell at 165 BPM */
    check("GEN: the chain advances", seq_chain_idx() >= 1u);
    tap_label(B_PLAY);
    host_render(cbuf, 256);

    /* the TD-3-complementary lanes: SLIDE placement, GATE defaults, cross-pattern legato */
    cfg.style = 0;
    gen_pattern();
    check("GEN: bass slide flags placed", ed_pat.slide[4][3] == 1 && ed_pat.slide[4][11] == 1);
    check("GEN: gates default to one step", ed_pat.gate[5][2] == 1 && ed_pat.gate[4][7] == 1);
    gen_song();
    check("song: cross-pattern legato armed", pat_bank[1].slide[4][0] == 1);

    /* SEED: deterministic variety inside the grammar, foundation intact */
    {
        pattern_t canon = ed_pat;
        cfg.seed = 1234;
        gen_pattern();
        check("GEN: a seed changes the cell", memcmp(&canon, &ed_pat, sizeof ed_pat) != 0);
        check("GEN: seed keeps the genre foundation", (ed_pat.drum[0][0] & 1u) &&
              ed_pat.bass[0] == 1 && ed_pat.bass[15] == 1 && ed_pat.bass[3] <= 5 &&
              ed_pat.lead[2] <= 6);
        cfg.seed = 0;
        gen_pattern();
    }

    /* per-pattern sound memory: GEN cells carry the engine sound; applying a cell
     * sets the live engines */
    cfg.seed = 0;
    gen_song();
    check("SONG: cells carry the engine sound",
          pat_bank[0].snd_bass == 4 && pat_bank[0].snd_lead == 7 &&
          pat_bank[1].snd_bass == 3 && pat_bank[2].snd_kit == 3);
    {
        uint8_t sb = cfg.bass_algo;
        pat_apply_snd(&pat_bank[2]);
        check("SOUND: applying a cell sets the live engine",
              cfg.bass_algo == pat_bank[2].snd_bass && cfg.kit == pat_bank[2].snd_kit);
        cfg.bass_algo = sb;
    }

    /* GEN trigger UX: a pad press on the GEN page generates and flashes */
    {
        clean_input();
        go_page(PG_GEN);
        cfg.seed = 777;
        cfg.song_on = 0;
        ui_gen_hook(1);                 /* a knob rotation regenerates */
        check("GEN: knob turn arms the GENERATED flash", gen_pulse > 0);
        gen_pulse = 0;
        fm1_in.notes = 1u << 3;         /* tap a pad: the explicit trigger */
        host_frame();
        fm1_in.notes = 0;
        host_frame();
        check("GEN: pad press triggers generation + flash", gen_done == 1 && gen_pulse > 0);
        cfg.seed = 0;
    }
}

/* ---------------------------------------------------------------- flash --- */
static void power_cycle(void)                           /* the app's RAM gone, the flash kept */
{
    clean_input();
    memset(&cfg, 0, sizeof cfg);
    memset(&ed_pat, 0, sizeof ed_pat);
    host_boot();
    host_frame();
    go_page(PG_HOME);                                   /* the UI state is not reset at boot */
}

static void persistence(void)
{
    cfg_t wild;
    host_nor_erase();
    clean_input();
    host_boot();
    host_frame();
    go_page(PG_HOME);
    check("boot: the default settings", cfg.bpm == 165 && cfg.root == 2 && cfg.scale == 0);

    host_turn(EN_K1, 5);                               /* HOME knob 1 = tempo */
    host_frame();
    check("a knob turned: tempo follows", cfg.bpm == 170);
    tap_label(B_SAVE);
    check("SAVE: stored, SAVED shown", st_status == 1 && host_erases > 0u);
    host_turn(EN_K1, -2);
    host_frame();
    check("a knob turned after SAVE: SAVED gone", st_status == 0 && cfg.bpm == 168);
    power_cycle();
    check("power-on: the saved tempo back", cfg.bpm == 170);

    {
        int32_t other[4] = {111, 222, 333, 444};
        store_save(CFG_SLOT, 0x12345678u, other, sizeof other);
        power_cycle();
        check("another app's record: ignored (defaults)", cfg.bpm == 165 && cfg.root == 2);
    }
    memset(&wild, 0, sizeof wild);
    wild.bpm = 255;
    wild.root = 20;
    wild.scale = 99;
    wild.master = 250;
    wild.bass_oct = 9;
    wild.bass_cut = 200;
    store_save(CFG_SLOT, APP_ID, &wild, sizeof wild);
    power_cycle();
    check("stored values out of range: clamped", cfg.bpm == 200 && cfg.root == 0 &&
          cfg.scale == 0 && cfg.master == 110 && cfg.bass_oct == 1 && cfg.bass_cut == 80);

    flash_ok = 0;
    tap_label(B_SAVE);
    check("no flash: SAVE fails visibly", st_status == -1);
    flash_ok = 1;

    /* the active pattern: the default has a kick on step 0; toggling step 0 in SEQ edits it,
     * SAVE stores it, a power cycle brings it back */
    clean_input();
    lane = 0;
    ui_dirty = 1;
    host_frame();
    go_page(PG_SEQ);
    fm1_in.notes = 1u;                                  /* step 0 on, lane 0 (kick) */
    host_frame();
    fm1_in.notes = 0;
    host_frame();
    check("SEQ: step 0 of the kick lane toggled off its gate", (ed_pat.drum[0][0] & 1u) == 0u);
    {
        int32_t sbuf[2u * CTL];
        host_render(sbuf, CTL);                         /* the ISR takes the pattern copy */
    }
    check("SEQ: the ISR copy follows", (pat_cur.drum[0][0] & 1u) == 0u);
    tap_label(B_SAVE);
    power_cycle();
    check("pattern save: survives a power cycle", (ed_pat.drum[0][0] & 1u) == 0u);

    /* melodic lanes light their step LEDs on SEQ (lane 4 bass, lane 5 lead) */
    clean_input();
    go_page(PG_SEQ);
    lane = 4;
    ed_pat.bass[3] = 1u;
    ed_pat.lead[7] = 1u;
    ui_dirty = 1;
    host_frame();
    check("SEQ: a bass step lights its key", host_led[14u + 3u] == 1);
    lane = 5;
    ui_dirty = 1;
    host_frame();
    check("SEQ: a lead step lights its key", host_led[14u + 7u] == 1);
    lane = 0;
}

/* ----------------------------------------------------------- extra features --- */
static int32_t peak(const int32_t *b, uint32_t frames);

static void extra_test(void)
{
    clean_input();
    host_nor_erase();
    host_boot();
    host_frame();
    go_page(PG_HOME);

    /* velocity: REC + a step cycles the step's velocity */
    go_page(PG_SEQ);
    lane = 0;
    ui_dirty = 1;
    host_frame();
    tap_label(B_REC);
    host_render(cbuf, CTL);                 /* the REC request is taken in the audio block */
    fm1_in.notes = 1u;
    host_frame();
    fm1_in.notes = 0;
    host_frame();
    {
        uint8_t v = ed_pat.vel[0][0];
        check("SEQ: REC+step cycles velocity", v == 110u || v == 127u || v == 90u);
        fm1_in.notes = 1u;
        host_frame();
        fm1_in.notes = 0;
        host_frame();
        check("SEQ: velocity changes on the second press", ed_pat.vel[0][0] != v);
    }
    tap_label(B_REC);
    host_render(cbuf, CTL);

    /* song persistence: generate, save, power-cycle, comes back */
    cfg.style = 0;
    gen_song();
    cfg_save();
    song_save();
    {
        uint8_t o0 = song_order[0], g0 = pat_bank[0].drum[0][0];
        power_cycle();
        check("song: the chain persisted", song_len == SONG_NPAT && song_order[0] == o0 &&
              pat_bank[0].drum[0][0] == g0 && cfg.song_on == 1);
    }

    /* the chain editor on SEQ: LANE=6 latches PART, keys choose the bank cell for the step */
    clean_input();
    go_page(PG_SEQ);
    lane = 6;
    seq_part = 0;
    ui_dirty = 1;
    host_frame();
    check("SEQ: PART latch enters the chain editor", seq_part == 1);
    fm1_in.notes = 1u << 5;
    host_frame();
    fm1_in.notes = 0;
    host_frame();
    check("SEQ: chain edit sets the cell", song_order[0] == 5);
    seq_part = 0;
    lane = 0;

    /* MIDI clock in: 6 F8 ticks advance a 16th */
    clean_input();
    cfg.midi_clk = 1;
    cfg.song_on = 0;
    tap_label(B_PLAY);
    host_render(cbuf, 64);
    {
        uint32_t i;
        for (i = 0; i < 6u; i++)
            host_midi(0xF8, 0, 0);
    }
    host_render(cbuf, 64);
    check("MIDI clock: 6 ticks advance a 16th", seq_step_now() > 0u && seq_use_ext());
    tap_label(B_PLAY);
    host_render(cbuf, 128);
    cfg.midi_clk = 0;

    /* the recipe bank: kit 1 kick is finite, sane, and ends in silence */
    cfg.kit = 1;
    cfg.fx_delay = 0;
    cfg.fx_reverb = 0;
    drum_trigger(0, 100);
    host_render(cbuf, 8000);
    {
        int32_t pk = peak(cbuf, 8000), dc = 0;
        uint32_t j;
        for (j = 0; j < 2u * 2000u; j++)
            dc += cbuf[2u * (4000u + j)];    /* after the pitch-drop attack transient */
        check("bank: kit kick sounds", pk > 2000 && pk < 32767);
        check("bank: no DC drift", (dc > -300 && dc < 300));
    }
    host_render(cbuf, 48000);
    check("bank: kick ends silent", peak(cbuf, 48000) == 0);
    cfg.kit = 0;

    /* melodic seeds: bass 1, leads 2 and the last four (5,6,7) sound bounded + end silent */
    cfg.bass_algo = 1;
    bass_note(38, 100, 0);
    host_render(cbuf, 8000);
    check("bank: B01 bass sounds and stays bounded", peak(cbuf, 8000) > 1000 &&
          peak(cbuf, 8000) < 32767);
    bass_release();
    host_render(cbuf, 12000);
    check("bank: B01 ends silent", peak(cbuf + 2u * 10000u, 2000) == 0);
    cfg.bass_algo = 4;
    bass_note(38, 105, 0);
    host_render(cbuf, 8000);
    check("bank: B04 acid bass sounds bounded", peak(cbuf, 8000) > 800 &&
          peak(cbuf, 8000) < 32767);
    bass_release();
    host_render(cbuf, 12000);
    check("bank: B04 ends silent", peak(cbuf + 2u * 10000u, 2000) == 0);
    cfg.bass_algo = 0;
    {
        uint8_t la[5] = {2, 5, 6, 7, 0}, i;
        for (i = 0; la[i]; i++) {
            cfg.lead_algo = la[i];
            lead_note(60, 105);
            host_render(cbuf, 8000);
            check("bank: lead seed sounds bounded", peak(cbuf, 8000) > 800 &&
                  peak(cbuf, 8000) < 32767);
            lead_release();
            host_render(cbuf, 12000);
            check("bank: lead seed ends silent", peak(cbuf + 2u * 10000u, 2000) == 0);
        }
        cfg.lead_algo = 0;
    }

    /* ARP HOLD: a note latches as a drone, and the forced cut silences it */
    cfg.lead_algo = 2;
    cfg.arp_on = 1;
    cfg.arp_hold = 1;
    lead_note(60, 100);
    host_render(cbuf, 6000);
    lead_release();
    host_render(cbuf, 2000);
    check("ARP HOLD: note latches as a drone", peak(cbuf, 2000) > 200);
    lead_force_release();
    host_render(cbuf, 2000);
    check("ARP HOLD: force cut silences", peak(cbuf, 2000) == 0);
    cfg.arp_hold = 0;
    cfg.arp_on = 0;
    cfg.lead_algo = 0;

    /* ARP HOLD also latches the classic lead voice; force cut still clears it */
    cfg.arp_on = 1;
    cfg.arp_hold = 1;
    lead_note(60, 100);
    host_render(cbuf, 6000);
    lead_release();
    host_render(cbuf, 2000);
    check("ARP HOLD: classic lead latches", peak(cbuf, 2000) > 200);
    lead_force_release();
    host_render(cbuf, 2000);
    check("ARP HOLD: classic force cut silences", peak(cbuf, 2000) == 0);
    cfg.arp_hold = 0;
    cfg.arp_on = 0;

    /* keyboard instrument (PERF): the whole keyboard plays one instrument */
    cfg.fx_delay = 0;
    cfg.fx_reverb = 0;
    cfg.bass_algo = 0;
    cfg.lead_algo = 0;
    cfg.bass_oct = cfg.lead_oct = 1;
    /* BASS: any key (here 8) is a bass note */
    cfg.perf = 1;
    fm1_in.notes = 1u << 8;
    host_render(cbuf, FS);
    check("KB BASS: a key plays the bass", peak(cbuf, FS) > 1000);
    fm1_in.notes = 0;
    host_render(cbuf, 256);
    /* LEAD: any key (here 18) is a lead note */
    cfg.perf = 2;
    fm1_in.notes = 1u << 18;
    host_render(cbuf, FS);
    check("KB LEAD: a key plays the lead", peak(cbuf, FS) > 1000);
    fm1_in.notes = 0;
    host_render(cbuf, 256);
    /* DRUMS: melodic keys also trigger drums */
    cfg.perf = 0;
    fm1_in.notes = 1u << 8;
    host_render(cbuf, FS);
    check("KB DRUMS: a key plays a drum", peak(cbuf, FS) > 1000);
    fm1_in.notes = 0;
    host_render(cbuf, 256);

    /* MIDI OUT: keys/seq send note on/off to the USB host; MIDI-in is not echoed */
    {
        uint32_t pkt;
        cfg.midi_out = 1;
        cfg.perf = 1;                          /* BASS mode */
        while (host_midi_out(&pkt)) {}
        fm1_in.notes = 1u << 0;
        host_render(cbuf, CTL);
        fm1_in.notes = 0;
        host_render(cbuf, CTL);
        check("MIDI OUT: a key sends note on", host_midi_out(&pkt) &&
              ((pkt >> 8) & 0xF0u) == 0x90u && ((pkt >> 16) & 0x7Fu) == 48u);
        check("MIDI OUT: release sends note off", host_midi_out(&pkt) &&
              ((pkt >> 8) & 0xF0u) == 0x80u && ((pkt >> 16) & 0x7Fu) == 48u);
        while (host_midi_out(&pkt)) {}
        host_midi(0x90, 60, 100);
        host_render(cbuf, CTL);
        host_midi(0x80, 60, 0);
        host_render(cbuf, CTL);
        check("MIDI OUT: incoming MIDI is not echoed", !host_midi_out(&pkt));
        cfg.midi_out = 0;
    }

    /* voice modes (lead): LEGATO keeps the running voice (phase kept), RETRIG resets */
    cfg.fx_delay = 0;
    cfg.fx_reverb = 0;
    cfg.lead_algo = 7;
    cfg.voice_mode[1] = 0;
    lead_note_src(60, 110, 0);
    host_render(cbuf, 3000);
    {
        uint32_t ph0 = bl.ph;
        lead_note_src(64, 110, 0);
        check("VOICE RETRIG: the second note resets the voice", bl.ph == 0 && ph0 != 0);
    }
    cfg.voice_mode[1] = 1;
    lead_note_src(60, 110, 0);
    host_render(cbuf, 3000);
    {
        uint32_t ph0 = bl.ph;
        lead_note_src(64, 110, 0);
        check("VOICE LEGATO: the second note keeps the voice", bl.ph == ph0 && ph0 != 0);
    }
    cfg.lead_algo = 0;
    cfg.voice_mode[1] = 0;

    /* UNISON (classic lead): wider detune spread changes the waveform (still audible) */
    cfg.voice_mode[1] = 0;
    lead_note_src(60, 110, 0);
    host_render(cbuf, FS);
    lead_release();
    host_render(cbuf, 2048);
    {
        int32_t off_peak = peak(cbuf, FS);
        int32_t off_s0 = cbuf[0];
        cfg.voice_mode[1] = 2;
        lead_note_src(60, 110, 0);
        host_render(cbuf, FS);
        check("VOICE UNISON: the lead changes timbre", cbuf[0] != off_s0);
        check("VOICE UNISON: still audible", peak(cbuf, FS) > off_peak / 4);
        cfg.voice_mode[1] = 0;
    }
    lead_release();
    host_render(cbuf, 2048);

    /* ANALOG: at 0 the pitch is exact (two triggers -> identical increments);
     * at 127 the per-note scatter changes each trigger. */
    {
        uint32_t i0, i1;
        cfg.analog[1] = 0;
        lead_note_src(60, 110, 0);
        i0 = lead.inc[0];
        lead_release();
        host_render(cbuf, 2048);
        lead_note_src(60, 110, 0);
        i1 = lead.inc[0];
        check("ANALOG 0: exact pitch (same inc)", i0 == i1);
        cfg.analog[1] = 127;
        lead_release();
        host_render(cbuf, 2048);
        lead_note_src(60, 110, 0);
        i0 = lead.inc[0];
        lead_release();
        host_render(cbuf, 2048);
        lead_note_src(60, 110, 0);
        i1 = lead.inc[0];
        check("ANALOG 127: notes scatter (inc differs)", i0 != i1);
        cfg.analog[1] = 30;
    }
    lead_release();
    host_render(cbuf, 2048);

    /* PORTA (classic bass): a slow glide changes the waveform vs no porta */
    cfg.porta[0] = 0;
    bass_note_src(38, 110, 1, 0);
    host_render(cbuf, 8000);
    {
        int32_t s0 = cbuf[0];
        bass_release();
        host_render(cbuf, 2048);
        cfg.porta[0] = 100;
        bass_note_src(38, 110, 1, 0);
        host_render(cbuf, 8000);
        check("PORTA: glide changes the sound", cbuf[0] != s0);
        cfg.porta[0] = 0;
    }
    bass_release();
    host_render(cbuf, 2048);

    /* ARCH STACK (classic lead): adds a sub octave, so the waveform changes */
    cfg.arch[1] = 0;
    lead_note_src(60, 110, 0);
    host_render(cbuf, FS);
    {
        int32_t s0 = cbuf[0];
        cfg.arch[1] = 2;
        lead_release();
        host_render(cbuf, 2048);
        lead_note_src(60, 110, 0);
        host_render(cbuf, FS);
        check("ARCH STACK: the sub octave changes the sound", cbuf[0] != s0);
        cfg.arch[1] = 0;
    }
    lead_release();
    host_render(cbuf, 2048);

    /* REC loop pedal: capture a key, stop, and it plays back cyclically */
    cfg.fx_delay = 0;
    cfg.fx_reverb = 0;
    cfg.bass_algo = 0;
    cfg.bass_oct = 1;
    loop_toggle();                           /* REC -> record */
    check("LOOP: REC starts recording", loop_state() == 2u);
    fm1_in.notes = 1u << 8;                  /* play a bass note */
    host_render(cbuf, FS / CTL * CTL / 4);
    fm1_in.notes = 0;
    host_render(cbuf, 256);
    loop_toggle();                           /* REC -> stop, play back */
    check("LOOP: REC stops and plays back", loop_state() == 1u);
    {
        uint32_t i, hits = 0, two = FS / CTL * CTL * 2;
        check("LOOP: the note was recorded", loop_n == 1u);
        host_render(cbuf, 512);              /* let the loop fire */
        for (i = 0; i < 512; i++)
            if (cbuf[2u * i])
                hits++;
        check("LOOP: playback sounds", hits > 0u);
        host_render(cbuf, two);              /* a long run stays sounding */
        check("LOOP: loops continuously", peak(cbuf, two) > 1000);
    }
    loop_toggle();                           /* REC -> clear */
    check("LOOP: REC clears", loop_state() == 0u);
    sound_all_off();                         /* stop the loop's ringing note */
    host_render(cbuf, 4096);

    /* loop quantization: with loop_q=1 the events and length land on 16ths */
    {
        uint32_t st = FS * 60u / cfg.bpm / 4u;
        cfg.loop_q = 1;
        loop_toggle();                       /* record */
        fm1_in.notes = 1u << 0;
        host_render(cbuf, st / 2);           /* a kick a beat early */
        fm1_in.notes = 0;
        host_render(cbuf, st * 3);
        loop_toggle();                       /* stop: quantize */
        check("LOOP Q: events snap to 16ths",
              loop_n >= 1u && (loop_ev[0].off % st) == 0u);
        check("LOOP Q: length snaps to 16ths", (loop_len % st) == 0u && loop_len > 0);
        loop_toggle();                       /* clear */
        cfg.loop_q = 1;
    }
    sound_all_off();
    host_render(cbuf, 4096);
}

/* ---------------------------------------------------------------- sound --- */
static double pitch(const int32_t *b, uint32_t frames)
{
    uint32_t i, n = 0, first = 0, last = 0;
    for (i = 1; i < frames; i++)
        if (b[2u * (i - 1u)] < 0 && b[2u * i] >= 0) {
            if (!n)
                first = i;
            last = i;
            n++;
        }
    return n > 1u ? (double)(n - 1u) * FS / (double)(last - first) : 0.0;
}

static int32_t peak(const int32_t *b, uint32_t frames)
{
    int32_t m = 0;
    uint32_t i;
    for (i = 0; i < 2u * frames; i++)
        m = abs(b[i]) > m ? abs(b[i]) : m;
    return m;
}

static int32_t max_step(const int32_t *b, uint32_t frames)
{
    int32_t m = 0;
    uint32_t i;
    for (i = 1; i < frames; i++)
        m = abs(b[2u * i] - b[2u * (i - 1u)]) > m ? abs(b[2u * i] - b[2u * (i - 1u)]) : m;
    return m;
}

static int same_lr(const int32_t *b, uint32_t frames)
{
    uint32_t i;
    for (i = 0; i < frames; i++)
        if (b[2u * i] != b[2u * i + 1u])
            return 0;
    return 1;
}

static void sound(void)
{
    double f;
    clean_input();
    /* a sane starting point (the persistence tests leave out-of-range test records behind) */
    cfg.master = 127;
    cfg.bass_cut = 90;
    cfg.bass_reso = 60;
    cfg.bass_drive = 45;
    cfg.bass_accent = 90;
    cfg.bass_slide = 70;
    cfg.bass_algo = 0;                 /* classic voices for the pitch checks below */
    cfg.lead_algo = 0;
    cfg.lead_detune = 0;
    cfg.lead_lfo = 0;
    cfg.lead_cut = 100;
    cfg.lead_level = 127;
    cfg.drum_level = 120;
    cfg.kick_decay = 85;
    cfg.drum_hat = 100;
    cfg.drum_perc = 105;
    cfg.bass_oct = 1;
    cfg.lead_oct = 0;
    cfg.perf = 1;                       /* BASS mode: keys are bass notes */
    host_render(buf, 1024);
    check("silence with nothing held", peak(buf, 1024) == 0);

    fm1_in.notes = 1u << 0;                             /* key 0 in BASS mode: note = 48 (C3, 130.81 Hz) */
    host_render(buf, FS / CTL * CTL);
    f = pitch(buf, FS / CTL * CTL);
    check("bass key: 130.8 Hz", fabs(f - 130.81) < 0.75);
    check("bass key: peak sane, attack no click", peak(buf, FS / CTL * CTL) < 32767 &&
          max_step(buf, 2048) < 1500);
    check("mono: left = right", same_lr(buf, FS / CTL * CTL));

    fm1_in.notes = (1u << 0) | (1u << 1);              /* two bass keys: the lowest plays */
    host_render(buf, 8192);
    check("two bass keys: the lowest plays", fabs(pitch(buf + 2u * 4096u, 4096) - 130.81) < 2.0);
    fm1_in.notes = 0;
    host_render(buf, 2048);
    check("bass released: silent within 2048 frames", peak(buf + 2u * 1024u, 1024) == 0);

    cfg.perf = 2;                       /* LEAD mode */
    fm1_in.notes = 1u << 0;                             /* key 0 in LEAD mode: note = 60 (C4, 261.63 Hz) */
    host_render(buf, FS / CTL * CTL);
    f = pitch(buf, FS / CTL * CTL);
    check("lead key: 261.6 Hz", fabs(f - 261.63) < 1.5);
    fm1_in.notes = 0;
    host_render(buf, 2048);
    check("lead released: silent", peak(buf + 2u * 1024u, 1024) == 0);

    cfg.perf = 0;                       /* DRUMS mode */
    fm1_in.notes = 1u;                                  /* drum pad 0: a kick */
    host_render(buf, 2048);
    check("kick pad: sounds", peak(buf, 2048) > 3000);
    fm1_in.notes = 0;
    host_render(buf, 8192);
    check("kick pad released: ends in silence", peak(buf + 2u * 4096u, 4096) == 0);

    /* the FX bus: delay + reverb make a tail after the source stops */
    cfg.fx_delay = 100;
    cfg.fx_reverb = 50;
    cfg.fx_drive = 0;
    fm1_in.notes = 1u;
    host_render(buf, 2048);
    fm1_in.notes = 0;
    host_render(buf, 8192);
    check("FX: delay/reverb tail is audible", peak(buf + 2u * 4096u, 4096) > 200);
    cfg.fx_delay = 0;
    cfg.fx_reverb = 0;
    host_render(buf, 8192);                 /* let the tails die before the later checks */

    host_midi(0x90, 69, 100);                           /* A4 over USB-MIDI -> the lead */
    host_render(buf, FS / CTL * CTL);
    f = pitch(buf, FS / CTL * CTL);
    check("MIDI A4: 440 Hz", fabs(f - 440.0) < 1.5);
    host_midi(0x80, 60, 0);                             /* another note's off: A4 keeps going */
    host_render(buf, 1024);
    check("note-off of another note: A4 goes on", peak(buf + 2u * 512u, 512) > 200);
    host_midi(0x90, 69, 0);                             /* note-on velocity 0 = off */
    host_render(buf, 1024);
    check("note-on velocity 0: off", peak(buf + 2u * 512u, 512) == 0);

    midi_in_overflow = 1;                               /* a broken stream */
    host_render(buf, 1024);
    check("MIDI ring overflow: every note released", peak(buf + 2u * 512u, 512) == 0 && !midi_in_overflow);

    fm1_in.notes = 1u << 8;
    host_render(buf, 1024);
    fm1_in.notes = 0;
    host_render(buf, 256);
    app_audio_stop();                              /* before any new note: forgets everything */
    host_render(buf, 1024);
    check("app_audio_stop: silent at once", peak(buf, 1024) == 0);
    host_midi(0x90, 64, 100);                      /* and still works after a stop */
    host_render(buf, 1024);
    check("MIDI after stop: plays again", peak(buf + 2u * 512u, 512) > 200);
    host_midi(0x80, 64, 0);
    host_render(buf, 512);

    /* the ARP: with arp on, the playing sequencer sounds the arpeggiator */
    clean_input();
    cfg.arp_on = 1;
    cfg.song_on = 0;
    tap_label(B_PLAY);
    host_render(buf, 20000);
    check("ARP: sequencer plays the arpeggiator", peak(buf, 20000) > 2000);
    tap_label(B_PLAY);
    cfg.arp_on = 0;
    host_render(buf, 256);

    /* the transport: PLAY starts the pattern (the default pattern kicks), PLAY again stops it */
    clean_input();
    tap_label(B_PLAY);
    host_render(buf, 20000);                            /* > a few 16ths at 165 BPM */
    check("transport: playing sounds", peak(buf, 20000) > 3000);
    host_frame();
    check("transport: PLAY LED lit", host_led[panel.btn[B_PLAY]]);
    tap_label(B_PLAY);
    host_render(buf, 2048);
    host_frame();
    check("transport: stopped, PLAY LED out", !host_led[panel.btn[B_PLAY]]);
}

int main(void)
{
    if (system("mkdir -p build/shots"))
        return 1;
    screen();
    gen_test();
    persistence();
    extra_test();
    sound();
    puts(failed ? "APP TEST FAILED" : "app test passed");
    return failed ? 1 : 0;
}
