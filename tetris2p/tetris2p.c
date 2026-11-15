#include "nabu-games.h"
#define DISABLE_CURSOR

#include "tetris2p.h"
#include "tetris2p_patterns.h"
#include "NABU-LIB.h"
#include "RetroNET-Multiplayer.h"
#include <string.h>

unsigned char tetris_block[8] = {0xFE, 0x9E, 0xBE, 0xFE, 0xFE, 0xFE, 0xFE, 0x01};
unsigned char clear_block[8] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

#define GAMEMODE_TITLE 0
#define GAMEMODE_PLAYING 1
#define GAMEMODE_GAMEOVER 2
#define GAMEMODE_MP 3

static uint8_t gamemode = 0;
static bool mp_mode = false;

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
       DB, GR, GR, GR, GR, GR, GR, GR, GR, GR, GR, GR, GR, GR, GR, GR,
    // 80  88  90  98  A0  A8  B0  B8  C0  C8  D0  D8  E0  E8  F0  F8
       CY, MA, MG, LR, DR, DB, LY, LB, GR, GR, GR, GR, GR, GR, GR, GR
};

static uint8_t ticks = 0;
static uint8_t inkey = 0;
static bool esc_pressed = false;
static bool space_pressed = false;
static uint8_t tetpos_x, tetpos_y;
static int8_t tet_r;
static uint8_t test_x, test_y, test_r;
static uint8_t current_tet, next_tet;
static size_t seed = 0;


#define BLINKY_Y 183
#define BLINKY 3
#define BLINKY_EYES_BLACK 1
#define BLINKY_EYES_R 2
#define BLINKY_EYES_L 2

#define I 0
#define T 1
#define Z 2
#define S 3
#define L 4
#define J 5
#define O 6

#define R0 0
#define R1 1
#define R2 2
#define R3 3

