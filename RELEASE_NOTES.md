# Hyperlands 1.1.7

- Hyperlands now runs on the M-VAVE SMK-37 Pro and Elite too, with the same sounds, sequencer and songwriting on 37 keys, pads and faders. It has its own install page: brian-cervino.github.io/hyperlands/smk37/. It runs well on a Pro. Have an Elite? Try it and tell us how it goes.
- Jump to any section and it plays from its start. Hold HOME and press lower keys 9-16, with or without an arrangement. Before, a section that wasn't in ARRANGE could repeat the one you were in or start partway through. Press the key again before it starts to call it off.
- Start a song from any section. While it's stopped, hold HOME, press the section's key, then PLAY.
- LOOP lets go cleanly. The song carries on from where it is instead of jumping back to section A. LOOP also turns off when you load a song or a beat, start a NEW SEQ or clear the song, so a new song can't get stuck on its first bar.
- Change songs on two devices at once. Turn on LINK in GLO > CLOCK on both, and the FM-1 loads the same song number as the device it follows. The FM-1 hears song changes through its MIDI IN jack, not over USB.
- Tighter sync with other gear. The FM-1's clock now starts right on the first beat, and the tempo it follows no longer wavers.
- Heavy songs should drop out less. The FM-1's two processor cores now share the tracks by how long each one really takes, so two demanding sounds are less likely to land on the same core.
- Cleaner screens. Chord names in SEQ no longer run into the section name.
- Your saved songs and sounds work as before. The install page backs them up first.

# Hyperlands 1.1.6

- See everything in black and white. Turn on B & W in GLO > SCREEN and every page and world is drawn in white on black. It's off to start with, and the FM-1 remembers your choice. Muted tracks in ARRANGE get a white box instead of a red one.
- Super Saw sounds stay the way you saved them. When you loaded a song or one of your own sounds, 27 of the 32 Super Saw sounds lost some of their tuning, bass or treble settings. WALL OF SYNTH and FUTURE ANTHEM, for example, lost their lower octave. Your saved songs should sound right again as soon as you load them. If one still sounds thin, it was probably loaded and saved again on an older version: choose its sound again in PRESETS, then save.
- Screen and key light settings are easier to find. GLO now has a SCREEN page (black and white, animation, sleep and wake) and a LEDS page (how the keys light, and the scale shown on them).
- Your saved songs and sounds work as before. The install page backs them up first.

# Hyperlands 1.1.5

- Should fix random crashes with a red screen. Hyperlands now sets the chip's supply voltage to the level M-VAVE's own firmware uses. Before, it ran on the lower level the FM-1 starts with, which seems to be too low for some units when both processor cores are busy. We can't promise it cures every crash, so please update and tell us if you still see one. If you turned 2ND CORE off because of crashes, you can turn it back on in GLO > SYSTEM.
- If it does crash, the details are easier to send. The red screen labels its numbers, and after the restart GLO > INFO shows them until you switch the FM-1 off. Take a photo of either. KNOB 3 goes back to the usual INFO page, which now shows the supply voltage too.
- Clear an arrangement quickly. In ARRANGE, upper key 2 deletes a row, and on END it deletes the last one, so keep pressing to clear them all. The page now tells you which keys copy and delete.
- Removed sections stay out of your song. Before, a section you set to UNUSED kept its rows in ARRANGE and each one still played for a bar. Now they go when you move on. Older songs with rows like that are tidied up when you load them.
- See every track in ARRANGE. Each row shows 1 2 3 4, with a red box around any track that's muted.
- Your saved songs and sounds work as before. The install page backs them up first.

# Hyperlands 1.1.4

- Record a part by playing it. In SEQ on a synth track, press PLAY while it says WRITE and play along: your notes now go in where you play them, and held notes stay held. Before, they all went into the red cursor step. With the song stopped, WRITE works as before.
- See what you're recording. The screen follows the song while you play, so you no longer record into a bar you can't see. SEQ shows REC in red while REC is on.
- REC goes with you. Choose another track while recording and it records there. Before, it stayed on the track you started on.
- Try drums over a beat without changing it. On a drum track in SEQ, tap SEL for PLAY: every key plays its drum and no steps change. Before, the lower keys were silent and added steps.
- If the FM-1 ever crashes, the red screen now says HYPERLANDS CRASH. A photo of its numbers helps us fix it.
- Your saved songs and sounds work as before. The install page backs them up first.

# Hyperlands 1.1.3

