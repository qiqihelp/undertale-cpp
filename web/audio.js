/* audio.js — WebAudio chiptune synthesizer (original melodies) + SFX. Exposes window.AudioSys. */
(function () {
  'use strict';
  var ctx = null, master = null, musicBus = null, sfxBus = null, noiseBuf = null;
  var musicEnabled = true, sfxEnabled = true;
  var currentId = 0, pendingId = 0, timer = null, track = null;

  var MUSIC_LEVEL = 0.55, SFX_LEVEL = 0.62;

  function makeNoise() {
    var len = ctx.sampleRate * 2;
    var buf = ctx.createBuffer(1, len, ctx.sampleRate);
    var d = buf.getChannelData(0);
    for (var i = 0; i < len; i++) d[i] = Math.random() * 2 - 1;
    return buf;
  }

  function ensure() {
    if (ctx) {
      if (ctx.state === 'suspended') { try { ctx.resume(); } catch (e) {} }
      return true;
    }
    var AC = window.AudioContext || window.webkitAudioContext;
    if (!AC) return false;
    try { ctx = new AC(); } catch (e) { ctx = null; return false; }
    master = ctx.createDynamicsCompressor();
    master.threshold.value = -16; master.knee.value = 24; master.ratio.value = 6;
    master.attack.value = 0.003; master.release.value = 0.2;
    master.connect(ctx.destination);
    musicBus = ctx.createGain(); musicBus.gain.value = musicEnabled ? MUSIC_LEVEL : 0; musicBus.connect(master);
    sfxBus = ctx.createGain(); sfxBus.gain.value = sfxEnabled ? SFX_LEVEL : 0; sfxBus.connect(master);
    noiseBuf = makeNoise();
    if (ctx.state === 'suspended') { try { ctx.resume(); } catch (e) {} }
    if (pendingId) { var p = pendingId; pendingId = 0; startTrack(p); }
    return true;
  }

  function unlock() { ensure(); }

  // ---------------- SFX primitives ----------------
  function tone(opt) {
    if (!ctx) return;
    var t0 = (opt.when || 0) + ctx.currentTime;
    var dur = opt.dur || 0.1;
    var o = ctx.createOscillator();
    o.type = opt.type || 'square';
    o.frequency.setValueAtTime(Math.max(20, opt.f), t0);
    if (opt.f2) o.frequency.exponentialRampToValueAtTime(Math.max(20, opt.f2), t0 + dur);
    var g = ctx.createGain();
    var v = opt.vol || 0.15;
    g.gain.setValueAtTime(0.0001, t0);
    g.gain.exponentialRampToValueAtTime(v, t0 + Math.min(0.012, dur * 0.3));
    g.gain.exponentialRampToValueAtTime(0.0001, t0 + dur);
    o.connect(g); g.connect(opt.dest || sfxBus);
    o.start(t0); o.stop(t0 + dur + 0.04);
  }
  function noise(opt) {
    if (!ctx) return;
    var t0 = (opt.when || 0) + ctx.currentTime;
    var dur = opt.dur || 0.12;
    var src = ctx.createBufferSource(); src.buffer = noiseBuf; src.loop = true;
    var flt = ctx.createBiquadFilter(); flt.type = opt.type || 'bandpass';
    flt.frequency.setValueAtTime(opt.f || 1200, t0);
    if (opt.f2) flt.frequency.exponentialRampToValueAtTime(Math.max(30, opt.f2), t0 + dur);
    flt.Q.value = opt.q === undefined ? 0.8 : opt.q;
    var g = ctx.createGain();
    var v = opt.vol || 0.2;
    g.gain.setValueAtTime(0.0001, t0);
    g.gain.exponentialRampToValueAtTime(v, t0 + 0.008);
    g.gain.exponentialRampToValueAtTime(0.0001, t0 + dur);
    src.connect(flt); flt.connect(g); g.connect(opt.dest || sfxBus);
    src.start(t0, Math.random() * 1.5); src.stop(t0 + dur + 0.05);
  }

  var SFX = {
    0: function () { tone({ f: 660, f2: 740, dur: 0.05, vol: 0.12 }); },
    1: function () { tone({ f: 784, dur: 0.07, vol: 0.14 }); tone({ f: 1175, dur: 0.1, vol: 0.14, when: 0.055 }); },
    2: function () { tone({ f: 420, f2: 200, dur: 0.09, vol: 0.13 }); },
    3: function () { tone({ f: 280, f2: 60, dur: 0.24, vol: 0.26, type: 'sawtooth' }); noise({ f: 800, f2: 200, dur: 0.14, vol: 0.22 }); },
    4: function () { noise({ type: 'highpass', f: 2600, f2: 900, dur: 0.09, vol: 0.2 }); tone({ f: 900, f2: 260, dur: 0.1, vol: 0.12 }); },
    5: function () { tone({ f: 150, f2: 48, dur: 0.3, vol: 0.24, type: 'square' }); noise({ type: 'lowpass', f: 500, f2: 120, dur: 0.22, vol: 0.26 }); },
    6: function () { var ns = [523, 659, 784, 1047]; for (var i = 0; i < 4; i++) tone({ f: ns[i], dur: 0.14, vol: 0.11, type: 'triangle', when: i * 0.065 }); },
    7: function () { var ns = [523, 659, 784, 1047]; for (var i = 0; i < 4; i++) tone({ f: ns[i], dur: 0.5, vol: 0.07, type: 'triangle', when: i * 0.07 }); tone({ f: 1568, dur: 0.4, vol: 0.06, type: 'sine', when: 0.25 }); },
    8: function () { tone({ f: 170, f2: 120, dur: 0.055, vol: 0.1, type: 'square' }); },
    9: function () { tone({ f: 170, f2: 560, dur: 0.3, vol: 0.08, type: 'sine' }); tone({ f: 340, f2: 1120, dur: 0.24, vol: 0.045, type: 'triangle', when: 0.03 }); },
    10: function () { noise({ type: 'lowpass', f: 1800, f2: 160, dur: 0.34, vol: 0.32 }); tone({ f: 110, f2: 42, dur: 0.32, vol: 0.24, type: 'sawtooth' }); noise({ type: 'highpass', f: 4200, dur: 0.12, vol: 0.14 }); },
    11: function () { noise({ f: 1000, f2: 420, dur: 0.14, vol: 0.1, q: 1.4 }); },
    12: function () { tone({ f: 380, f2: 680, dur: 0.11, vol: 0.1 }); },
    13: function () { tone({ f: 130, f2: 55, dur: 0.09, vol: 0.18, type: 'sine' }); noise({ type: 'lowpass', f: 300, dur: 0.06, vol: 0.1 }); },
    14: function () { for (var i = 0; i < 5; i++) { tone({ f: (i % 2 ? 330 : 400), f2: (i % 2 ? 260 : 300), dur: 0.075, vol: 0.13, when: i * 0.1, type: 'square' }); } },
    15: function () { noise({ type: 'highpass', f: 1800, f2: 300, dur: 0.3, vol: 0.28 }); tone({ f: 1000, f2: 180, dur: 0.34, vol: 0.16, type: 'square' }); tone({ f: 1400, f2: 300, dur: 0.25, vol: 0.1, type: 'triangle' }); },
    16: function () { tone({ f: 1568, dur: 0.4, vol: 0.1, type: 'sine' }); tone({ f: 2093, dur: 0.3, vol: 0.06, type: 'sine', when: 0.08 }); },
    17: function () { noise({ type: 'lowpass', f: 600, f2: 80, dur: 0.65, vol: 0.34 }); tone({ f: 75, f2: 28, dur: 0.65, vol: 0.28, type: 'sine' }); },
    18: function () { tone({ f: 520, dur: 0.06, vol: 0.1, type: 'square' }); tone({ f: 660, dur: 0.06, vol: 0.1, type: 'square', when: 0.07 }); tone({ f: 880, dur: 0.1, vol: 0.1, type: 'square', when: 0.14 }); },
    19: function () { var ns = [440, 392, 330, 262, 196]; for (var i = 0; i < ns.length; i++) tone({ f: ns[i], dur: 0.3, vol: 0.1, type: 'triangle', when: i * 0.17 }); },
    20: function () { tone({ f: 300, f2: 760, dur: 0.08, vol: 0.08, type: 'square' }); noise({ type: 'highpass', f: 2000, f2: 5000, dur: 0.07, vol: 0.06 }); },
    21: function () { tone({ f: 880, dur: 0.05, vol: 0.1 }); tone({ f: 880, dur: 0.05, vol: 0.1, when: 0.085 }); },
    22: function () { noise({ type: 'highpass', f: 5200, f2: 1400, dur: 0.09, vol: 0.24 }); tone({ f: 1300, f2: 480, dur: 0.09, vol: 0.12, type: 'sawtooth' }); },
    23: function () { noise({ f: 2200, f2: 1200, dur: 0.18, vol: 0.14, q: 0.8 }); },
    24: function () { noise({ type: 'lowpass', f: 360, dur: 0.24, vol: 0.24 }); tone({ f: 300, f2: 90, dur: 0.2, vol: 0.14 }); },
    25: function () { tone({ f: 820, f2: 190, dur: 0.1, vol: 0.13, type: 'sawtooth' }); noise({ type: 'highpass', f: 3000, dur: 0.06, vol: 0.12 }); },
    26: function () { noise({ type: 'lowpass', f: 260, dur: 0.08, vol: 0.08 }); }
  };
  var BLIP_F = [280, 560, 380, 430, 170, 470];

  // ---------------- music ----------------
  var NOTE_IDX = { C: 0, 'C#': 1, Db: 1, D: 2, 'D#': 3, Eb: 3, E: 4, F: 5, 'F#': 6, Gb: 6, G: 7, 'G#': 8, Ab: 8, A: 9, 'A#': 10, Bb: 10, B: 11 };
  function noteToFreq(name) {
    var m = /^([A-G][#b]?)(-?\d)$/.exec(name);
    if (!m) return 0;
    var idx = NOTE_IDX[m[1]];
    if (idx === undefined) return 0;
    var midi = 12 * (parseInt(m[2], 10) + 1) + idx;
    return 440 * Math.pow(2, (midi - 69) / 12);
  }
  function parseChannel(str) {
    var toks = str.trim().split(/\s+/).filter(Boolean);
    var notes = [], total = 0;
    for (var i = 0; i < toks.length; i++) {
      var parts = toks[i].split(':');
      var beats = parts[1] !== undefined ? parseFloat(parts[1]) : 1;
      var f = (parts[0] === '.' || parts[0] === '-') ? 0 : noteToFreq(parts[0]);
      notes.push({ freq: f, beats: beats });
      total += beats;
    }
    return { notes: notes, total: total };
  }
  function rep(s, n) { var a = []; for (var i = 0; i < n; i++) a.push(s); return a.join(' '); }

  var TRACKS = {
    1: { // TITLE - "Fallen Light" (D minor, 84)
      bpm: 84,
      ch: [
        { wave: 'triangle', vol: 0.10, str: rep('D4:.5 F4:.5 A4:.5 F4:.5 ', 2) + rep('Bb3:.5 D4:.5 F4:.5 D4:.5 ', 2) + rep('C4:.5 E4:.5 G4:.5 E4:.5 ', 2) + rep('A3:.5 C#4:.5 E4:.5 C#4:.5 ', 2) },
        { wave: 'square', vol: 0.060, str: 'A4:1.5 G4:.5 F4:1 E4:1  D4:1 F4:1 A4:1.5 G4:.5  G4:1 E4:1 C4:1 E4:1  F4:1 E4:1 D4:2' },
        { wave: 'triangle', vol: 0.14, str: 'D2:4 Bb1:4 C2:4 A1:4' }
      ]
    },
    2: { // FLOWEY - "Golly!" (112)
      bpm: 112,
      ch: [
        { wave: 'triangle', vol: 0.10, str: rep('E5:.5 B4:.5 G4:.5 B4:.5 ', 2) + rep('E5:.5 C5:.5 G4:.5 C5:.5 ', 2) + rep('D5:.5 B4:.5 G4:.5 B4:.5 ', 2) + rep('D5:.5 A4:.5 F#4:.5 A4:.5 ', 2) },
        { wave: 'square', vol: 0.055, str: 'B4:1.5 B4:.5 G4:1 F#4:1  E4:1 G4:1 C5:2  B4:1.5 A4:.5 G4:1 D4:1  E4:1 F#4:1 G4:1.5 .:.5' },
        { wave: 'triangle', vol: 0.12, str: 'E2:4 C2:4 G2:4 D2:4' }
      ]
    },
    3: { // RUINS - "Quiet Stones" (76)
      bpm: 76,
      ch: [
        { wave: 'triangle', vol: 0.095, str: rep('A4:.5 C5:.5 E5:.5 C5:.5 ', 2) + rep('F4:.5 A4:.5 C5:.5 A4:.5 ', 2) + rep('C4:.5 E4:.5 G4:.5 E4:.5 ', 2) + rep('G4:.5 B4:.5 D5:.5 B4:.5 ', 2) },
        { wave: 'square', vol: 0.045, str: 'E5:2 D5:1 C5:1  C5:2 A4:2  G4:1 A4:1 B4:1 C5:1  B4:2 A4:1 G4:1' },
        { wave: 'triangle', vol: 0.13, str: 'A2:4 F2:4 C3:4 G2:4' }
      ]
    },
    4: { // TORIEL - "Heart of the Ruins" (152)
      bpm: 152,
      ch: [
        { wave: 'square', vol: 0.060, str: 'D2:.5 D2:.5 D3:.5 D2:.5 D2:.5 D2:.5 C3:.5 A2:.5  Bb1:.5 Bb1:.5 Bb2:.5 Bb1:.5 Bb1:.5 Bb1:.5 A2:.5 Bb1:.5  F2:.5 F2:.5 F3:.5 F2:.5 F2:.5 F2:.5 E3:.5 F2:.5  C2:.5 C2:.5 C3:.5 C2:.5 C2:.5 C2:.5 E2:.5 E2:.5' },
        { wave: 'square', vol: 0.062, str: 'D5:.5 F5:.5 A5:1 G5:.5 F5:.5 E5:.5 F5:.5  D5:.5 F5:.5 Bb5:1 A5:.5 G5:.5 F5:.5 G5:.5  A5:.5 G5:.5 F5:.5 A5:.5 C6:1 Bb5:.5 A5:.5  G5:.5 E5:.5 C5:.5 E5:.5 D5:1 A4:1' },
        { wave: 'triangle', vol: 0.05, str: 'D4:1 A4:1 D4:1 A4:1  Bb3:1 F4:1 Bb4:1 F4:1  F4:1 C5:1 F4:1 C5:1  C4:1 G4:1 C5:1 E5:1' }
      ],
      drums: { str: rep('k . h . s . h . ', 8), vol: 0.13 }
    },
    5: { // SNOWDIN - "Snow Bells" (118)
      bpm: 118,
      ch: [
        { wave: 'triangle', vol: 0.105, str: rep('F5:.5 C5:.5 A4:.5 C5:.5 ', 2) + rep('E5:.5 C5:.5 G4:.5 C5:.5 ', 2) + rep('D5:.5 A4:.5 F4:.5 A4:.5 ', 2) + rep('D5:.5 Bb4:.5 F4:.5 Bb4:.5 ', 2) },
        { wave: 'square', vol: 0.052, str: 'A4:1 C5:1 F5:1.5 E5:.5  E5:1 D5:1 C5:2  D5:1 F5:1 A5:1.5 G5:.5  F5:1 D5:1 Bb4:2' },
        { wave: 'triangle', vol: 0.12, str: 'F2:4 C2:4 D2:4 Bb1:4' }
      ],
      drums: { str: rep('k . h . . . h . ', 8), vol: 0.09 }
    },
    6: { // PAPYRUS - "The Great Nyeh" (168)
      bpm: 168,
      ch: [
        { wave: 'square', vol: 0.068, str: 'G4:.5 G4:.5 C5:.5 G4:.5 E5:.5 D5:.5 C5:1  F5:.5 E5:.5 D5:.5 C5:.5 B4:.5 C5:.5 D5:1  E5:.5 E5:.5 G5:.5 E5:.5 C5:.5 D5:.5 E5:1  F5:.5 D5:.5 B4:.5 D5:.5 C5:1.5 .:.5' },
        { wave: 'triangle', vol: 0.13, str: 'C3:.5 C3:.5 G2:.5 C3:.5 C3:.5 E3:.5 G2:.5 G3:.5  F2:.5 F2:.5 C3:.5 F2:.5 G2:.5 G2:.5 D3:.5 G2:.5  A2:.5 A2:.5 E3:.5 A2:.5 F2:.5 F2:.5 C3:.5 F2:.5  F2:.5 F2:.5 G2:.5 G2:.5 C3:.5 C3:.5 G2:.5 C3:.5' },
        { wave: 'triangle', vol: 0.05, str: rep('C4:.5 E4:.5 G4:.5 E4:.5 ', 2) + rep('F4:.5 A4:.5 C5:.5 A4:.5 ', 2) + rep('A3:.5 C4:.5 E4:.5 C4:.5 ', 2) + rep('F4:.5 G4:.5 C5:.5 G4:.5 ', 2) }
      ],
      drums: { str: rep('k . h . s . h . ', 8), vol: 0.13 }
    },
    7: { // SANS - "The Last Corridor" (200)
      bpm: 200,
      ch: [
        { wave: 'square', vol: 0.060, str: 'D5:1 F5:.5 E5:.5 D5:1 A4:.5 C5:.5  D5:1 F5:.5 G5:.5 A5:1 G5:.5 F5:.5  A5:1 G5:.5 F5:.5 E5:1 F5:.5 D5:.5  E5:1 D5:.5 C5:.5 C5:1 A4:.5 C5:.5' },
        { wave: 'triangle', vol: 0.055, str: rep('D4:.5 A4:.5 D5:.5 A4:.5 ', 2) + rep('Bb3:.5 F4:.5 Bb4:.5 F4:.5 ', 2) + rep('F4:.5 C5:.5 F5:.5 C5:.5 ', 2) + rep('C4:.5 G4:.5 C5:.5 G4:.5 ', 2) },
        { wave: 'square', vol: 0.070, str: 'D2:.5 D2:.5 D3:.5 D2:.5 D2:.5 D2:.5 C3:.5 A2:.5  Bb1:.5 Bb1:.5 Bb2:.5 Bb1:.5 Bb1:.5 Bb1:.5 A2:.5 Bb1:.5  F2:.5 F2:.5 F3:.5 F2:.5 F2:.5 F2:.5 E3:.5 F2:.5  C2:.5 C2:.5 C3:.5 C2:.5 C2:.5 C2:.5 D3:.5 E3:.5' }
      ],
      drums: { str: rep('k . h k s . h . ', 8), vol: 0.15 }
    },
    8: { // HALL - "Golden Dust" (72)
      bpm: 72,
      ch: [
        { wave: 'triangle', vol: 0.09, str: rep('D4:.5 A4:.5 D5:.5 A4:.5 ', 2) + rep('Bb3:.5 F4:.5 Bb4:.5 F4:.5 ', 2) + rep('F4:.5 C5:.5 F5:.5 C5:.5 ', 2) + rep('C4:.5 G4:.5 C5:.5 G4:.5 ', 2) },
        { wave: 'square', vol: 0.042, str: 'D5:1 E5:1 F5:2  D5:2 Bb4:2  A4:1 C5:1 F5:2  E5:2 C5:2' },
        { wave: 'triangle', vol: 0.12, str: 'D2:4 Bb1:4 F2:4 C2:4' }
      ]
    },
    9: { // ENDING - "Morning" (92)
      bpm: 92,
      ch: [
        { wave: 'triangle', vol: 0.095, str: rep('F4:.5 C5:.5 A4:.5 C5:.5 ', 2) + rep('Bb4:.5 D5:.5 F5:.5 D5:.5 ', 2) + rep('C4:.5 G4:.5 E4:.5 G4:.5 ', 2) + 'F4:.5 A4:.5 C5:.5 A4:.5 F4:.5 C5:.5 A4:.5 C5:.5' },
        { wave: 'square', vol: 0.050, str: 'A4:1 C5:1 F5:2  D5:1 F5:1 Bb5:2  C6:1 Bb5:1 G5:2  A5:2 F5:2' },
        { wave: 'triangle', vol: 0.12, str: 'F2:4 Bb1:4 C2:4 F2:4' }
      ]
    },
    10: { // CREDITS - "Thank You" (84)
      bpm: 84,
      ch: [
        { wave: 'triangle', vol: 0.09, str: rep('C4:.5 G4:.5 E5:.5 G4:.5 ', 2) + rep('A3:.5 E4:.5 C5:.5 E4:.5 ', 2) + rep('F3:.5 C4:.5 A4:.5 C4:.5 ', 2) + rep('G3:.5 D4:.5 B4:.5 D4:.5 ', 2) },
        { wave: 'square', vol: 0.050, str: 'E5:1 G5:1 C6:2  B5:1 A5:1 E5:2  F5:1 A5:1 C6:1 A5:1  G5:1 A5:1 B5:2' },
        { wave: 'triangle', vol: 0.12, str: 'C2:4 A1:4 F2:4 G2:4' }
      ]
    },
    11: { // GAME OVER - "Stay Determined" (60)
      bpm: 60,
      ch: [
        { wave: 'triangle', vol: 0.08, str: rep('A3:.5 E4:.5 A4:.5 E4:.5 ', 2) + rep('F3:.5 C4:.5 F4:.5 C4:.5 ', 2) + rep('D3:.5 A3:.5 D4:.5 A3:.5 ', 2) + rep('E3:.5 B3:.5 E4:.5 B3:.5 ', 2) },
        { wave: 'square', vol: 0.042, str: 'E4:2 A4:1.5 G4:.5  F4:2 C4:2  D4:2 F4:1.5 E4:.5  E4:2 B3:2' },
        { wave: 'triangle', vol: 0.11, str: 'A1:4 F1:4 D2:4 E2:4' }
      ]
    }
  };

  function playNote(c, freq, dur, when) {
    var o = ctx.createOscillator(); o.type = c.wave; o.frequency.value = freq;
    if (c.detune) o.detune.value = c.detune;
    var g = ctx.createGain(); var v = c.vol; var d = Math.max(0.05, dur);
    g.gain.setValueAtTime(0.0001, when);
    g.gain.exponentialRampToValueAtTime(v, when + 0.012);
    g.gain.setValueAtTime(v * 0.82, when + Math.max(0.02, d * 0.55));
    g.gain.exponentialRampToValueAtTime(0.0001, when + Math.max(0.06, d * 0.92));
    o.connect(g); g.connect(musicBus);
    o.start(when); o.stop(when + Math.max(0.07, d * 0.95) + 0.03);
  }
  function kick(t, v) {
    var o = ctx.createOscillator(), g = ctx.createGain();
    o.type = 'sine'; o.frequency.setValueAtTime(150, t); o.frequency.exponentialRampToValueAtTime(44, t + 0.11);
    g.gain.setValueAtTime(0.0001, t); g.gain.exponentialRampToValueAtTime(v, t + 0.005); g.gain.exponentialRampToValueAtTime(0.0001, t + 0.14);
    o.connect(g); g.connect(musicBus); o.start(t); o.stop(t + 0.17);
  }
  function snare(t, v) {
    var src = ctx.createBufferSource(); src.buffer = noiseBuf; src.loop = true;
    var f = ctx.createBiquadFilter(); f.type = 'bandpass'; f.frequency.value = 1800; f.Q.value = 0.8;
    var g = ctx.createGain(); g.gain.setValueAtTime(0.0001, t); g.gain.exponentialRampToValueAtTime(v, t + 0.004); g.gain.exponentialRampToValueAtTime(0.0001, t + 0.11);
    src.connect(f); f.connect(g); g.connect(musicBus); src.start(t, Math.random()); src.stop(t + 0.14);
    var o = ctx.createOscillator(), g2 = ctx.createGain();
    o.type = 'triangle'; o.frequency.setValueAtTime(190, t); o.frequency.exponentialRampToValueAtTime(120, t + 0.06);
    g2.gain.setValueAtTime(0.0001, t); g2.gain.exponentialRampToValueAtTime(v * 0.7, t + 0.004); g2.gain.exponentialRampToValueAtTime(0.0001, t + 0.08);
    o.connect(g2); g2.connect(musicBus); o.start(t); o.stop(t + 0.1);
  }
  function hat(t, v) {
    var src = ctx.createBufferSource(); src.buffer = noiseBuf; src.loop = true;
    var f = ctx.createBiquadFilter(); f.type = 'highpass'; f.frequency.value = 7600;
    var g = ctx.createGain(); g.gain.setValueAtTime(0.0001, t); g.gain.exponentialRampToValueAtTime(v, t + 0.003); g.gain.exponentialRampToValueAtTime(0.0001, t + 0.035);
    src.connect(f); f.connect(g); g.connect(musicBus); src.start(t, Math.random()); src.stop(t + 0.05);
  }

  function schedule() {
    if (!track || !ctx) return;
    var now = ctx.currentTime, ahead = now + 0.28;
    for (var ci = 0; ci < track.chans.length; ci++) {
      var c = track.chans[ci], guard = 0;
      while (c.time < ahead && guard++ < 300) {
        var n = c.notes[c.idx];
        if (n.freq > 0) playNote(c, n.freq, n.beats * track.beat, c.time);
        c.time += n.beats * track.beat;
        c.idx++; if (c.idx >= c.notes.length) c.idx = 0;
      }
    }
    var d = track.dr;
    if (d) {
      var guard2 = 0;
      while (d.time < ahead && guard2++ < 120) {
        var tok = d.toks[d.idx], tt = d.time;
        if (tok.indexOf('k') >= 0) kick(tt, d.vol * 1.2);
        if (tok.indexOf('s') >= 0) snare(tt, d.vol * 0.85);
        if (tok.indexOf('h') >= 0) hat(tt, d.vol * 0.45);
        d.time += d.step; d.idx = (d.idx + 1) % d.toks.length;
      }
    }
  }

  function stopTrack() {
    if (timer) { clearInterval(timer); timer = null; }
    track = null;
  }
  function startTrack(id) {
    stopTrack();
    if (!ctx) { pendingId = id; return; }
    var def = TRACKS[id];
    if (!def) return;
    var beat = 60 / def.bpm;
    var chans = def.ch.map(function (c) {
      var p = parseChannel(c.str);
      return { wave: c.wave, vol: c.vol, detune: c.detune || 0, notes: p.notes, total: p.total, idx: 0, time: 0 };
    });
    var loop = 0;
    for (var i = 0; i < chans.length; i++) loop = Math.max(loop, chans[i].total);
    var t0 = ctx.currentTime + 0.12;
    for (var j = 0; j < chans.length; j++) {
      chans[j].time = t0;
      if (chans[j].total < loop - 1e-6) chans[j].notes.push({ freq: 0, beats: loop - chans[j].total });
    }
    var dr = null;
    if (def.drums) {
      var toks = def.drums.str.trim().split(/\s+/);
      dr = { toks: toks, step: loop / toks.length * beat, idx: 0, time: t0, vol: def.drums.vol || 0.14 };
    }
    track = { id: id, chans: chans, dr: dr, loop: loop, beat: beat };
    timer = setInterval(schedule, 35);
    schedule();
  }

  window.AudioSys = {
    unlock: unlock,
    sfx: function (id) {
      if (!ctx) { pendingId = currentId; ensure(); }
      if (!ctx) return;
      if (ctx.state === 'suspended') { try { ctx.resume(); } catch (e) {} }
      var fn = SFX[id];
      if (fn) { try { fn(); } catch (e) {} }
    },
    blip: function (voice) {
      if (!ctx) return;
      var f = BLIP_F[voice] || 330;
      f *= 1 + (Math.random() - 0.5) * 0.05;
      tone({ f: f, dur: 0.035, vol: 0.05, type: voice === 4 ? 'triangle' : 'square' });
    },
    music: function (id) {
      currentId = id;
      if (id === 0) { stopTrack(); pendingId = 0; return; }
      if (!ctx) { pendingId = id; return; }
      startTrack(id);
    },
    setMusic: function (on) {
      musicEnabled = !!on;
      if (musicBus) musicBus.gain.value = musicEnabled ? MUSIC_LEVEL : 0;
    },
    setSfx: function (on) {
      sfxEnabled = !!on;
      if (sfxBus) sfxBus.gain.value = sfxEnabled ? SFX_LEVEL : 0;
    },
    duck: function (v) { if (musicBus) musicBus.gain.value = (musicEnabled ? MUSIC_LEVEL : 0) * v; }
  };

  // unlock audio on the first user gesture
  ['pointerdown', 'keydown', 'touchstart'].forEach(function (ev) {
    window.addEventListener(ev, function () { unlock(); }, { passive: true });
  });
})();
