/* The Mega Drive sounds: tones from Mega Synthesis (YM2612 tones from Mega Drive games, made for Sonicware's
 * Liven synths), picked and named for FMLOOP. Made by tools/megasyn.py from tools/megasyn.json: do not edit.
 * Each is FL_OPN_BYTES: the algorithm, the feedback, then each operator's MUL x2, DT+3, TL, AR, D1R, D2R, RR,
 * SL, KS. The sounds go at the end of their lists (fl_engine.c), where a song finds them by place. */

static const uint8_t OPN_B0[FL_OPN_BYTES] = {5, 7, 2, 3, 21, 20, 15, 7, 5, 2, 2, 2, 3, 18, 25, 13, 4, 10, 1, 0, 2, 3, 18, 25, 13, 4, 10, 1, 0, 2, 3, 18, 25, 13, 4, 10, 1, 0};   /* Mega Man/The Wily Wars - Wily's Tower - Boss Theme/TWW.1.syx */
static const uint8_t OPN_B1[FL_OPN_BYTES] = {2, 7, 12, 3, 76, 31, 25, 1, 2, 2, 0, 6, 0, 26, 31, 16, 1, 2, 13, 1, 2, 3, 37, 31, 4, 2, 2, 12, 1, 2, 3, 23, 31, 10, 0, 3, 15, 1};   /* Castlevania Bloodlines/10 - Beginning (Classic Tune 1)/BCT.1.syx */
static const uint8_t OPN_B2[FL_OPN_BYTES] = {4, 3, 12, 3, 7, 25, 25, 13, 8, 1, 0, 2, 6, 33, 20, 20, 6, 5, 1, 0, 4, 3, 0, 31, 25, 13, 8, 3, 0, 2, 2, 30, 31, 31, 9, 4, 0, 0};   /* Rockman X3/01 - Title Theme/T_T.5.syx */
static const uint8_t OPN_B3[FL_OPN_BYTES] = {4, 7, 4, 0, 22, 25, 21, 6, 8, 1, 0, 6, 6, 19, 31, 22, 6, 8, 0, 0, 6, 6, 14, 25, 21, 6, 8, 1, 0, 28, 0, 17, 31, 22, 6, 7, 0, 0};   /* Gunstar Heroes/Empire - The Final Assault/ETF.3.syx */
static const uint8_t OPN_B4[FL_OPN_BYTES] = {6, 2, 18, 4, 16, 22, 12, 12, 15, 7, 1, 14, 3, 26, 26, 11, 11, 15, 3, 2, 4, 2, 25, 26, 13, 14, 15, 5, 0, 2, 3, 15, 25, 13, 13, 15, 5, 1};   /* Phantasy Star IV/Field Motavia/F_M.2.syx */
static const uint8_t OPN_B5[FL_OPN_BYTES] = {0, 6, 8, 6, 29, 11, 1, 1, 5, 1, 0, 8, 3, 29, 11, 1, 1, 5, 1, 0, 2, 3, 26, 11, 1, 1, 5, 1, 0, 2, 3, 19, 31, 0, 0, 6, 0, 0};   /* Thunder Force IV/33 - Stand Up Against Myself (Staff Roll)/SUA.7.syx */
static const uint8_t OPN_B6[FL_OPN_BYTES] = {0, 7, 6, 1, 30, 26, 8, 5, 7, 2, 3, 8, 1, 30, 29, 5, 4, 4, 1, 3, 2, 1, 30, 28, 4, 2, 6, 3, 3, 2, 1, 27, 31, 10, 3, 5, 1, 3};   /* Revenge of Shinobi/Opening/OPE.3.syx */
static const uint8_t OPN_B7[FL_OPN_BYTES] = {6, 6, 4, 6, 20, 7, 1, 21, 8, 4, 0, 6, 2, 17, 26, 1, 15, 8, 3, 0, 4, 3, 19, 26, 1, 12, 8, 3, 0, 2, 5, 19, 26, 1, 15, 8, 3, 2};   /* Batman/Revenge of the Joker - 08 - Stage 4 ~Snowy Night~/ROT.6.syx */
static const uint8_t OPN_B8[FL_OPN_BYTES] = {2, 7, 2, 0, 37, 31, 4, 0, 5, 1, 1, 24, 3, 47, 31, 9, 1, 2, 1, 1, 6, 6, 37, 31, 4, 3, 6, 1, 1, 2, 3, 10, 31, 10, 5, 8, 2, 1};   /* Streets of Rage 2/Beta - Walking Bottom/BWB.9.syx */
static const uint8_t OPN_B9[FL_OPN_BYTES] = {2, 6, 2, 0, 35, 31, 5, 2, 1, 1, 1, 26, 3, 45, 25, 5, 2, 1, 1, 2, 6, 6, 38, 31, 5, 2, 1, 1, 1, 2, 3, 15, 20, 7, 2, 2, 7, 2};   /* Sonic the Hedgehog 2/07 - Aquatic Ruin Zone/ARZ.4.syx */
static const uint8_t OPN_B10[FL_OPN_BYTES] = {4, 7, 1, 3, 0, 31, 0, 0, 0, 0, 0, 1, 3, 23, 31, 22, 0, 10, 15, 0, 1, 3, 10, 28, 15, 4, 10, 15, 0, 1, 3, 12, 23, 16, 22, 12, 9, 0};   /* Batman/02 - Introduction (VGM rip, the game's own registers) */
static const uint8_t OPN_B11[FL_OPN_BYTES] = {0, 4, 4, 0, 32, 31, 16, 15, 0, 5, 2, 2, 6, 43, 24, 10, 8, 0, 5, 3, 1, 3, 20, 28, 4, 8, 0, 11, 3, 1, 3, 4, 31, 4, 8, 6, 11, 3};   /* Shinobi III/25 - Ground Zero (VGM rip, the game's own registers) */
static const uint8_t OPN_B12[FL_OPN_BYTES] = {0, 3, 14, 6, 42, 30, 13, 0, 6, 3, 2, 1, 6, 34, 28, 8, 0, 6, 3, 3, 1, 6, 16, 28, 4, 3, 6, 3, 0, 2, 6, 17, 28, 1, 5, 6, 2, 2};   /* Sparkster/07 - Stage 1-1, 1-3 (VGM rip, the game's own registers) */
static const uint8_t OPN_B13[FL_OPN_BYTES] = {3, 7, 2, 6, 20, 31, 4, 15, 7, 0, 3, 2, 3, 25, 31, 12, 11, 7, 0, 2, 1, 0, 39, 31, 14, 13, 7, 0, 1, 2, 6, 7, 31, 8, 5, 7, 0, 2};   /* Ristar - The Shooting Star/03 - Round 1-1 - Shooting Ristar (VGM rip, the game's own registers) */
static const uint8_t OPN_C0[FL_OPN_BYTES] = {2, 7, 2, 3, 29, 25, 10, 0, 5, 1, 1, 10, 3, 15, 25, 11, 0, 8, 5, 1, 2, 6, 48, 28, 13, 0, 7, 2, 1, 2, 3, 10, 14, 4, 0, 6, 0, 1};   /* Streets of Rage 2/Back to the Industry/BTT.2.syx */
static const uint8_t OPN_C1[FL_OPN_BYTES] = {2, 3, 4, 3, 18, 31, 22, 7, 8, 12, 3, 2, 2, 35, 26, 17, 16, 8, 15, 1, 2, 3, 21, 31, 9, 0, 8, 15, 1, 2, 3, 10, 31, 10, 23, 12, 5, 1};   /* Shinobi III/06 - Shinobi Walk/S_W.1.syx */
static const uint8_t OPN_C2[FL_OPN_BYTES] = {3, 7, 10, 0, 30, 20, 2, 2, 11, 2, 0, 8, 3, 40, 15, 10, 2, 9, 2, 0, 4, 6, 46, 20, 2, 2, 9, 2, 0, 2, 3, 24, 8, 6, 7, 13, 2, 0};   /* Batman/03 - Stage 1 ~Gotham City Streets 1~/SGC.8.syx */
static const uint8_t OPN_C3[FL_OPN_BYTES] = {2, 7, 2, 3, 24, 14, 14, 0, 15, 1, 2, 14, 3, 78, 14, 14, 0, 15, 15, 2, 2, 3, 22, 13, 14, 0, 15, 1, 2, 2, 3, 18, 19, 3, 0, 15, 0, 1};   /* Sonic the Hedgehog 2/08 - Casino Night Zone/CNZ.2.syx */
static const uint8_t OPN_C4[FL_OPN_BYTES] = {7, 0, 12, 3, 32, 28, 14, 0, 7, 15, 0, 24, 3, 44, 28, 14, 0, 7, 15, 0, 4, 3, 27, 28, 11, 0, 5, 15, 0, 2, 3, 27, 28, 11, 0, 6, 15, 0};   /* Castlevania Bloodlines/09 - The Discolored Wall (Stage 3)/TDW.1.syx */
static const uint8_t OPN_C5[FL_OPN_BYTES] = {5, 7, 2, 3, 28, 20, 8, 3, 8, 3, 0, 2, 3, 20, 23, 31, 0, 5, 0, 0, 2, 3, 20, 23, 31, 0, 5, 0, 0, 2, 3, 20, 23, 31, 0, 5, 0, 0};   /* Sparkster/Normal Ending/N_E.1.syx */
static const uint8_t OPN_C6[FL_OPN_BYTES] = {2, 7, 2, 3, 30, 14, 14, 0, 15, 0, 2, 4, 3, 32, 14, 14, 0, 15, 0, 2, 2, 3, 38, 13, 14, 0, 15, 0, 2, 4, 3, 14, 9, 22, 0, 15, 0, 2};   /* Sonic the Hedgehog 2/14 - Wing Fortress Zone/WFZ.5.syx */
static const uint8_t OPN_C7[FL_OPN_BYTES] = {4, 0, 14, 5, 38, 23, 5, 3, 8, 2, 1, 2, 3, 18, 23, 5, 3, 8, 2, 1, 20, 5, 32, 21, 9, 6, 8, 2, 0, 4, 5, 18, 21, 9, 6, 8, 2, 0};   /* Ristar/Round 1-2 - Dancing Leaves/RDL.7.syx */
static const uint8_t OPN_C8[FL_OPN_BYTES] = {2, 7, 10, 6, 25, 19, 12, 8, 5, 8, 0, 14, 2, 21, 23, 15, 8, 5, 8, 0, 6, 6, 30, 19, 12, 8, 5, 8, 0, 4, 2, 17, 19, 7, 8, 5, 4, 0};   /* Thunder Force IV/04 - Fighting Back (Stage 1A)/FBS.15.syx */
static const uint8_t OPN_C9[FL_OPN_BYTES] = {0, 7, 6, 0, 30, 31, 7, 3, 3, 2, 3, 6, 3, 30, 31, 5, 3, 3, 1, 3, 4, 3, 30, 31, 5, 3, 5, 2, 3, 2, 6, 16, 31, 10, 3, 7, 2, 3};   /* Shinobi III/10 - Wabi/WAB.1.syx */
static const uint8_t OPN_L0[FL_OPN_BYTES] = {6, 5, 2, 3, 13, 31, 9, 31, 8, 15, 1, 4, 0, 20, 31, 5, 0, 8, 5, 0, 2, 5, 22, 31, 2, 5, 8, 2, 0, 8, 2, 22, 31, 15, 21, 8, 0, 0};   /* Batman/Revenge of the Joker - 02 - Demo BGM/ROT.5.syx */
static const uint8_t OPN_L1[FL_OPN_BYTES] = {1, 1, 14, 4, 32, 16, 15, 5, 15, 1, 1, 10, 4, 32, 19, 10, 7, 15, 1, 0, 4, 4, 23, 19, 10, 8, 15, 1, 0, 2, 4, 20, 18, 10, 6, 15, 1, 0};   /* Phantasy Star IV/PS1 Dungeon Arrange 2/PDA.4.syx */
static const uint8_t OPN_L2[FL_OPN_BYTES] = {2, 7, 4, 6, 30, 31, 0, 0, 3, 0, 0, 2, 0, 30, 31, 0, 0, 3, 0, 0, 4, 0, 20, 31, 0, 0, 3, 0, 0, 2, 3, 18, 31, 0, 1, 7, 0, 0};   /* Revenge of Shinobi/Long Distance/L_D.2.syx */
static const uint8_t OPN_L3[FL_OPN_BYTES] = {7, 6, 20, 0, 59, 27, 10, 7, 5, 1, 0, 4, 5, 37, 18, 13, 0, 7, 0, 0, 2, 1, 37, 18, 6, 2, 5, 0, 0, 2, 5, 37, 18, 10, 2, 5, 0, 0};   /* Castlevania Bloodlines/01 - Konami Logo/K_L.2.syx */
static const uint8_t OPN_L4[FL_OPN_BYTES] = {4, 7, 2, 3, 15, 31, 13, 15, 9, 0, 0, 2, 3, 14, 31, 0, 11, 9, 15, 0, 2, 3, 31, 31, 0, 10, 9, 15, 0, 2, 3, 14, 31, 2, 11, 9, 15, 0};   /* Ristar/Ending 1 - Star Humming/ESH.5.syx */
static const uint8_t OPN_L5[FL_OPN_BYTES] = {4, 5, 2, 0, 30, 31, 0, 0, 15, 0, 0, 4, 0, 19, 31, 0, 0, 15, 0, 0, 6, 6, 35, 31, 0, 0, 15, 0, 0, 6, 6, 21, 31, 0, 0, 15, 0, 0};   /* Sonic the Hedgehog 2/22 - Invincibility/INV.2.syx */
static const uint8_t OPN_L6[FL_OPN_BYTES] = {2, 7, 2, 6, 23, 13, 14, 0, 3, 1, 2, 14, 6, 40, 13, 14, 0, 10, 15, 2, 2, 6, 38, 14, 14, 0, 3, 1, 2, 2, 6, 13, 19, 3, 0, 10, 0, 1};   /* Streets of Rage 2/Beta - Walking Bottom/BWB.2.syx */
static const uint8_t OPN_L7[FL_OPN_BYTES] = {3, 5, 6, 2, 28, 19, 11, 4, 7, 2, 0, 2, 2, 28, 15, 7, 4, 7, 1, 0, 10, 6, 32, 23, 11, 8, 7, 2, 0, 2, 6, 20, 23, 9, 2, 7, 1, 0};   /* Thunder Force IV/41 - Omake 3/OMA.7.syx */
static const uint8_t OPN_L8[FL_OPN_BYTES] = {6, 6, 2, 0, 14, 28, 5, 1, 7, 0, 0, 6, 6, 11, 12, 15, 1, 7, 0, 2, 2, 6, 11, 28, 5, 1, 7, 0, 0, 2, 0, 34, 12, 15, 1, 7, 0, 2};   /* Gunstar Heroes/Stairs Too High/STH.10.syx */
static const uint8_t OPN_L9[FL_OPN_BYTES] = {2, 7, 2, 3, 24, 13, 9, 1, 2, 5, 2, 2, 3, 34, 7, 0, 2, 2, 0, 0, 2, 3, 24, 7, 0, 2, 2, 0, 0, 4, 3, 18, 18, 3, 0, 8, 2, 1};   /* Shinobi III/02 - Ninja Soul/N_S.2.syx */

