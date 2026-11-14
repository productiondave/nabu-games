#define DISABLE_CURSOR

#include "tetris2p.h"
#include "NABU-LIB.h"
#include "nabu-games.h"
#include <string.h>

unsigned char tetris_block[8] = {0xFE, 0x9E, 0xBE, 0xFE,
                                 0xFE, 0xFE, 0xFE, 0x01};
unsigned char clear_block[8] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

#define GAMEMODE_TITLE 0
#define GAMEMODE_PLAYING 1
#define GAMEMODE_GAMEOVER 2
static uint8_t gamemode = 0;

#define BK ((uint8_t)((uint16_t)VDP_BLACK << 4) | 1)
#define MG ((uint8_t)((uint16_t)VDP_MED_GREEN << 4) | 1)
#define LG ((uint8_t)((uint16_t)VDP_LIGHT_GREEN << 4) | 1)
#define DB ((uint8_t)((uint16_t)VDP_DARK_BLUE << 4) | 1)
#define LB ((uint8_t)((uint16_t)VDP_LIGHT_BLUE << 4) | 1)
#define DR ((uint8_t)((uint16_t)VDP_DARK_RED << 4) | 1)
#define CY ((uint8_t)((uint16_t)VDP_CYAN << 4) | 1)
#define MR ((uint8_t)((uint16_t)VDP_MED_RED << 4) | 1)
#define LR ((uint8_t)((uint16_t)VDP_LIGHT_RED << 4) | 1)
#define DY ((uint8_t)((uint16_t)VDP_DARK_YELLOW << 4) | 1)
#define LY ((uint8_t)((uint16_t)VDP_LIGHT_YELLOW << 4) | 1)
#define DG ((uint8_t)((uint16_t)VDP_DARK_GREEN << 4) | 1)
#define MA ((uint8_t)((uint16_t)VDP_MAGENTA << 4) | 1)
#define GR ((uint8_t)((uint16_t)VDP_GRAY << 4) | 1)
#define WH ((uint8_t)((uint16_t)VDP_WHITE << 4) | 1)

uint8_t colors[32] = {
    // 0  08  10  18  20  28  30  38  40  48  50  58  60  68  70  78
    DB,
    GR,
    GR,
    GR,
    GR,
    GR,
    GR,
    GR,
    GR,
    GR,
    GR,
    GR,
    GR,
    GR,
    GR,
    GR,
    // 80  88  90  98  A0  A8  B0  B8  C0  C8  D0  D8  E0  E8  F0  F8
    CY,
    MA,
    MG,
    LR,
    DR,
    DB,
    LY,
    GR,
    GR,
    GR,
    GR,
    GR,
    GR,
    GR,
    GR,
    GR,
};
static uint8_t ticks = 0;
static uint8_t frame = 0;
static uint8_t inkey = 0;
static bool esc_pressed = false;
static bool space_pressed = false;

#define BLINKY_Y 183
#define BLINKY 3
#define BLINKY_EYES_BLACK 1
#define BLINKY_EYES_R 2
#define BLINKY_EYES_L 2

// initialise the nabu library and display in G1 Graphics mode.
void init() {
  initNABULib();
  vdp_clearVRAM();
  vdp_initG1Mode(VDP_DARK_YELLOW, true, false, false, false);
  vdp_enableVDPReadyInt();
  vdp_loadPatternTable(FAT, 0x400);
  vdp_loadPatternTable(char_highlight, 0x64);
  vdp_loadColorTable(colors, 32);

  // assign the tetronimo glyphs to their respective colour table entries
  vdp_loadPatternToId((uint8_t)(0x80 + I * 8), tetris_block);
  vdp_loadPatternToId((uint8_t)(0x80 + T * 8), tetris_block);
  vdp_loadPatternToId((uint8_t)(0x80 + Z * 8), tetris_block);
  vdp_loadPatternToId((uint8_t)(0x80 + O * 8), tetris_block);
  vdp_loadPatternToId((uint8_t)(0x80 + J * 8), tetris_block);
  vdp_loadPatternToId((uint8_t)(0x80 + L * 8), tetris_block);
  vdp_loadPatternToId((uint8_t)(0x80 + S * 8), tetris_block);

  vdp_loadSpritePatternNameTable(5, sprite_patterns);
}

// disable the vdp interrupt and exit
void warmboot() {
  vdp_disableVDPReadyInt();
#if BIN_TYPE == BIN_HOMEBREW
  __asm
    di
    rst 0x00
  __endasm;
#else
  __asm
    jp 0
  __endasm;
#endif
}

#define MENU_HOST 0
#define MENU_JOIN 1
#define MENU_ONEUP 2
#define MENU_QUIT 3