- Accent one drum and leave the rest alone. On a drum track, ACC, RL, % and VELOCITY now change only the drum you picked. The others on that step stay as they are, so a hat can roll over a plain kick. Live recording keeps each drum's own velocity too.
- The drives stay loud and bright. SOFT, HARD, FOLD and FUZZ used to pull a track's volume down and dull it. They now keep its level and its highs, and CRUSH is brighter. Saved songs that use a drive will sound louder and brighter, so you may want to rebalance them.
- Every kit has its own CLAVE, RIM and COWBELL. They're on the top keys of the drum keyboard. In SEQ, turn BANK to KEYS 25-27 for RIM and COWBELL. CLAVE is the last drum of the bank before.
- Two drum tracks no longer get in each other's way. Each has its own room and echo, so both sound right when they play together.
- Heavy effects count towards the FM-1's limit now, so a busy song with several effects up is less likely to crackle.
- Fixed live recording past bar 16, where a note could play twice or land on the wrong step.
- The web sequencer shows all 27 drums. Click a drum's name to see how hard it plays each time, then click a bar to change that hit alone.
- Your saved songs and sounds work as before. The install page backs them up first. If you open a song with the new drum settings on an older version, those drums play plain.

# Hyperlands 1.1.2

- Clear one bar without losing the rest. Long-press REC and turn KNOB 4 to BAR or TRACK. What would go turns red, OCT+ clears it, and OCT- brings it back.
- Undo there now brings back the whole track. Before, OCT- only brought back the first 4 bars of a track you had cleared.
- The REC page stays open while you play. Its keys play notes now, so no key can clear a track by accident. REC again closes it.
- Turning a knob no longer changes a hidden setting of your sound. Before, turning DELAY could now and then change the tone too. If a sound in a saved song seems off, pick it again in PRESETS.
- 8 KB more room in flash.
- Your saved songs and sounds work as before. The install page backs them up first.

# Hyperlands 1.1.1

- Hyperlands now has its own firmware number, FM-1_4857, so installers and The Firmware Hub can tell it apart from other firmwares. The FM-1 reports this number from now on, whatever the version.
- The install page tells you clearly what happened. After a backup you see the file's name, and before a restore you see which songs are in the file. If another firmware is on your FM-1, the page asks before it installs over it.
- 17 KB more room in flash for what comes next.
- SONG PUT BACK now shows only when an undone song really came back.
- Your saved songs and sounds work as before. The install page backs them up first.

# Hyperlands 1.1

- Write a whole song on a big screen. The new sequencer is a web page with all four tracks, a piano roll, a drum grid and your song laid out section by section. It plays Hyperlands' own sounds in your browser, so you can write without your FM-1 connected and save the song to it later. Open it at brian-cervino.github.io/hyperlands/webapp/sequencer/. Saving straight to the FM-1 needs Chrome or Edge.
- Start a song there from scratch, from a built-in pattern, from a song on your FM-1, or from a MIDI file. Save it to a song slot, a song file or MIDI.
- LFOs reach further. DEST now goes past PITCH, FILTER and VOLUME to PAN, DRIVE, CHORUS, DELAY, REVERB and the sound's own knobs, such as PWM on JUNO or SPREAD on SUPERSAW. You only see what works on the sound you're playing.
- Let your notes move the sound. Tap LFO until NOTES shows: louder notes can open the filter, higher keys can get more delay, or every note can land somewhere else in the stereo field. It works on drums too.
- DEPTH now does its job on every PROPHET sound. On 57 of them it did almost nothing until you moved the mod wheel.
- The LFO picture moves at the speed you set with RATE.
- In the web editor, the Songs tab can open a song on your FM-1. The new LFO and NOTES controls are there too.
- Your saved songs and sounds work as before. The install page backs them up first.

# Hyperlands 1.0.9

- Give each drum its own effects. On a drum track, tap FX twice and play a drum's key: that drum gets its own chorus, delay, reverb and share of the track's effect. Distort the snare and keep the hats clean.
- Switch every circuit bend at once. PERFORM's new CIRCUIT key turns them all off and back on. Hold it to put the selected track's circuit on all four tracks. It takes the place of CLICK, which is still under a long press of REC and in GLO.
- Every song starts clean. A pattern always loads the way it was made, with its drums on track 4 and nothing left over from the last song: not the mix, EQ, effects, key, chords, arpeggiator or swing. HOLD, mutes, solos and the OCT shift end when you load any song. NEW SEQ keeps your sounds and tempo.
- Loading over changes you haven't saved now asks first. SAVE keeps them as a song, HOME lets them go, and any other button takes you back.
- Shorten a song, then lengthen it again, and its bars come back. Saving keeps only the bars you can see.
- LFOs that keep moving. Tap LFO again for START, SPEED, FADE IN and RANGE. Set START to FLOW and the LFO runs on instead of starting over with each note.
- In the song view, the keys play the selected track, and KNOB 1 starts at the song you're on.
- PRESETS, ALGORITHM and SELECT show their new name with the first click.
- Cleaner sound: less hiss with WIDTH up, smoother vibrato, and SUPERSAW follows fine pitch changes when OSC SHIFT is on.
- Fixed a memory bug that could happen when a note was written just as the song got shorter. If the firmware ever crashes while you play, it now tries to bring your song back when it restarts. That part is new and has only been tested on a computer, so keep saving as you go.
- Your saved songs and sounds work as before. The install page backs them up first.

