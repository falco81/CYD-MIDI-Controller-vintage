#ifndef MODULE_PRESETS_H
#define MODULE_PRESETS_H

#include "common_definitions.h"

// ---------------------------------------------------------------------------
// Patch databases for the four modules in the user setup.
// Kept compact; only "useful starter patches" rather than full lists.
// Bank Select MSB / LSB / PC for each entry.
// 0xFF means "do not send this CC" (e.g. modules that ignore bank LSB).
// ---------------------------------------------------------------------------

struct ModulePatch {
  const char* name;
  uint8_t msb;
  uint8_t lsb;
  uint8_t pc;
};

enum ModuleId {
  MOD_MT32 = 0,
  MOD_SC55,
  MOD_SC88,
  MOD_MU2000,
  NUM_MODULES
};

static const char* moduleNames[NUM_MODULES] = {
  "MT-32", "SC-55mk2", "SC-88 Pro", "MU2000ex"
};

// MT-32 has 128 internal "Pre" sounds + Memory; uses simple PC, ignores Bank Select.
// We expose the most useful classic timbres.
static const ModulePatch mt32Patches[] = {
  {"AcouPiano1", 0xFF, 0xFF,   0},
  {"AcouPiano2", 0xFF, 0xFF,   1},
  {"E.Piano 1",  0xFF, 0xFF,   4},
  {"E.Piano 2",  0xFF, 0xFF,   5},
  {"Harpsi 1",   0xFF, 0xFF,   6},
  {"Clav 1",     0xFF, 0xFF,   7},
  {"Organ 1",    0xFF, 0xFF,  16},
  {"Organ 2",    0xFF, 0xFF,  17},
  {"Strings 1",  0xFF, 0xFF,  48},
  {"Strings 2",  0xFF, 0xFF,  49},
  {"BrassSec 1", 0xFF, 0xFF,  56},
  {"Trumpet 1",  0xFF, 0xFF,  60},
  {"Sax 1",      0xFF, 0xFF,  64},
  {"Flute 1",    0xFF, 0xFF,  73},
  {"Synth 1",    0xFF, 0xFF,  80},
  {"Lead 1",     0xFF, 0xFF,  84},
};
static const uint8_t mt32PatchCount = sizeof(mt32Patches) / sizeof(mt32Patches[0]);

// SC-55mk2 - GS, uses Bank MSB to select variations. Show GM Capital tones.
static const ModulePatch sc55Patches[] = {
  {"AcGrPiano",  0,   0xFF,   0},
  {"BritePiano", 0,   0xFF,   1},
  {"ElGrPiano",  0,   0xFF,   2},
  {"Rhodes EP",  0,   0xFF,   4},
  {"DX EP",      0,   0xFF,   5},
  {"Harpsi",     0,   0xFF,   6},
  {"DrawOrgan",  0,   0xFF,  16},
  {"PercOrgan",  0,   0xFF,  17},
  {"NylonGtr",   0,   0xFF,  24},
  {"SteelGtr",   0,   0xFF,  25},
  {"JazzGtr",    0,   0xFF,  26},
  {"CleanGtr",   0,   0xFF,  27},
  {"OvDrGtr",    0,   0xFF,  29},
  {"DistGtr",    0,   0xFF,  30},
  {"AcBass",     0,   0xFF,  32},
  {"FingrBass",  0,   0xFF,  33},
  {"PickBass",   0,   0xFF,  34},
  {"FretlsBs",   0,   0xFF,  35},
  {"SlapBass1",  0,   0xFF,  36},
  {"SynBass1",   0,   0xFF,  38},
  {"Strings",    0,   0xFF,  48},
  {"SlowStr",    0,   0xFF,  49},
  {"SynStr1",    0,   0xFF,  50},
  {"ChoirAah",   0,   0xFF,  52},
  {"Trumpet",    0,   0xFF,  56},
  {"Trombone",   0,   0xFF,  57},
  {"BrassSect",  0,   0xFF,  61},
  {"AltoSax",    0,   0xFF,  65},
  {"TenorSax",   0,   0xFF,  66},
  {"Flute",      0,   0xFF,  73},
  {"SquareLd",   0,   0xFF,  80},
  {"SawLead",    0,   0xFF,  81},
  {"Fantasia",   0,   0xFF,  88},
  {"WarmPad",    0,   0xFF,  89},
  {"PolySyn",    0,   0xFF,  90},
  {"BowedGlass", 0,   0xFF,  92},
  {"NewAge",     0,   0xFF,  94},
  {"StdDrumKit", 0,   0xFF,   0},  // ch10
};
static const uint8_t sc55PatchCount = sizeof(sc55Patches) / sizeof(sc55Patches[0]);