uint8_t selected_menu = MENU_HOST;
uint8_t menu_locations[4] = {5, 12, 18, 23};
uint8_t menu_lengths[4] = {4, 4, 3, 4};

// Paint the title map
void title() {
  memcpy(_vdp_textBuffer, title_map, 768);
  vdp_spriteInit(BLINKY, 1, 0, BLINKY_Y, 6);            // blinky
  vdp_spriteInit(BLINKY_EYES_R, 2, 0, BLINKY_Y, 15);    // eyes-right
  vdp_spriteInit(BLINKY_EYES_BLACK, 4, 0, BLINKY_Y, 1); // eyes-right
  selected_menu = MENU_HOST;
  vdp_waitVDPReadyInt();
  vdp_refreshViewPort();
}

void init_oneup_game() {
  // memcpy(_vdp_textBuffer, game_map, 768);
  vdp_waitVDPReadyInt();
  vdp_refreshViewPort();
}

void menu_highlight() {
  uint8_t i = 0;
  uint8_t ty = 10;
  uint8_t my = 11;
  uint8_t by = 12;

  uint8_t lx = menu_locations[selected_menu] - 1;
  uint8_t rx = menu_locations[selected_menu] + menu_lengths[selected_menu];

  vdp_setCharAtLocationBuf(lx, ty, 0);
  vdp_setCharAtLocationBuf(lx, by, 6);
  vdp_setCharAtLocationBuf(lx, my, 7);
  vdp_setCharAtLocationBuf(rx, ty, 2);
  vdp_setCharAtLocationBuf(rx, my, 3);
  vdp_setCharAtLocationBuf(rx, by, 4);
  for (i = menu_locations[selected_menu]; i < rx; i++) {
    vdp_setCharAtLocationBuf(i, ty, 1);
    vdp_setCharAtLocationBuf(i, by, 5);
  }
}

void clear_menu_highlight() {
  uint8_t i = 0;
  uint8_t ty = 10;
  uint8_t my = 11;
  uint8_t by = 12;

  uint8_t lx = menu_locations[selected_menu] - 1;
  uint8_t rx = menu_locations[selected_menu] + menu_lengths[selected_menu];

  vdp_setCharAtLocationBuf(lx, ty, ' ');
  vdp_setCharAtLocationBuf(lx, by, ' ');
  vdp_setCharAtLocationBuf(lx, my, ' ');
  vdp_setCharAtLocationBuf(rx, ty, ' ');
  vdp_setCharAtLocationBuf(rx, my, ' ');
  vdp_setCharAtLocationBuf(rx, by, ' ');
  for (i = menu_locations[selected_menu]; i < rx; i++) {
    vdp_setCharAtLocationBuf(i, ty, ' ');
    vdp_setCharAtLocationBuf(i, by, ' ');
  }
}

uint8_t blinky_x = 0;
uint8_t eyedir = 0;

void animate_blinky() {

  if (blinky_x < 208) {
    blinky_x += 1;
    vdp_setSpritePosition(BLINKY, blinky_x, BLINKY_Y);
    vdp_setSpritePosition(BLINKY_EYES_BLACK, blinky_x, BLINKY_Y);
    vdp_setSpritePosition(BLINKY_EYES_R, blinky_x, BLINKY_Y);
  } else if ((ticks & 0x1F) == 0x1F) {
    if (eyedir == 1) {
      eyedir = 0;
      vdp_disableSprite(BLINKY_EYES_R);
      vdp_spriteInit(BLINKY_EYES_L, 2, 208, BLINKY_Y, 15);
    } else if ((ticks & 0x3F) == 0x3F) {
      eyedir = 1;
      vdp_disableSprite(BLINKY_EYES_L);
      vdp_spriteInit(BLINKY_EYES_R, 3, 208, BLINKY_Y, 15);
    }
  }
}

/*
 * This game is a combination of simple tile-based graphics and various
 * animations and audio effects. The frame sequencer is designed to perform
 * heavy lifting every 4th frame providing a maximum drop rate of 15 per second.
 * I tested this and while it could be  bit faster, I think it's still plenty
 * fast enough.
 *
 * These are the tasks that get performed on each frame:
 *
 * F0 =
 *  - Check RNMP for incomimn attacks
 *  - If inbound attack then:
 *    - add them to the attack meter variable
 *    - add them to the attack meter in the framebuffer
 *    - init inbound attack animation counters and sprites
 *    - prepare audio effect
 *  - Step active animations
 *  - Step active audio
 *  - Step Audio tracker
 * F1 =
 *  - collect user input
 *    - move or rotate tetronimo based on user input
 *    - apply SRS rotations
 *    - check for line clears
 *      - clear lines and move everything down.
 *      - send RNMP outbound attack
 *  - Step active animations
 *  - Step active audio
 *  - Step Audio tracker
 * F2 =
 *  - Step active animations
 *  - Step active audio
 *  - Step Audio tracker
 * F3 =
 *  - refreshViewport <== This is the step that draws the updated tilemap
 *  - Step active animations
 *  - Step active audio
 *  - Step Audio tracker
 */