# Hyperlands 1.0.8

- Turning ALGORITHM while PERFORM holds a loop leaves the loop whole. It used to erase part of it.
- Hyperlands opens only its own songs and sounds. If your FM-1 also holds music from another firmware built on Hyperlands, SAVE asks before erasing it. It offers KEEP first, and nothing is erased until you choose ERASE.
- The install page saves that firmware's songs and sounds to your computer before it installs Hyperlands.
- A backup goes back only onto the firmware it came from, so a song never opens with the wrong sounds.
- Updating from an earlier Hyperlands? Your songs, sounds and backup files work as before.

# Hyperlands 1.0.7

- Edit your sounds on a big screen. The new sound editor is a web page that shows every setting of a sound at once: move a slider and hear it on the FM-1 while your song plays, or turn a knob and watch the slider follow. Compare your change with the original, then save it to the FM-1. Open it at brian-cervino.github.io/hyperlands/webapp/editor/ in Chrome or Edge.
- Save sounds as files, to keep or to share. Rename, move and delete your saved sounds from the editor too. The setlist, song files and MIDI import and export are now on its Songs tab.
- Three new drum kits, each with its own six signature sounds. BODY is hard, dry EBM. ITALO is bright 80s disco. WITCH is slow and heavy. The EBM, ITALO and WITCH patterns now start with them.
- The kits made for these genres come first when you turn PRESETS. Songs you've saved keep their kits.
- Room for 128 of your own sounds, up from 32. The ones you've saved stay where they are.
- After you save a sound, the track stays on it, so the song you save next uses your version. Saved sounds show in the colour of their kind: a pad you saved is green, like every pad.
- A simpler install page, with a progress bar and one backup file for your songs and sounds.

# Hyperlands 1.0.6

- Many more notes at once. The four tracks used to share 8 voices, so long pads and busy drums cut each other off. Now the FM-1 plays as many as its processor has room for: chords ring out, tails finish, and drums play over them. Your songs need no changes.
- When a song does reach the limit, the oldest fading notes go first. A track's lowest held note and its mono lead are kept.
- Keep GLO SYSTEM 2ND CORE on, the default, for the most notes. With it off, busy songs have about half the room.
- Stopping, or changing a sound, no longer brings back notes that were already fading out.
- GLO INFO shows how much of the voice budget your song uses, next to VOICES. KNOB 2 there measures what one voice of each engine costs.

# Hyperlands 1.0.5

- On SEQ, a synth track's keys light up with the notes as they play, as they do on HOME. When stopped, they show the notes in the cursor step.
- Notes you record live now light up when you move the cursor onto their step, even if you stopped with PLAY and REC is still armed.
- Recording drums live makes the last drum you played the chosen drum, so its hits light on the keys straight away.
- Record the FM-1 straight into your computer: it now appears as an audio input on a Mac. GLO SYSTEM SERIAL, a USB port for developers, is now off by default; while it was on, macOS hid the audio input.
- Your computer now lists the FM-1 as Hyperlands FM-1.

# Hyperlands 1.0.4

- Bigger sounds. Leads, anthems, pads, stabs, plucks, choirs, dream sounds and drones are brighter and wider, with more detune, a little more movement in pitch, and more chorus, delay and reverb.
- Basses get more bite and grit, with their low end kept in the centre. SUB basses stay clean and steady.
- This covers every synth engine: PROPHET, JUNO, SUPERSAW, FMINI, OBERVAVE, MONO and FM6. 26 sounds that already sat right keep their earlier tone.
- The library's levels are rebalanced, so switching sounds keeps the volume even.

# Hyperlands 1.0.3