// initialise the nabu library and display in G1 Graphics mode.
void init() {
  initNABULib();
  vdp_clearVRAM();
  vdp_initG1Mode(VDP_DARK_YELLOW, true, false, false, false);
  vdp_enableVDPReadyInt();
  vdp_loadPatternTable(tetris_patterns, 0x628);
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
  memcpy(_vdp_textBuffer, game_map, 768);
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
    case 'z':
    case 'Z':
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
static uint8_t js_cooldown = 3;

void get_joystick_input() {
  if (js_cooldown-- == 0) {  // limit joystick input to once eveery second frame.
    uint8_t j;
    js_cooldown = 3;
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
}

static uint8_t mp_in_packet = 0;
void get_mp_in_packet() {
  mp_in_packet = 0;
}

void send_mp_out_packet() {
  ;;
}

static bool _shape_fits(uint8_t t, uint8_t x, uint8_t y, int8_t r) {
  const int8_t *rots = &piece_shapes[t][r][0][0];
  uint8_t i;
  for (i = 0; i < 4; ++i) {
    int8_t sx = *rots++;
    int8_t sy = *rots++;
    if (y + sy > 23) return false;
    if (_vdp_textBuffer[(y + sy) * 32 + x + sx] != ' ')
      return false;
  }
  return true;
}

static void _paint(uint8_t t, uint8_t glyph, uint8_t x, uint8_t y, int8_t r) {
  const int8_t *rots = &piece_shapes[t][r][0][0];
  uint8_t i;
  for (i = 0; i < 4; ++i) {
    int8_t sx = *rots++;
    int8_t sy = *rots++;
    _vdp_textBuffer[(y + sy) * 32 + x + sx] = glyph;
  }
}

void drawtet(uint8_t t, uint8_t x, uint8_t y, int8_t r) {
  _paint(t, (t * 8) + 0x80, x, y, r);
}

void erasetet(uint8_t t, uint8_t x, uint8_t y, int8_t r) {
  _paint(t, 0x20, x, y, r);
}


void move_tet() {
  erasetet(current_tet, tetpos_x, tetpos_y, tet_r);
  if (_shape_fits(current_tet, test_x, test_y, test_r)) {
    tetpos_x = test_x;
    tetpos_y = test_y;
    tet_r    = test_r;
    drawtet(current_tet, tetpos_x, tetpos_y, tet_r);
  } else {
    drawtet(current_tet, tetpos_x, tetpos_y, tet_r);
  }
}

uint8_t bag[7] = {0,1,2,3,4,5,6};
int8_t bag_cp = 6;

int new_block(void) {
  if (bag_cp < 0) bag_cp = 6;
  int pos = rand() % (bag_cp + 1);
  int current_item = bag[pos];
  bag[pos] = bag[bag_cp];
  bag[bag_cp] = current_item;
  bag_cp --;
  return current_item;
}

bool update_menu() {
  get_keyboard_input();
  get_joystick_input();

  if (right_pressed && selected_menu < MENU_QUIT) {
    clear_menu_highlight();
    selected_menu += 1;
    menu_highlight();
  } else if (left_pressed && selected_menu > MENU_HOST) {
    clear_menu_highlight();
    selected_menu -= 1;
    menu_highlight();
  } else if (selected_menu == MENU_QUIT) {
    if (space_pressed) {
      return false;
    } else if (button_pressed) {
      return false;
    }
  } else if (selected_menu == MENU_ONEUP) {
    if (space_pressed || button_pressed) {
      gamemode = GAMEMODE_PLAYING;
      srand(seed);
      vdp_disableSprite(BLINKY);
      vdp_disableSprite(BLINKY_EYES_BLACK);
      vdp_disableSprite(BLINKY_EYES_L);
      vdp_disableSprite(BLINKY_EYES_R);
      init_oneup_game();
      next_tet = new_block();
      erasetet(current_tet, 26,4,R0);
      drawtet(next_tet, 26, 4, R0);
      current_tet = next_tet;
      tetpos_x = 15;
      tetpos_y = 2;
      tet_r = R0;
      mp_mode = false;
    }
  } else if (selected_menu == MENU_HOST) {
    if (space_pressed || button_pressed) {
      if (!mp_isSupported()) {
        centerText("MUTIPLAYER MODE NOT SUPPORTED", 14);
        centerText("Update your Internet Adapter", 15);
      } else {
        centerText("Starting new multiplayer game", 14);
        // Here is where mp_create is called.
        mp_mode = true;
      }
    }
  }
  // escape to quit is a core featue of productiondave games.
  if (esc_pressed) {
    return false;
  } else {
    return true;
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


    if ((gamemode == GAMEMODE_PLAYING) && mp_mode) {
      get_mp_in_packet();
    }

    if (gamemode == GAMEMODE_TITLE) {
      animate_blinky();
      if (!update_menu()) {
        break;
      }
      vdp_waitVDPReadyInt();
      vdp_refreshViewPort();
    } else if (gamemode == GAMEMODE_PLAYING) {

      get_keyboard_input();
      get_joystick_input();

      if (right_pressed) {
        test_x = tetpos_x + 1; 
        move_tet();
      } else if (left_pressed) {
        test_x = tetpos_x - 1;
        move_tet();
      } else if (rotate_ccw_pressed) {
        test_r = (tet_r == 0) ? 3 : tet_r - 1;
        move_tet();
      } else if (rotate_cw_pressed) {
        test_r = (tet_r == 3) ? 0 : tet_r + 1;
        move_tet();
      } else if (space_pressed) {
        ;
        ;
      } else if (esc_pressed) {
        gamemode = GAMEMODE_TITLE;
        title();
        blinky_x = 0;
      }
      vdp_waitVDPReadyInt();
      vdp_refreshViewPort();
    }

    ticks++;
    seed ++;
    ticks = ticks & 0x3F;
  }
  // ALWAYS WARMBOOT to exit.  Restores textmode and bdos properly.
  warmboot();
}
// vim: cc=120 tw=120 et:
