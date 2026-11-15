// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 the SoundCompas contributors. See LICENSE.
#include "GMNames.h"

namespace sc
{
const char* gmProgramName (int p)
{
    static const char* names[128] = {
        "Acoustic Grand Piano", "Bright Acoustic Piano", "Electric Grand Piano", "Honky-tonk Piano", "Electric Piano 1",
        "Electric Piano 2", "Harpsichord", "Clavi", "Celesta", "Glockenspiel", "Music Box", "Vibraphone", "Marimba",
        "Xylophone", "Tubular Bells", "Dulcimer", "Drawbar Organ", "Percussive Organ", "Rock Organ", "Church Organ",
        "Reed Organ", "Accordion", "Harmonica", "Tango Accordion", "Nylon Guitar", "Steel Guitar", "Jazz Guitar",
        "Clean Guitar", "Muted Guitar", "Overdriven Guitar", "Distortion Guitar", "Guitar Harmonics", "Acoustic Bass",
        "Finger Bass", "Pick Bass", "Fretless Bass", "Slap Bass 1", "Slap Bass 2", "Synth Bass 1", "Synth Bass 2",
        "Violin", "Viola", "Cello", "Contrabass", "Tremolo Strings", "Pizzicato Strings", "Orchestral Harp", "Timpani",
        "String Ensemble 1", "String Ensemble 2", "Synth Strings 1", "Synth Strings 2", "Choir Aahs", "Voice Oohs",
        "Synth Voice", "Orchestra Hit", "Trumpet", "Trombone", "Tuba", "Muted Trumpet", "French Horn", "Brass Section",
        "Synth Brass 1", "Synth Brass 2", "Soprano Sax", "Alto Sax", "Tenor Sax", "Baritone Sax", "Oboe", "English Horn",
        "Bassoon", "Clarinet", "Piccolo", "Flute", "Recorder", "Pan Flute", "Blown Bottle", "Shakuhachi", "Whistle",
        "Ocarina", "Square Lead", "Saw Lead", "Calliope Lead", "Chiff Lead", "Charang Lead", "Voice Lead", "Fifths Lead",
        "Bass & Lead", "New Age Pad", "Warm Pad", "Polysynth Pad", "Choir Pad", "Bowed Pad", "Metallic Pad", "Halo Pad",
        "Sweep Pad", "Rain FX", "Soundtrack FX", "Crystal FX", "Atmosphere FX", "Brightness FX", "Goblins FX",
        "Echoes FX", "Sci-fi FX", "Sitar", "Banjo", "Shamisen", "Koto", "Kalimba", "Bagpipe", "Fiddle", "Shanai",
        "Tinkle Bell", "Agogo", "Steel Drums", "Woodblock", "Taiko Drum", "Melodic Tom", "Synth Drum", "Reverse Cymbal",
        "Guitar Fret Noise", "Breath Noise", "Seashore", "Bird Tweet", "Telephone Ring", "Helicopter", "Applause", "Gunshot"
    };
    return names[p & 127];
}

const char* gsDrumSetName (int p)
{
    switch (p)
    {
        case 0: return "STANDARD";
        case 1: return "STANDARD 2";
        case 2: return "STANDARD L/R";
        case 8: return "ROOM";
        case 16: return "POWER";
        case 24: return "ELECTRONIC";
        case 25: return "TR-808";
        case 26: return "DANCE";
        case 27: return "CR-78";
        case 28: return "TR-606";
        case 29: return "TR-707";
        case 30: return "TR-909";
        case 32: return "JAZZ";
        case 40: return "BRUSH";
        case 48: return "ORCHESTRA";
        case 49: return "ETHNIC";
        case 50: return "KICK & SNARE";
        case 52: return "ASIA";
        case 53: return "CYMBAL&CLAPS";
        case 56: return "SFX";
        case 57: return "RHYTHM FX";
        case 58: return "RHYTHM FX 2";
        case 127: return "CM-64/32";
        default: return nullptr;
    }
}

const char* toneMapName (int lsb)
{
    switch (lsb)
    {
        case 1: return "SC-55";
        case 2: return "SC-88";
        case 3: return "SC-88Pro";
        case 4: return "SC-8850";
        default: return "NATIVE";
    }
}
} // namespace sc