- Every synth now edits the same way. ENV is the volume envelope on every synth: ATTACK, DECAY, SUSTAIN, RELEASE. EDIT turns through the same four pages on PROPHET, SUPERSAW, JUNO, FMINI and OBERVAVE: OSC, FILTER, FILTER ENV and VOICE. Long-press EDIT to go straight to FILTER ENV.
- More of each sound is in reach: the filter envelope's RELEASE, GLIDE and MODE on every synth, PROPHET's SYNC and KEY TRACK, SUPERSAW's second oscillator, and JUNO's POLARITY, KEY TRACK, RANGE and VCA. On PROPHET, A/B MIX now sits beside OSC B, so the second oscillator is easy to find.
- Every button press now counts. HOME, EDIT, SEL, GLO and SAVE sometimes ignored a tap.
- Notes left from a synth part on a track you switch to drums can now be removed.
- SEL in a drum track's SEQ switches between WRITE and PLAY, as it does on synth tracks.
- Keys latched with SEL HOLD stay lit.
- Holding SEQ and pressing PLAY keeps you on the screen you were on.
- Larger text on the CHORD page.
- The GUIDE and the Field Guide say "long press" for the half-second press that opens a button's second view.

# Hyperlands 1.0.2

- The drum kits now sit in the mix with the synths. ANALOG 80, RHYTHM 78, ELECTRO 09, NEON 84, COLD MACHINE, GLITCH POP, MICRO CUTS, INDUSTRIAL and ACOUSTIC played 4 to 9 dB louder than a synth part at the default VOLUME, which buried basses and pads. They now match DRUM KIT, DEEP KIT, TIGHT KIT, PERC KIT and SK-ONE. Songs you made with these kits will have quieter drums: turn the drum track's VOLUME up if you want them as they were.

# Hyperlands 1.0.1

- A fresh start now opens with four sounds ready to play: EBM SEQ, HOLLOW PAD, SYNC SWEEP and the COLD MACHINE kit, at 120 BPM.
- Coming from Felucca: Hyperlands no longer reopens Felucca's last song at power-on. That song's sounds aren't part of Hyperlands, so tracks came up silent and its tempo carried over.

# Hyperlands 1.0

The first release of Hyperlands: industrial, EBM and synthpop firmware for the M-VAVE FM-1.

## Sounds designed for your world

- 200 sounds in 14 banks, from driving and distorted basses to anthem leads, choirs, harsh noise and drones.
- 10 drum kits, from a lo-fi 80s sampling-keyboard kit and classic analog drum machines to COLD MACHINE and INDUSTRIAL. Every key of a drum track plays its own drum, with kit-specific hats and cymbals and six signature sounds per kit.
- 15 circuit bend algorithms, one per track, set with ALGORITHM and the CIRCUIT knob.
- Stereo width that spreads chords and stacks across the speakers while the bass stays centred.

## Get ideas out fast

- 10 genre-inspired patterns (EBM, DARKWAVE, SYNTHPOP, INDUSTRL, GATED80S, ECLASH, COLDWAVE, ITALO, POSTPUNK, WITCH), each loading its kit, a matching bass, pad and lead, its tempo and its world. Four SK rhythms too.
- A piano-roll sequencer for synth tracks (up to 4 notes a step, ties, slides, accents, ratchets and chance) and a 16-step drum grid.
- Live recording, HOLD for drones and chords, and an arpeggiator and chord mode on synth tracks.

## From sequences to songs to sets

- Sequences up to 64 bars, with up to eight named sections.
- Arrangements of up to 32 rows, with repeats, per-row mutes and drum fills.
- NEXT SONG at the end of a song loads and plays the next one, so a whole set plays through.
- PERFORM (hold HOME): mutes, solos, filter sweeps, section jumps, LOOP, REPEAT and fills while the music plays.

## Also in 1.0

- Worlds: five animated home screens that react to every track, or a plain track view.
- 32 song slots, with backup, setlist ordering, MIDI export and MIDI import on the installer page.
- GLO › GUIDE: a quick reference on the FM-1 for the screen you came from.
- MIDI clock in and out, notes out, and MIDI LEARN.

## Install

Open the [Hyperlands installer](https://brian-cervino.github.io/hyperlands/webapp/installer/) in Chrome or Edge, connect the FM-1 by USB and press Install. To go back, **Return to official firmware** on the same page backs up your music first, then installs M-VAVE's firmware from the file you download from M-VAVE.

## Good to know

- Chorus, delay and reverb are shared by the four tracks; each track sets how much it sends and has its own drive, mod or pulse effect.
- Felucca's web editor, sample playback and sampling are not part of Hyperlands.
- Very busy songs can push the processor. The second core (GLO › SYSTEM › 2ND CORE, on by default) shares the work; GLO › INFO shows the load.
- MIDI import places notes on 1/16 steps, up to 4 at once and 64 bars.

## Thanks

Hyperlands is built on Felucca by Leo Kuroshita (Hügelton Instruments), with synth engines from Guru-600, FM-106, M-vance, FMini-1, MONODRONE and OberVave. See [README.md](README.md) for full credits.
