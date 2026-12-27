/*
 * lume_midi.h – MIDI out, sent from the audio flow only (the SDK's queue has one writer), sample-exact
 * with vibe_midi_send_at. MELODY: the melody's notes and the played keys on channel 1, each closed after its length
 * (<= 0.5 s; a key at its release if sooner). ALL adds
 * the pad's triad on channel 2 and the drone's root + fifth on channel 3 as held notes.
 *
 * Never a hanging note: what was sent is remembered (m_pad, m_drone, m_mel), and each block the wanted notes are
 * compared with it – only a difference is sent (offs first, then ons), so a chord change sends just its moving note,
 * a switch to ALL sends what sounds at once, ALL -> MELODY (or sleep) closes channels 2-3, and OFF closes everything
 * and adds CC 123 (all notes off) on channels 1-3.
 */
#ifndef LUME_MIDI_H
#define LUME_MIDI_H
#include "vibe.h"

enum { MO_OFF, MO_MELODY, MO_ALL };
#define MEL_SLOTS 8
static int m_mode = MO_MELODY, m_pad[3] = { -1, -1, -1 }, m_drone[2] = { -1, -1 };
static struct { int note, left, key; } m_mel[MEL_SLOTS];   /* notes sounding on channel 1: frames until their off; key:
                                                              the raw key that played it, or 128 + the pad (its
                                                              release closes it too; -1 = a melody note) */

static void m_on(int ch, int note, int vel, int frame) { vibe_midi_send_at((uint8_t)(0x90 | ch), (uint8_t)note, (uint8_t)vel, frame); }
static void m_off(int ch, int note, int frame) { vibe_midi_send_at((uint8_t)(0x80 | ch), (uint8_t)note, 0, frame); }

static void midi_init(void) { for (int s = 0; s < MEL_SLOTS; s++) m_mel[s].note = -1; }

/* held notes on one channel: bring what was sent (sent[]) to what is wanted (want[], -1 = none) */
static void midi_hold(int ch, int *sent, const int *want, int n, int vel, int frame) {
  for (int k = 0; k < n; k++) if (sent[k] >= 0 && sent[k] != want[k]) { m_off(ch, sent[k], frame); sent[k] = -1; }
  for (int k = 0; k < n; k++) if (want[k] >= 0 && sent[k] != want[k]) { m_on(ch, want[k], vel, frame); sent[k] = want[k]; }
}

/* the mode, and the pad / drone notes that should be held now (asleep: none). Called at the block's start and again
   on the frame a chord changes */
static void midi_update(int mode, const int pad[3], const int drone[2], int awake, int frame) {
  static const int NONE[3] = { -1, -1, -1 };
  if (mode == MO_OFF && m_mode != MO_OFF) {
    for (int s = 0; s < MEL_SLOTS; s++) if (m_mel[s].note >= 0) { m_off(0, m_mel[s].note, frame); m_mel[s].note = -1; }
  }
  int all = mode == MO_ALL && awake;
  midi_hold(1, m_pad, all ? pad : NONE, 3, 80, frame);
  midi_hold(2, m_drone, all ? drone : NONE, 2, 70, frame);
  if (mode == MO_OFF && m_mode != MO_OFF)
    for (int ch = 0; ch < 3; ch++) vibe_midi_send_at((uint8_t)(0xB0 | ch), 123, 0, frame);
  m_mode = mode;
}

/* a note on channel 1 (a melody note: key -1, or a played key: its raw key, before OCTAVE), closed after `len` frames;
   the same note still open is closed first */
static void midi_note(int note, float vel, int len, int frame, int key) {
  if (m_mode == MO_OFF) return;
  int s, q = 0;
  for (s = 0; s < MEL_SLOTS; s++) if (m_mel[s].note == note) { m_off(0, note, frame); m_mel[s].note = -1; }
  for (s = 0; s < MEL_SLOTS; s++) if (m_mel[s].note < 0 || m_mel[s].left < m_mel[q].left) { q = s; if (m_mel[s].note < 0) break; }
  if (m_mel[q].note >= 0) m_off(0, m_mel[q].note, frame);   /* all eight open: the one closest to its end goes first */
  int v = (int)(vel * 127 + 0.5f);
  m_on(0, note, v < 1 ? 1 : v > 127 ? 127 : v, frame);
  m_mel[q].note = note; m_mel[q].left = frame + len; m_mel[q].key = key;
}

/* a key released: the note it played on channel 1 closes now, if still open (a note-off never moves
   anything). Matched by the raw key, not the note: OCTAVE may have changed while it was held, and the note the release
   would compute now could be another held key's */
static void midi_key_off(int key, int frame) {
  for (int s = 0; s < MEL_SLOTS; s++)
    if (m_mel[s].note >= 0 && m_mel[s].key == key) { m_off(0, m_mel[s].note, frame); m_mel[s].note = -1; }
}

/* the block's end: melody notes whose time is up are closed on their frame */
static void midi_block_end(int n) {
  for (int s = 0; s < MEL_SLOTS; s++) if (m_mel[s].note >= 0) {
    if (m_mel[s].left < n) { m_off(0, m_mel[s].note, m_mel[s].left); m_mel[s].note = -1; }
    else m_mel[s].left -= n;
  }
}

#endif