#define FL_MEGASYN_BASSES \
    {.name = "WILY BASS", .wa = W_OPN, .opn = OPN_B0, .ratio = 1, .sus = 1, .fb = 2.0f, .vib_rate = 5.8f, .slide = SLIDE(LEGATO), .glide = 0.04f, .level = 1.715f, .kr = K4(BRIGHT, PLUCK, SLIDE, GRIT)}, \
    {.name = "VANIA PLUCK", .wa = W_OPN, .opn = OPN_B1, .ratio = 1, .sus = 1, .fb = 2.0f, .vib_rate = 5.8f, .echo = 0.08f, .pres = 1.26f, .level = 3.743f, .kr = K4(LENGTH, BRIGHT, TIMBRE, VARY)}, \
    {.name = "X3 BASS", .wa = W_OPN, .opn = OPN_B2, .ratio = 1, .sus = 1, .fb = 0.125f, .vib_rate = 5.8f, .level = 4.395f, .kr = K4(BRIGHT, FEEDBACK, LENGTH, PLUCK)}, \
    {.name = "GUNSTAR BUZZ", .wa = W_OPN, .opn = OPN_B3, .ratio = 1, .sus = 1, .fb = 2.0f, .vib_rate = 5.8f, .slide = SLIDE(OFF), .glide = 0.04f, .level = 1.194f, .kr = K4(FEEDBACK, BRIGHT, PLUCK, GRIT)}, \
    {.name = "MOTAVIA POP", .wa = W_OPN, .opn = OPN_B4, .ratio = 1, .sus = 1, .fb = 0.0625f, .vib_rate = 5.8f, .level = 2.281f, .kr = K4(BRIGHT, LENGTH, FEEDBACK, PLUCK)}, \
    {.name = "THUNDER WAH", .wa = W_OPN, .opn = OPN_B5, .ratio = 1, .sus = 1, .fb = 1.0f, .vib_rate = 5.8f, .pres = 1.15f, .level = 1.890f, .kr = K4(BRIGHT, LFO, PLUCK, DRIVE)}, \
    {.name = "NINJA BASS", .wa = W_OPN, .opn = OPN_B6, .ratio = 1, .sus = 1, .fb = 2.0f, .vib_rate = 5.8f, .slide = SLIDE(SCOOP), .glide = 0.03f, .level = 5.288f, .kr = K4(BRIGHT, FEEDBACK, PUNCH, TIMBRE)}, \
    {.name = "GOTHAM BASS", .wa = W_OPN, .opn = OPN_B7, .ratio = 1, .sus = 1, .fb = 1.0f, .vib_rate = 5.8f, .wob = 0.155f, .level = 1.200f, .kr = K4(BRIGHT, LFO, LENGTH, PUNCH)}, \
    {.name = "STREETS BASS", .wa = W_OPN, .opn = OPN_B8, .ratio = 1, .sus = 1, .fb = 2.0f, .vib_rate = 5.8f, .slide = SLIDE(LEGATO), .glide = 0.035f, .level = 1.140f, .kr = K4(BRIGHT, PUNCH, LENGTH, GRIT)}, \
    {.name = "AQUATIC BASS", .wa = W_OPN, .opn = OPN_B9, .ratio = 1, .sus = 1, .fb = 1.0f, .vib_rate = 5.8f, .slide = SLIDE(OFF), .glide = 0.04f, .level = 1.574f, .kr = K4(BRIGHT, LENGTH, WEIGHT, LFO)}, \
    {.name = "JOKER BASS", .wa = W_OPN, .opn = OPN_B10, .ratio = 1, .sus = 1, .fb = 2.0f, .vib_rate = 5.8f, .level = 2.959f, .kr = K4(BRIGHT, LFO, PLUCK, GRIT)}, \
    {.name = "SHINOBI BASS", .wa = W_OPN, .opn = OPN_B11, .ratio = 1, .sus = 1, .fb = 0.25f, .vib_rate = 5.8f, .pres = 0.68f, .level = 0.722f, .kr = K4(BRIGHT, PLUCK, TIMBRE, PUNCH)}, \
    {.name = "SPARK BASS", .wa = W_OPN, .opn = OPN_B12, .ratio = 1, .sus = 1, .fb = 0.125f, .vib_rate = 5.8f, .level = 1.749f, .kr = K4(BRIGHT, LENGTH, PLUCK, LFO)}, \
    {.name = "RISTAR BASS", .wa = W_OPN, .opn = OPN_B13, .ratio = 1, .sus = 1, .fb = 2.0f, .vib_rate = 5.8f, .pres = 1.03f, .level = 1.023f, .kr = K4(BRIGHT, PLUCK, GRIT, VARY)}