static uint8_t left_pressed = false;
static uint8_t right_pressed = false;
static uint8_t rotate_ccw_pressed = false;
static uint8_t rotate_cw_pressed = false;

void get_keyboard_input() {
  inkey = getKey();
  if (inkey != 0) {
    switch (inkey) {
    case '<':
    case ',':
      left_pressed = true;
      break;
    case '>':
    case '.':
      right_pressed = true;
      break;
    case 'a':
    case 'A':
      rotate_ccw_pressed = true;
      break;
    case 'x':
    case 'X':
      rotate_cw_pressed = true;
      break;
    case ' ':
      space_pressed = true;
      break;
    case 0x1B:
      esc_pressed = true;
      break;
    }
  }
}

static bool button_state = false;
static bool down_state = false;
static bool button_pressed = false;

void get_joystick_input() {
  uint8_t j;
  j = getJoyStatus(0);
  if (j & Joy_Left) {
    left_pressed = true;
  } else if (j & Joy_Right) {
    right_pressed = true;
  }

  if (j & Joy_Down && !down_state) {
    space_pressed = true;
    down_state = true;
  }

  if (j & Joy_Button && !button_state) {
    rotate_cw_pressed = true;
    button_pressed = true;
    button_state = true;
  }
}

void main() {
  init();
  title();

  // MAIN GAME LOOP
  while (true) {

    esc_pressed = false;
    space_pressed = false;
    left_pressed = false;
    right_pressed = false;
    rotate_ccw_pressed = false;
    rotate_cw_pressed = false;
    button_pressed = false;
    button_state = false;
    down_state = false;

    frame++;
    frame = frame & 3;

    /* ================================================================================================================
     * FRAME 0
     * ================================================================================================================
     */
    vdp_waitVDPReadyInt();
    if (gamemode == GAMEMODE_TITLE)
      animate_blinky();
    ticks++;

    /* ================================================================================================================
     * FRAME 1
     * ================================================================================================================
     */
    vdp_waitVDPReadyInt();
    if (gamemode == GAMEMODE_TITLE)
      animate_blinky();
    get_keyboard_input();
    get_joystick_input();
    ticks++;

    /* ================================================================================================================
     * FRAME 2
     * ================================================================================================================
     */
    vdp_waitVDPReadyInt();

    if (gamemode == GAMEMODE_TITLE)
      animate_blinky();
    ticks++;

    /* ================================================================================================================
     * FRAME 3
     * ================================================================================================================
     */
    vdp_waitVDPReadyInt();
    if (gamemode == GAMEMODE_TITLE) {
      animate_blinky();

      // We only draw the tilemap every 4th frame.
      vdp_refreshViewPort();

      if (right_pressed && selected_menu < MENU_QUIT) {
        clear_menu_highlight();
        selected_menu += 1;
        menu_highlight();
      } else if (left_pressed && selected_menu > MENU_HOST) {
        clear_menu_highlight();
        selected_menu -= 1;
        menu_highlight();
      } else if (selected_menu == MENU_QUIT) {
        if (space_pressed || button_pressed) {
          break;
        }
      } else if (selected_menu == MENU_ONEUP) {
        if (space_pressed || button_pressed) {
          gamemode = GAMEMODE_PLAYING;
          vdp_disableSprite(BLINKY);
          vdp_disableSprite(BLINKY_EYES_BLACK);
          vdp_disableSprite(BLINKY_EYES_L);
          vdp_disableSprite(BLINKY_EYES_R);
          init_oneup_game();
        }
      }
      // escape to quit is a core featue of productiondave games.
      if (esc_pressed) {
        break;
      }
    } else if (gamemode == GAMEMODE_PLAYING) {
      if (right_pressed) {
        ;
        ;
      } else if (left_pressed) {
        ;
        ;
      } else if (rotate_ccw_pressed) {
        ;
        ;
      } else if (rotate_cw_pressed) {
        ;
        ;
      } else if (esc_pressed) {
        gamemode = GAMEMODE_TITLE;
        title();
        blinky_x = 0;
      }
    }
    ticks++;

    // Tick counter never progresses past 64.  This sets up an even keel for
    // monitoring tick values.
    if (ticks > 0x3F)
      ticks = 0;
    };
  // ALWAYS WARMBOOT to exit.  Restores textmode and bdos properly.
  warmboot();
}
// vim: cc=120 tw=120 et:
