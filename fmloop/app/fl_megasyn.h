/* The Mega Drive sounds: tones from Mega Synthesis (YM2612 tones from Mega Drive games, made for Sonicware's
 * Liven synths), picked and named for FMLOOP. Made by tools/megasyn.py from tools/megasyn.json: do not edit.
 * Each is FL_OPN_BYTES: the algorithm, the feedback, then each operator's MUL x2, DT+3, TL, AR, D1R, D2R, RR,
 * SL, KS. The sounds go at the end of their lists (fl_engine.c), where a song finds them by place. */

static const uint8_t OPN_B0[FL_OPN_BYTES] = {5, 7, 2, 6, 21, 20, 15, 7, 5, 2, 2, 2, 6, 18, 25, 13, 4, 10, 1, 0, 2, 6, 18, 25, 13, 4, 10, 1, 0, 2, 6, 18, 25, 13, 4, 10, 1, 0};   /* Mega Man/The Wily Wars - Wily's Tower - Boss Theme/TWW.1.syx */
static const uint8_t OPN_B1[FL_OPN_BYTES] = {2, 7, 12, 6, 76, 31, 25, 1, 2, 2, 0, 6, 3, 26, 31, 16, 1, 2, 13, 1, 2, 6, 37, 31, 4, 2, 2, 12, 1, 2, 6, 23, 31, 10, 0, 3, 15, 1};   /* Castlevania Bloodlines/10 - Beginning (Classic Tune 1)/BCT.1.syx */
static const uint8_t OPN_B2[FL_OPN_BYTES] = {4, 3, 12, 6, 7, 25, 25, 13, 8, 1, 0, 2, 1, 33, 20, 20, 6, 5, 1, 0, 4, 6, 0, 31, 25, 13, 8, 3, 0, 2, 5, 30, 31, 31, 9, 4, 0, 0};   /* Rockman X3/01 - Title Theme/T_T.5.syx */
static const uint8_t OPN_B3[FL_OPN_BYTES] = {4, 7, 4, 3, 22, 25, 21, 6, 8, 1, 0, 6, 1, 19, 31, 22, 6, 8, 0, 0, 6, 1, 14, 25, 21, 6, 8, 1, 0, 28, 3, 17, 31, 22, 6, 7, 0, 0};   /* Gunstar Heroes/Empire - The Final Assault/ETF.3.syx */
static const uint8_t OPN_B4[FL_OPN_BYTES] = {6, 2, 18, 3, 16, 22, 12, 12, 15, 7, 1, 14, 6, 26, 26, 11, 11, 15, 3, 2, 4, 5, 25, 26, 13, 14, 15, 5, 0, 2, 6, 15, 25, 13, 13, 15, 5, 1};   /* Phantasy Star IV/Field Motavia/F_M.2.syx */
static const uint8_t OPN_B5[FL_OPN_BYTES] = {0, 6, 8, 1, 29, 11, 1, 1, 5, 1, 0, 8, 6, 29, 11, 1, 1, 5, 1, 0, 2, 6, 26, 11, 1, 1, 5, 1, 0, 2, 6, 19, 31, 0, 0, 6, 0, 0};   /* Thunder Force IV/33 - Stand Up Against Myself (Staff Roll)/SUA.7.syx */
static const uint8_t OPN_B6[FL_OPN_BYTES] = {0, 7, 6, 4, 30, 26, 8, 5, 7, 2, 3, 8, 4, 30, 29, 5, 4, 4, 1, 3, 2, 4, 30, 28, 4, 2, 6, 3, 3, 2, 4, 27, 31, 10, 3, 5, 1, 3};   /* Revenge of Shinobi/Opening/OPE.3.syx */
static const uint8_t OPN_B7[FL_OPN_BYTES] = {6, 6, 4, 1, 20, 7, 1, 21, 8, 4, 0, 6, 5, 17, 26, 1, 15, 8, 3, 0, 4, 6, 19, 26, 1, 12, 8, 3, 0, 2, 2, 19, 26, 1, 15, 8, 3, 2};   /* Batman/Revenge of the Joker - 08 - Stage 4 ~Snowy Night~/ROT.6.syx */
static const uint8_t OPN_B8[FL_OPN_BYTES] = {2, 7, 2, 3, 37, 31, 4, 0, 5, 1, 1, 24, 6, 47, 31, 9, 1, 2, 1, 1, 6, 1, 37, 31, 4, 3, 6, 1, 1, 2, 6, 10, 31, 10, 5, 8, 2, 1};   /* Streets of Rage 2/Beta - Walking Bottom/BWB.9.syx */
static const uint8_t OPN_B9[FL_OPN_BYTES] = {2, 6, 2, 3, 35, 31, 5, 2, 1, 1, 1, 26, 6, 45, 25, 5, 2, 1, 1, 2, 6, 1, 38, 31, 5, 2, 1, 1, 1, 2, 6, 15, 20, 7, 2, 2, 7, 2};   /* Sonic the Hedgehog 2/07 - Aquatic Ruin Zone/ARZ.4.syx */
static const uint8_t OPN_C0[FL_OPN_BYTES] = {2, 7, 2, 6, 29, 25, 10, 0, 5, 1, 1, 10, 6, 15, 25, 11, 0, 8, 5, 1, 2, 1, 48, 28, 13, 0, 7, 2, 1, 2, 6, 10, 14, 4, 0, 6, 0, 1};   /* Streets of Rage 2/Back to the Industry/BTT.2.syx */
static const uint8_t OPN_C1[FL_OPN_BYTES] = {2, 3, 4, 6, 18, 31, 22, 7, 8, 12, 3, 2, 5, 35, 26, 17, 16, 8, 15, 1, 2, 6, 21, 31, 9, 0, 8, 15, 1, 2, 6, 10, 31, 10, 23, 12, 5, 1};   /* Shinobi III/06 - Shinobi Walk/S_W.1.syx */
static const uint8_t OPN_C2[FL_OPN_BYTES] = {3, 7, 10, 3, 30, 20, 2, 2, 11, 2, 0, 8, 6, 40, 15, 10, 2, 9, 2, 0, 4, 1, 46, 20, 2, 2, 9, 2, 0, 2, 6, 24, 8, 6, 7, 13, 2, 0};   /* Batman/03 - Stage 1 ~Gotham City Streets 1~/SGC.8.syx */
static const uint8_t OPN_C3[FL_OPN_BYTES] = {2, 7, 2, 6, 24, 14, 14, 0, 15, 1, 2, 14, 6, 78, 14, 14, 0, 15, 15, 2, 2, 6, 22, 13, 14, 0, 15, 1, 2, 2, 6, 18, 19, 3, 0, 15, 0, 1};   /* Sonic the Hedgehog 2/08 - Casino Night Zone/CNZ.2.syx */
static const uint8_t OPN_C4[FL_OPN_BYTES] = {7, 0, 12, 6, 32, 28, 14, 0, 7, 15, 0, 24, 6, 44, 28, 14, 0, 7, 15, 0, 4, 6, 27, 28, 11, 0, 5, 15, 0, 2, 6, 27, 28, 11, 0, 6, 15, 0};   /* Castlevania Bloodlines/09 - The Discolored Wall (Stage 3)/TDW.1.syx */
static const uint8_t OPN_C5[FL_OPN_BYTES] = {5, 7, 2, 6, 28, 20, 8, 3, 8, 3, 0, 2, 6, 20, 23, 31, 0, 5, 0, 0, 2, 6, 20, 23, 31, 0, 5, 0, 0, 2, 6, 20, 23, 31, 0, 5, 0, 0};   /* Sparkster/Normal Ending/N_E.1.syx */
static const uint8_t OPN_C6[FL_OPN_BYTES] = {2, 7, 2, 6, 30, 14, 14, 0, 15, 0, 2, 4, 6, 32, 14, 14, 0, 15, 0, 2, 2, 6, 38, 13, 14, 0, 15, 0, 2, 4, 6, 14, 9, 22, 0, 15, 0, 2};   /* Sonic the Hedgehog 2/14 - Wing Fortress Zone/WFZ.5.syx */
static const uint8_t OPN_C7[FL_OPN_BYTES] = {4, 0, 14, 2, 38, 23, 5, 3, 8, 2, 1, 2, 6, 18, 23, 5, 3, 8, 2, 1, 20, 2, 32, 21, 9, 6, 8, 2, 0, 4, 2, 18, 21, 9, 6, 8, 2, 0};   /* Ristar/Round 1-2 - Dancing Leaves/RDL.7.syx */
static const uint8_t OPN_C8[FL_OPN_BYTES] = {2, 7, 10, 1, 25, 19, 12, 8, 5, 8, 0, 14, 5, 21, 23, 15, 8, 5, 8, 0, 6, 1, 30, 19, 12, 8, 5, 8, 0, 4, 5, 17, 19, 7, 8, 5, 4, 0};   /* Thunder Force IV/04 - Fighting Back (Stage 1A)/FBS.15.syx */
static const uint8_t OPN_C9[FL_OPN_BYTES] = {0, 7, 6, 3, 30, 31, 7, 3, 3, 2, 3, 6, 6, 30, 31, 5, 3, 3, 1, 3, 4, 6, 30, 31, 5, 3, 5, 2, 3, 2, 1, 16, 31, 10, 3, 7, 2, 3};   /* Shinobi III/10 - Wabi/WAB.1.syx */
static const uint8_t OPN_L0[FL_OPN_BYTES] = {6, 5, 2, 6, 13, 31, 9, 31, 8, 15, 1, 4, 3, 20, 31, 5, 0, 8, 5, 0, 2, 2, 22, 31, 2, 5, 8, 2, 0, 8, 5, 22, 31, 15, 21, 8, 0, 0};   /* Batman/Revenge of the Joker - 02 - Demo BGM/ROT.5.syx */
static const uint8_t OPN_L1[FL_OPN_BYTES] = {1, 1, 14, 3, 32, 16, 15, 5, 15, 1, 1, 10, 3, 32, 19, 10, 7, 15, 1, 0, 4, 3, 23, 19, 10, 8, 15, 1, 0, 2, 3, 20, 18, 10, 6, 15, 1, 0};   /* Phantasy Star IV/PS1 Dungeon Arrange 2/PDA.4.syx */
static const uint8_t OPN_L2[FL_OPN_BYTES] = {2, 7, 4, 1, 30, 31, 0, 0, 3, 0, 0, 2, 3, 30, 31, 0, 0, 3, 0, 0, 4, 3, 20, 31, 0, 0, 3, 0, 0, 2, 6, 18, 31, 0, 1, 7, 0, 0};   /* Revenge of Shinobi/Long Distance/L_D.2.syx */
static const uint8_t OPN_L3[FL_OPN_BYTES] = {7, 6, 20, 3, 59, 27, 10, 7, 5, 1, 0, 4, 2, 37, 18, 13, 0, 7, 0, 0, 2, 4, 37, 18, 6, 2, 5, 0, 0, 2, 2, 37, 18, 10, 2, 5, 0, 0};   /* Castlevania Bloodlines/01 - Konami Logo/K_L.2.syx */
static const uint8_t OPN_L4[FL_OPN_BYTES] = {4, 7, 2, 6, 15, 31, 13, 15, 9, 0, 0, 2, 6, 14, 31, 0, 11, 9, 15, 0, 2, 6, 31, 31, 0, 10, 9, 15, 0, 2, 6, 14, 31, 2, 11, 9, 15, 0};   /* Ristar/Ending 1 - Star Humming/ESH.5.syx */
static const uint8_t OPN_L5[FL_OPN_BYTES] = {4, 5, 2, 3, 30, 31, 0, 0, 15, 0, 0, 4, 3, 19, 31, 0, 0, 15, 0, 0, 6, 1, 35, 31, 0, 0, 15, 0, 0, 6, 1, 21, 31, 0, 0, 15, 0, 0};   /* Sonic the Hedgehog 2/22 - Invincibility/INV.2.syx */
static const uint8_t OPN_L6[FL_OPN_BYTES] = {2, 7, 2, 1, 23, 13, 14, 0, 3, 1, 2, 14, 1, 40, 13, 14, 0, 10, 15, 2, 2, 1, 38, 14, 14, 0, 3, 1, 2, 2, 1, 13, 19, 3, 0, 10, 0, 1};   /* Streets of Rage 2/Beta - Walking Bottom/BWB.2.syx */
static const uint8_t OPN_L7[FL_OPN_BYTES] = {3, 5, 6, 5, 28, 19, 11, 4, 7, 2, 0, 2, 5, 28, 15, 7, 4, 7, 1, 0, 10, 1, 32, 23, 11, 8, 7, 2, 0, 2, 1, 20, 23, 9, 2, 7, 1, 0};   /* Thunder Force IV/41 - Omake 3/OMA.7.syx */
static const uint8_t OPN_L8[FL_OPN_BYTES] = {6, 6, 2, 3, 14, 28, 5, 1, 7, 0, 0, 6, 1, 11, 12, 15, 1, 7, 0, 2, 2, 1, 11, 28, 5, 1, 7, 0, 0, 2, 3, 34, 12, 15, 1, 7, 0, 2};   /* Gunstar Heroes/Stairs Too High/STH.10.syx */
static const uint8_t OPN_L9[FL_OPN_BYTES] = {2, 7, 2, 6, 24, 13, 9, 1, 2, 5, 2, 2, 6, 34, 7, 0, 2, 2, 0, 0, 2, 6, 24, 7, 0, 2, 2, 0, 0, 4, 6, 18, 18, 3, 0, 8, 2, 1};   /* Shinobi III/02 - Ninja Soul/N_S.2.syx */

#define FL_MEGASYN_BASSES \
    {.name = "WILY BASS", .wa = W_OPN, .opn = OPN_B0, .ratio = 1, .sus = 1, .fb = 2.0f, .vib_rate = 5.8f, .slide = SLIDE(LEGATO), .glide = 0.04f, .level = 1.164f, .kr = K4(BRIGHT, LENGTH, SLIDE, DRIVE)}, \
    {.name = "VANIA PLUCK", .wa = W_OPN, .opn = OPN_B1, .ratio = 1, .sus = 1, .fb = 2.0f, .vib_rate = 5.8f, .echo = 0.08f, .level = 2.747f, .kr = K4(LENGTH, BRIGHT, GLIDE, ECHO)}, \
    {.name = "X3 BASS", .wa = W_OPN, .opn = OPN_B2, .ratio = 1, .sus = 1, .fb = 0.125f, .vib_rate = 5.8f, .level = 5.155f, .kr = K4(BRIGHT, FEEDBACK, LENGTH, GLIDE)}, \
    {.name = "GUNSTAR BUZZ", .wa = W_OPN, .opn = OPN_B3, .ratio = 1, .sus = 1, .fb = 2.0f, .vib_rate = 5.8f, .slide = SLIDE(OFF), .glide = 0.04f, .level = 1.536f, .kr = K4(FEEDBACK, BRIGHT, SLIDE, BITS)}, \
    {.name = "MOTAVIA POP", .wa = W_OPN, .opn = OPN_B4, .ratio = 1, .sus = 1, .fb = 0.0625f, .vib_rate = 5.8f, .level = 1.598f, .kr = K4(BRIGHT, LENGTH, FEEDBACK, DRIVE)}, \
    {.name = "THUNDER WAH", .wa = W_OPN, .opn = OPN_B5, .ratio = 1, .sus = 1, .fb = 1.0f, .vib_rate = 5.8f, .filt = F_LP, .cut = 128, .ktrack = 0.5f, .level = 2.033f, .kr = K4(BRIGHT, CUTOFF, LENGTH, DRIVE)}, \
    {.name = "NINJA BASS", .wa = W_OPN, .opn = OPN_B6, .ratio = 1, .sus = 1, .fb = 2.0f, .vib_rate = 5.8f, .slide = SLIDE(SCOOP), .glide = 0.03f, .level = 5.670f, .kr = K4(BRIGHT, FEEDBACK, SLIDE, ROOM)}, \
    {.name = "GOTHAM BASS", .wa = W_OPN, .opn = OPN_B7, .ratio = 1, .sus = 1, .fb = 1.0f, .vib_rate = 5.8f, .filt = F_LP, .cut = 128, .ktrack = 0.5f, .reso = 0.2f, .level = 1.002f, .kr = K4(CUTOFF, RESO, BRIGHT, LENGTH)}, \
    {.name = "STREETS BASS", .wa = W_OPN, .opn = OPN_B8, .ratio = 1, .sus = 1, .fb = 2.0f, .vib_rate = 5.8f, .slide = SLIDE(LEGATO), .glide = 0.035f, .level = 0.971f, .kr = K4(BRIGHT, SLIDE, LENGTH, BITS)}, \
    {.name = "AQUATIC BASS", .wa = W_OPN, .opn = OPN_B9, .ratio = 1, .sus = 1, .fb = 1.0f, .vib_rate = 5.8f, .slide = SLIDE(OFF), .glide = 0.04f, .level = 1.531f, .kr = K4(FEEDBACK, LENGTH, SLIDE, DRIVE)}

#define FL_MEGASYN_CHORDS \
    {.name = "STREETS PAD", .wa = W_OPN, .opn = OPN_C0, .ratio = 1, .sus = 1, .fb = 2.0f, .vib_rate = 5.8f, .chorus = 0.45f, .verb = 0.32f, .level = 0.226f, .kr = K4(BRIGHT, LENGTH, MOTION, ROOM)}, \
    {.name = "SHINOBI KEYS", .wa = W_OPN, .opn = OPN_C1, .ratio = 1, .sus = 1, .fb = 0.125f, .chorus = 0.3f, .verb = 0.28f, .vib_rate = 5.5f, .level = 0.271f, .kr = K4(BRIGHT, FEEDBACK, TREMOLO, ROOM)}, \
    {.name = "GOTHAM SWELL", .wa = W_OPN, .opn = OPN_C2, .ratio = 1, .sus = 1, .fb = 2.0f, .vib_rate = 5.8f, .chorus = 0.35f, .verb = 0.36f, .echo = 0.1f, .level = 0.680f, .kr = K4(LENGTH, BRIGHT, ECHO, ROOM)}, \
    {.name = "CASINO ORGAN", .wa = W_OPN, .opn = OPN_C3, .ratio = 1, .sus = 1, .fb = 2.0f, .vib_rate = 5.8f, .chorus = 0.6f, .verb = 0.24f, .level = 0.404f, .kr = K4(BRIGHT, MOTION, DRIVE, ROOM)}, \
    {.name = "VANIA HARP", .wa = W_OPN, .opn = OPN_C4, .ratio = 1, .sus = 1, .fb = 0.0f, .vib_rate = 5.8f, .chorus = 0.3f, .verb = 0.34f, .level = 0.711f, .kr = K4(FEEDBACK, BRIGHT, LENGTH, MOTION)}, \
    {.name = "SPARK PAD", .wa = W_OPN, .opn = OPN_C5, .ratio = 1, .sus = 1, .fb = 2.0f, .vib_rate = 5.8f, .filt = F_LP, .cut = 128, .ktrack = 0.4f, .chorus = 0.5f, .verb = 0.4f, .level = 0.136f, .kr = K4(BRIGHT, CUTOFF, MOTION, ROOM)}, \
    {.name = "WING STRINGS", .wa = W_OPN, .opn = OPN_C6, .ratio = 1, .sus = 1, .fb = 2.0f, .chorus = 0.55f, .verb = 0.34f, .echo = 0.08f, .vib_rate = 5.0f, .level = 0.260f, .kr = K4(BRIGHT, LENGTH, TREMOLO, ECHO)}, \
    {.name = "RISTAR KEYS", .wa = W_OPN, .opn = OPN_C7, .ratio = 1, .sus = 1, .fb = 0.0f, .vib_rate = 5.8f, .chorus = 0.35f, .verb = 0.3f, .level = 0.319f, .kr = K4(BRIGHT, BITS, LENGTH, ROOM)}, \
    {.name = "THUNDER BELL", .wa = W_OPN, .opn = OPN_C8, .ratio = 1, .sus = 1, .fb = 2.0f, .vib_rate = 5.8f, .chorus = 0.3f, .verb = 0.3f, .echo = 0.12f, .level = 0.485f, .kr = K4(LENGTH, FEEDBACK, MOTION, ECHO)}, \
    {.name = "WABI KOTO", .wa = W_OPN, .opn = OPN_C9, .ratio = 1, .sus = 1, .fb = 2.0f, .chorus = 0.25f, .verb = 0.32f, .vib_rate = 5.5f, .vib_delay = 0.25f, .level = 0.571f, .kr = K4(BRIGHT, VIBRATO, MOTION, ROOM)}