#define FL_MEGASYN_CHORDS \
    {.name = "STREETS PAD", .wa = W_OPN, .opn = OPN_C0, .ratio = 1, .sus = 1, .fb = 2.0f, .vib_rate = 5.8f, .chorus = 0.45f, .verb = 0.32f, .level = 0.245f, .kr = K4(BRIGHT, PLUCK, MOTION, FAT)}, \
    {.name = "SHINOBI KEYS", .wa = W_OPN, .opn = OPN_C1, .ratio = 1, .sus = 1, .fb = 0.125f, .chorus = 0.3f, .verb = 0.28f, .vib_rate = 5.5f, .level = 0.272f, .kr = K4(BRIGHT, PLUCK, GRIT, LFO)}, \
    {.name = "GOTHAM SWELL", .wa = W_OPN, .opn = OPN_C2, .ratio = 1, .sus = 1, .fb = 2.0f, .vib_rate = 5.8f, .chorus = 0.35f, .verb = 0.36f, .echo = 0.1f, .level = 0.844f, .kr = K4(LENGTH, BRIGHT, FAT, LFO)}, \
    {.name = "CASINO ORGAN", .wa = W_OPN, .opn = OPN_C3, .ratio = 1, .sus = 1, .fb = 2.0f, .vib_rate = 5.8f, .chorus = 0.6f, .verb = 0.24f, .level = 0.400f, .kr = K4(BRIGHT, MOTION, DRIVE, TIMBRE)}, \
    {.name = "VANIA HARP", .wa = W_OPN, .opn = OPN_C4, .ratio = 1, .sus = 1, .fb = 0.0f, .vib_rate = 5.8f, .chorus = 0.3f, .verb = 0.34f, .level = 0.719f, .kr = K4(LENGTH, FAT, GRIT, ATTACK)}, \
    {.name = "SPARK PAD", .wa = W_OPN, .opn = OPN_C5, .ratio = 1, .sus = 1, .fb = 2.0f, .vib_rate = 5.8f, .chorus = 0.5f, .verb = 0.4f, .level = 0.148f, .kr = K4(BRIGHT, FAT, MOTION, PLUCK)}, \
    {.name = "WING STRINGS", .wa = W_OPN, .opn = OPN_C6, .ratio = 1, .sus = 1, .fb = 2.0f, .chorus = 0.55f, .verb = 0.34f, .echo = 0.08f, .vib_rate = 5.0f, .level = 0.283f, .kr = K4(BRIGHT, FAT, LFO, ATTACK)}, \
    {.name = "RISTAR KEYS", .wa = W_OPN, .opn = OPN_C7, .ratio = 1, .sus = 1, .fb = 0.0f, .vib_rate = 5.8f, .chorus = 0.35f, .verb = 0.3f, .level = 0.327f, .kr = K4(BRIGHT, GRIT, LENGTH, TIMBRE)}, \
    {.name = "THUNDER BELL", .wa = W_OPN, .opn = OPN_C8, .ratio = 1, .sus = 1, .fb = 2.0f, .vib_rate = 5.8f, .chorus = 0.3f, .verb = 0.3f, .echo = 0.12f, .level = 0.492f, .kr = K4(LENGTH, BRIGHT, GRIT, MOTION)}, \
    {.name = "WABI KOTO", .wa = W_OPN, .opn = OPN_C9, .ratio = 1, .sus = 1, .fb = 2.0f, .chorus = 0.25f, .verb = 0.32f, .vib_rate = 5.5f, .vib_delay = 0.25f, .level = 0.578f, .kr = K4(BRIGHT, PLUCK, VARY, FAT)}

#define FL_MEGASYN_LEADS \
    {.name = "GOTHAM LEAD", .wa = W_OPN, .opn = OPN_L0, .ratio = 1, .sus = 1, .fb = 0.5f, .vib_rate = 5.8f, .slide = SLIDE(LEGATO), .glide = 0.045f, .vib = 0.0f, .vib_delay = 0.45f, .echo = 0.12f, .verb = 0.08f, .wob = 0.155f, .level = 0.839f, .kr = K4(BRIGHT, LFO, SLIDE, PLUCK)}, \
    {.name = "MOTAVIA HORN", .wa = W_OPN, .opn = OPN_L1, .ratio = 1, .sus = 1, .fb = 0.03125f, .vib_rate = 5.8f, .vib = 0.25f, .vib_delay = 0.35f, .echo = 0.15f, .verb = 0.08f, .level = 1.684f, .kr = K4(BRIGHT, VIBRATO, ATTACK, FAT)}, \
    {.name = "NINJA BRASS", .wa = W_OPN, .opn = OPN_L2, .ratio = 1, .sus = 1, .fb = 2.0f, .vib_rate = 5.8f, .glide = 0.03f, .vib = 0.3f, .vib_delay = 0.4f, .echo = 0.12f, .verb = 0.1f, .level = 1.191f, .kr = K4(BRIGHT, VIBWAIT, GLIDE, ATTACK)}, \
    {.name = "VANIA FLUTE", .wa = W_OPN, .opn = OPN_L3, .ratio = 1, .sus = 1, .fb = 1.0f, .vib_rate = 5.8f, .slide = SLIDE(SCOOP), .glide = 0.04f, .vib = 0.3f, .vib_delay = 0.3f, .echo = 0.18f, .verb = 0.1f, .level = 2.890f, .kr = K4(VIBRATO, SLIDE, ATTACK, BREATH)}, \
    {.name = "RISTAR LEAD", .wa = W_OPN, .opn = OPN_L4, .ratio = 1, .sus = 1, .fb = 2.0f, .vib_rate = 5.8f, .slide = SLIDE(LEGATO), .glide = 0.04f, .echo = 0.12f, .verb = 0.12f, .level = 0.553f, .kr = K4(BRIGHT, VIBRATO, SLIDE, TIMBRE)}, \
    {.name = "SONIC LEAD", .wa = W_OPN, .opn = OPN_L5, .ratio = 1, .sus = 1, .fb = 0.5f, .vib_rate = 5.8f, .vib = 0.3f, .vib_delay = 0.35f, .echo = 0.15f, .verb = 0.08f, .level = 0.912f, .kr = K4(BRIGHT, VIBRATO, PLUCK, FAT)}, \
    {.name = "STREETS LEAD", .wa = W_OPN, .opn = OPN_L6, .ratio = 1, .sus = 1, .fb = 2.0f, .vib_rate = 5.8f, .glide = 0.035f, .vib = 0.32f, .vib_delay = 0.4f, .echo = 0.14f, .verb = 0.08f, .level = 0.894f, .kr = K4(VIBRATO, BRIGHT, GLIDE, DRIVE)}, \
    {.name = "THUNDER LEAD", .wa = W_OPN, .opn = OPN_L7, .ratio = 1, .sus = 1, .fb = 0.5f, .vib_rate = 5.8f, .vib = 0.3f, .vib_delay = 0.5f, .echo = 0.16f, .verb = 0.08f, .level = 1.590f, .kr = K4(BRIGHT, TIMBRE, VIBWAIT, GRIT)}, \
    {.name = "GUNSTAR WAH", .wa = W_OPN, .opn = OPN_L8, .ratio = 1, .sus = 1, .fb = 1.0f, .vib_rate = 5.8f, .slide = SLIDE(STEPS), .glide = 0.045f, .vib = 0.3f, .vib_delay = 0.35f, .chorus = 0.2f, .echo = 0.12f, .verb = 0.08f, .level = 0.385f, .kr = K4(SLIDE, BRIGHT, LFO, PLUCK)}, \
    {.name = "SHINOBI LEAD", .wa = W_OPN, .opn = OPN_L9, .ratio = 1, .sus = 1, .fb = 2.0f, .vib_rate = 5.8f, .vib = 0.3f, .vib_delay = 0.4f, .echo = 0.15f, .verb = 0.08f, .level = 1.066f, .kr = K4(BRIGHT, VIBRATO, PLUCK, GRIT)}