// SC-88 Pro - GS, uses MSB for variation banks (8, 9, 16, 24...).
static const ModulePatch sc88Patches[] = {
  {"Piano1",     0,   0xFF,   0},
  {"Piano1w",    8,   0xFF,   0},
  {"PianoTh",    9,   0xFF,   0},
  {"E.Grand",    0,   0xFF,   2},
  {"Stage EP",   0,   0xFF,   4},
  {"DX EP",      0,   0xFF,   5},
  {"DX Hard",    8,   0xFF,   5},
  {"Harpsi 1",   0,   0xFF,   6},
  {"DrawOrg",    0,   0xFF,  16},
  {"60sOrgan",   8,   0xFF,  16},
  {"PercOrg1",   0,   0xFF,  17},
  {"RockOrg",    8,   0xFF,  18},
  {"PipeOrg",    0,   0xFF,  19},
  {"NylonGtr",   0,   0xFF,  24},
  {"SteelGtr",   0,   0xFF,  25},
  {"12StrGtr",   8,   0xFF,  25},
  {"JazzGtr",    0,   0xFF,  26},
  {"CleanGtr",   0,   0xFF,  27},
  {"FunkGtr",    8,   0xFF,  28},
  {"OvDrGtr",    0,   0xFF,  29},
  {"DistGtr",    0,   0xFF,  30},
  {"GtrFeedb",   8,   0xFF,  30},
  {"AcBass",     0,   0xFF,  32},
  {"FingrBs",    0,   0xFF,  33},
  {"PickBass",   0,   0xFF,  34},
  {"Fretless",   0,   0xFF,  35},
  {"SlapBs1",    0,   0xFF,  36},
  {"SynBass1",   0,   0xFF,  38},
  {"SH101 Bs",   8,   0xFF,  39},
  {"Strings1",   0,   0xFF,  48},
  {"OrchStr",    8,   0xFF,  48},
  {"Marcato",    9,   0xFF,  48},
  {"SlowStr",    0,   0xFF,  49},
  {"SynStr1",    0,   0xFF,  50},
  {"JP-8 Str",   8,   0xFF,  50},
  {"ChoirAah",   0,   0xFF,  52},
  {"Trumpet",    0,   0xFF,  56},
  {"FlugelHrn",  8,   0xFF,  56},
  {"Trombone",   0,   0xFF,  57},
  {"FrenchHrn",  0,   0xFF,  60},
  {"BrassSect",  0,   0xFF,  61},
  {"AltoSax",    0,   0xFF,  65},
  {"TenorSax",   0,   0xFF,  66},
  {"Flute",      0,   0xFF,  73},
  {"SquareLd",   0,   0xFF,  80},
  {"MG Square",  8,   0xFF,  80},
  {"SawLead",    0,   0xFF,  81},
  {"OB2 Saw",    8,   0xFF,  81},
  {"Fantasia",   0,   0xFF,  88},
  {"WarmPad",    0,   0xFF,  89},
  {"JP8 Pad",    8,   0xFF,  89},
  {"PolySyn",    0,   0xFF,  90},
  {"NewAge",     0,   0xFF,  94},
  {"StdKit1",    0,   0xFF,   0},
  {"JazzKit",    0,   0xFF,  32},
  {"BrushKit",   0,   0xFF,  40},
  {"OrchKit",    0,   0xFF,  48},
};
static const uint8_t sc88PatchCount = sizeof(sc88Patches) / sizeof(sc88Patches[0]);

// MU2000ex - XG, uses MSB for variation, LSB for sub-bank.
// XG normal voice: MSB=0, LSB=0..varies, drum: MSB=127, LSB=0.
static const ModulePatch mu2000Patches[] = {
  {"GrandPno",   0,   0,     0},
  {"BritePno",   0,   0,     1},
  {"ElGrPno",    0,   0,     2},
  {"HnkyTonk",   0,   0,     3},
  {"E.Piano1",   0,   0,     4},
  {"E.Piano2",   0,   0,     5},
  {"Harpsi",     0,   0,     6},
  {"DrawOrgn",   0,   0,    16},
  {"PercOrgn",   0,   0,    17},
  {"RockOrgn",   0,   0,    18},
  {"ChrchOrg",   0,   0,    19},
  {"NylonGtr",   0,   0,    24},
  {"SteelGtr",   0,   0,    25},
  {"JazzGtr",    0,   0,    26},
  {"CleanGtr",   0,   0,    27},
  {"OvDrGtr",    0,   0,    29},
  {"DistGtr",    0,   0,    30},
  {"AcBass",     0,   0,    32},
  {"FingrBs",    0,   0,    33},
  {"PickBass",   0,   0,    34},
  {"Fretless",   0,   0,    35},
  {"SlapBass",   0,   0,    36},
  {"SynBass1",   0,   0,    38},
  {"Strings1",   0,   0,    48},
  {"Strings2",   0,   0,    49},
  {"SynStr1",    0,   0,    50},
  {"ChoirAah",   0,   0,    52},
  {"Trumpet",    0,   0,    56},
  {"Trombone",   0,   0,    57},
  {"FrenchHn",   0,   0,    60},
  {"BrassSec",   0,   0,    61},
  {"AltoSax",    0,   0,    65},
  {"TenorSax",   0,   0,    66},
  {"Flute",      0,   0,    73},
  {"SquareLd",   0,   0,    80},
  {"SawLead",    0,   0,    81},
  {"Fantasia",   0,   0,    88},
  {"WarmPad",    0,   0,    89},
  {"PolySyn",    0,   0,    90},
  {"NewAge",     0,   0,    94},
  {"StdKit1",    127, 0,     0},
  {"JazzKit",    127, 0,    32},
  {"BrushKit",   127, 0,    40},
  {"AnalgKit",   127, 0,    25},
};
static const uint8_t mu2000PatchCount = sizeof(mu2000Patches) / sizeof(mu2000Patches[0]);

// Lookup helpers
inline const ModulePatch* getModulePatches(uint8_t module, uint8_t* count) {
  switch (module) {
    case MOD_MT32:   *count = mt32PatchCount;   return mt32Patches;
    case MOD_SC55:   *count = sc55PatchCount;   return sc55Patches;
    case MOD_SC88:   *count = sc88PatchCount;   return sc88Patches;
    case MOD_MU2000: *count = mu2000PatchCount; return mu2000Patches;
  }
  *count = 0;
  return nullptr;
}

#endif