#define FL_MEGASYN_LEADS \
    {.name = "GOTHAM LEAD", .wa = W_OPN, .opn = OPN_L0, .ratio = 1, .sus = 1, .fb = 0.5f, .vib_rate = 5.8f, .slide = SLIDE(LEGATO), .glide = 0.045f, .vib = 0.35f, .vib_delay = 0.45f, .echo = 0.12f, .verb = 0.08f, .level = 0.842f, .kr = K4(VIBWAIT, VIBRATO, SLIDE, BRIGHT)}, \
    {.name = "MOTAVIA HORN", .wa = W_OPN, .opn = OPN_L1, .ratio = 1, .sus = 1, .fb = 0.03125f, .vib_rate = 5.8f, .vib = 0.25f, .vib_delay = 0.35f, .echo = 0.15f, .verb = 0.08f, .level = 1.576f, .kr = K4(BRIGHT, FEEDBACK, VIBRATO, ECHO)}, \
    {.name = "NINJA BRASS", .wa = W_OPN, .opn = OPN_L2, .ratio = 1, .sus = 1, .fb = 2.0f, .vib_rate = 5.8f, .glide = 0.03f, .vib = 0.3f, .vib_delay = 0.4f, .echo = 0.12f, .verb = 0.1f, .level = 1.187f, .kr = K4(BRIGHT, VIBWAIT, GLIDE, ROOM)}, \
    {.name = "VANIA FLUTE", .wa = W_OPN, .opn = OPN_L3, .ratio = 1, .sus = 1, .fb = 1.0f, .vib_rate = 5.8f, .slide = SLIDE(SCOOP), .glide = 0.04f, .vib = 0.3f, .vib_delay = 0.3f, .echo = 0.18f, .verb = 0.1f, .level = 2.371f, .kr = K4(FEEDBACK, VIBRATO, SLIDE, ECHO)}, \
    {.name = "RISTAR LEAD", .wa = W_OPN, .opn = OPN_L4, .ratio = 1, .sus = 1, .fb = 2.0f, .vib_rate = 5.8f, .slide = SLIDE(LEGATO), .glide = 0.04f, .echo = 0.12f, .verb = 0.12f, .level = 0.590f, .kr = K4(BRIGHT, TREMOLO, SLIDE, ROOM)}, \
    {.name = "SONIC LEAD", .wa = W_OPN, .opn = OPN_L5, .ratio = 1, .sus = 1, .fb = 0.5f, .vib_rate = 5.8f, .vib = 0.3f, .vib_delay = 0.35f, .echo = 0.15f, .verb = 0.08f, .level = 1.037f, .kr = K4(BRIGHT, LENGTH, VIBRATO, ECHO)}, \
    {.name = "STREETS LEAD", .wa = W_OPN, .opn = OPN_L6, .ratio = 1, .sus = 1, .fb = 2.0f, .vib_rate = 5.8f, .glide = 0.035f, .vib = 0.32f, .vib_delay = 0.4f, .echo = 0.14f, .verb = 0.08f, .level = 0.847f, .kr = K4(VIBRATO, BRIGHT, GLIDE, DRIVE)}, \
    {.name = "THUNDER LEAD", .wa = W_OPN, .opn = OPN_L7, .ratio = 1, .sus = 1, .fb = 0.5f, .vib_rate = 5.8f, .vib = 0.3f, .vib_delay = 0.5f, .echo = 0.16f, .verb = 0.08f, .level = 1.571f, .kr = K4(BRIGHT, FEEDBACK, VIBWAIT, BITS)}, \
    {.name = "GUNSTAR WAH", .wa = W_OPN, .opn = OPN_L8, .ratio = 1, .sus = 1, .fb = 1.0f, .vib_rate = 5.8f, .slide = SLIDE(STEPS), .glide = 0.045f, .vib = 0.3f, .vib_delay = 0.35f, .chorus = 0.2f, .echo = 0.12f, .verb = 0.08f, .level = 0.365f, .kr = K4(SLIDE, BRIGHT, VIBRATO, MOTION)}, \
    {.name = "SHINOBI LEAD", .wa = W_OPN, .opn = OPN_L9, .ratio = 1, .sus = 1, .fb = 2.0f, .vib_rate = 5.8f, .filt = F_LP, .cut = 128, .ktrack = 0.5f, .vib = 0.3f, .vib_delay = 0.4f, .echo = 0.15f, .verb = 0.08f, .level = 1.133f, .kr = K4(BRIGHT, CUTOFF, VIBRATO, ECHO)}
