#define DISABLE_CURSOR
#include "NABU-LIB.h"
#include "NabuTrackerV2.h"
#ifndef TARGET_RETRO
#include "RetroNET-Multiplayer.h"
#endif

#include "nabu-games.h"
#include "tetrismp.h"
#include "tetrismp_patterns.h"
#include "tetris_main_theme.h"
#include "tetris_theme_b.h"
#include "tetris_theme_c.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

// The pragma must list width/flag forms too, or the library links without width support.
#pragma printf = "%5u %2u %04x %s"

// The character pattern for a tetris block
unsigned char tetris_block[8] = {0xFE, 0x9E, 0xBE, 0xFE, 0xFE, 0xFE, 0xFE, 0x01};

#ifndef TARGET_RETRO
#define TETRISMP_GAME_ID 26
#endif

#define GAMEMODE_TITLE 0
#define GAMEMODE_PLAYING 1
#define GAMEMODE_GAMEOVER 2
#define GAMEMODE_BANNER 5
#define GAMEMODE_QUIT 255

#define MENU_ONEUP 0
#define MENU_TWOUP 1
#define MENU_QUIT 2

#ifndef TARGET_RETRO
#define MP_SESSION_NAME "TetrisMP" // TODO: This forces there to be only one active game globally on cloud.nabu.ca
#endif

#define GAME_VERSION "V5.0"

#define BLINKY_Y 183
#define BLINKY 3
#define BLINKY_EYES_BLACK 1
#define BLINKY_EYES_R 2
#define BLINKY_EYES_L 2

#ifndef TARGET_RETRO
// Multiplayer packets: a single signed byte on the reliable channel, to the other player.
//   value > 0  garbage lines sent to the opponent (1-4)
//   value < 0  game event
#define EVT_LOSE ((int8_t)-1) // sender topped out (receiver wins)
#define EVT_WIN ((int8_t)-2)  // sender won (receiver loses)

#define OUTCOME_NONE 0
#define OUTCOME_WIN 1
#define OUTCOME_LOSE 2

#define MAX_PENDING 20       // most garbage lines that can be waiting against a player
#define MAX_RAISE 4          // most garbage lines added by a single piece lock
#define GARBAGE_GLYPH 0xD0
#endif

#define BANNER_SECONDS 2
#ifndef TARGET_RETRO
#define POLL_MASK 0x0F // poll the multiplayer status every 16 frames (~267ms); each adapter call blocks the frame.
                       // Packets are only fetched when the status reports rxWaiting > 0.
#endif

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

// Graphics Mode 1 color assignments
uint8_t colors[32] = {
    //  0  08  10  18  20  28  30  38  40  48  50  58  60  68  70  78
       DB, GR, GR, GR, GR, GR, GR, GR, GR, GR, GR, GR, GR, GR, GR, GR,
    // 80  88  90  98  A0  A8  B0  B8  C0  C8  D0  D8  E0  E8  F0  F8
       CY, MA, MG, LR, DR, DB, LY, LB, GR, GR, GR, GR, GR, GR, GR, GR
};


// All the variables declared as globals to avoid too many stack ops

#ifndef TARGET_RETRO
const uint8_t attack_lines[5] = { 0, 0, 1, 2, 4 };
#endif
const uint16_t line_count_score[4] = { 100, 300, 500, 800 };
const uint8_t speeds[21] = {53,49,45,41,37,33,28,22,17,11,10,9,8,7,6,6,5,5,4,4,3};
static bool button_pressed = false;
static bool button_state = false;
static bool down_state = false;
static bool esc_pressed = false;
static bool game_over = false;
#ifndef TARGET_RETRO
static bool mp_mode = false;
#endif
static bool running = true;
static bool space_pressed = false;
static char score_buf[8];
static int8_t bag_cp = 6;
static int8_t tet_r;
static size_t seed = 0;
#ifndef TARGET_RETRO
static uint16_t mp_session_id;
#endif
static uint16_t score = 0;
static uint8_t bag[7] = {0,1,2,3,4,5,6};
static uint16_t banner_timeout = 0;
static uint8_t blinky_x = 0;
static uint8_t current_tet, next_tet;
static uint8_t eyedir = 0;
static uint8_t gamemode = 0;
static uint8_t inkey = 0;
static uint8_t left_pressed = false;
static uint8_t menu_lengths[3] = {3, 3, 4};
static uint8_t menu_locations[3] = {7, 14, 21};
#ifndef TARGET_RETRO
static uint8_t mp_in_packet = 0;
static uint8_t mp_my_id;
#endif
static uint8_t plyr_level = 1;
static uint16_t plyr_lines_cleared = 0;
static uint8_t right_pressed = false;
static uint8_t rotate_ccw_pressed = false;
static uint8_t rotate_cw_pressed = false;
static uint8_t selected_menu = MENU_ONEUP;
static uint8_t speed = 53;
static uint8_t speed_ctr = 53;
#ifndef TARGET_RETRO
static uint8_t result = MP_OK;
#endif
static uint8_t test_x, test_y, test_r;
static uint8_t tetpos_x, tetpos_y;
static uint8_t ticks = 0;
#ifndef TARGET_RETRO
static bool mp_host = false;    // true if this machine created the session
static uint8_t mp_pending = 0;    // garbage lines waiting to land on us (the attack meter)
static uint8_t mp_holes[MAX_PENDING]; // hole column (0-9) of each waiting line; index 0 lands first
static uint8_t mp_outcome = OUTCOME_NONE;
static bool mp_started = false; // true once the 2 player game has begun
#endif
static unsigned char * songs[3] = {(unsigned char*)tetris_main_theme, (unsigned char*)tetris_theme_b, (unsigned char*)tetris_theme_c};
static unsigned char current_song  = 0;


#ifndef TARGET_RETRO
// Filled by mp_status(). The fields this program uses:
//   state        MP_STATE_LOBBY, MP_STATE_IN_GAME, or MP_STATE_ENDED /
//                MP_STATE_CLOSED / MP_STATE_NONE once the session is gone
//   flags        MP_STATUS_* bits; MP_STATUS_IS_HOST is set on the host
//   hostId       the host's player id
//   playerMask   bit n set = player id n is in the session
//   playerCount  how many players are in the session (including me)
//   rxWaiting    packets queued in the adapter for mp_recv() (capped at 255)
// Others: myId, rosterRev, dataRev, chatWaiting, endReason.
MpStatus      _status;
#endif

// initialise the nabu library and display in G1 Graphics mode.
void init() {
  initNABULib();
  nt2_init(tetris_main_theme);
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

#ifndef TARGET_RETRO
  vdp_loadPatternToId(GARBAGE_GLYPH, tetris_block);
#endif

  // Load the sprite patterns
  vdp_loadSpritePatternNameTable(12, sprite_patterns);
}


// Paint the title map and initialise the blinky runner
void paint_title_map() {
  memcpy(_vdp_textBuffer, title_map, 768);
  printAtLocationBuf(0, 23, GAME_VERSION " by productiondave");
  vdp_spriteInit(BLINKY, 1, 0, BLINKY_Y, 6);            // blinky
  vdp_spriteInit(BLINKY_EYES_R, 2, 0, BLINKY_Y, 15);    // eyes-right
  vdp_spriteInit(BLINKY_EYES_BLACK, 4, 0, BLINKY_Y, 1); // eyes-right
  selected_menu = MENU_ONEUP;
  vdp_waitVDPReadyInt();
  vdp_refreshViewPort();
}

// Print the game map
void paint_game_map() {
  memcpy(_vdp_textBuffer, game_map, 768);
  vdp_waitVDPReadyInt();
  vdp_refreshViewPort();
}

// Draw the dotted line around the selected menu item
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

// Clears the dotted line around the selected menu item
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

// Shows a centered banner.  fmt is a printf-style format string; '\n' separates lines (max 3 rows of 32 chars, rows 12-14).
// If wait is true, blocks until a key is pressed, otherwise shows for about a second.
static char banner_buf[129];
void display_banner(bool wait, char *fmt, ...) {
  char line[33];
  char *text = banner_buf;
  uint8_t len, row = 12;
  va_list ap;

  va_start(ap, fmt);
  vsprintf(banner_buf, fmt, ap);
  va_end(ap);

  gamemode = GAMEMODE_BANNER;
  memset(&_vdp_textBuffer[12*32], ' ', 3*32); // rows 12-14 only; row 16 is left alone

  while (*text && row < 15) {
    len = 0;
    while (*text && *text != '\n' && len < 32)
      line[len++] = *text++;
    line[len] = 0;
    if (*text == '\n') text++;
    centerText(line, row++);
  }
  vdp_waitVDPReadyInt();
  vdp_refreshViewPort();
  if (wait) {
     while (!getKey());
     gamemode = GAMEMODE_TITLE;
     paint_title_map();
     blinky_x = 0;
  } else {
    banner_timeout = BANNER_SECONDS * 60;
    vdp_waitVDPReadyInt();
    vdp_refreshViewPort();
    while (banner_timeout-- > 0)
      vdp_waitVDPReadyInt();
    gamemode = GAMEMODE_TITLE;
  }
}

// Animates the blinky runner.  It moves from left to right and lands on the copyright symbol.
// It then starts looking shifty.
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

// Scan keyboard input and set variables accordingly.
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

// Scans the joystick input and sets the same variables as for get_keyboard_input()
// Note: depending on which order these are called in, one will override the other as they update the same variables.
void get_joystick_input() {
  if ((ticks & 0x03) == 0x03) {
    uint8_t j;
    j = getJoyStatus(0);
    if (j & Joy_Left) {
      left_pressed = true;
    } else if (j & Joy_Right) {
      right_pressed = true;
    }

    if (j & Joy_Down) {
      if (!down_state) {
        space_pressed = true;
        down_state = true;
      }
    } else {
      down_state = false;
    }

    if (j & Joy_Button) {
      if (!button_state) {
        rotate_cw_pressed = true;
        button_pressed = true;
        button_state = true;
      }
    } else {
      button_state = false;
    }
  }
}



#ifndef TARGET_RETRO
// TODO: Multiplayer code
bool mp_init_multiplayer() {
  if (!mp_isSupported()) return false;
  result = mp_init(TETRISMP_GAME_ID);
  return result == MP_OK;
}
#endif

// Tetris game logic: Test if the given shape with it's base coordinates and orientation will fit on the playfield.
// Returns true if it will, false if not.
bool _shape_fits(uint8_t t, int8_t x, int8_t y, int8_t r) {
  const int8_t *rots = &piece_shapes[t][r][0][0];
  uint8_t i;
  for (i = 0; i < 4; ++i) {
    int8_t cx = x + *rots++;
    int8_t cy = y + *rots++;
    if (cy < 0 || cy > 23 || cx < 0 || cx > 31) return false;
    if (_vdp_textBuffer[(uint16_t)cy * 32 + cx] != ' ')
      return false;
  }
  return true;
}

// Tetris game logic: Draws the given shape into the frame buffer at the provided coordinates and rotation.
// Called by both drawtet() and erasetet()
void _paint(uint8_t t, uint8_t glyph, uint8_t x, uint8_t y, int8_t r) {
  const int8_t *rots = &piece_shapes[t][r][0][0];
  uint8_t i;
  for (i = 0; i < 4; ++i) {
    int8_t sx = *rots++;
    int8_t sy = *rots++;
    _vdp_textBuffer[(y + sy) * 32 + x + sx] = glyph;
  }
}

// Tetris game logic: calculats the glyph to use (which color) based on the given shape in 't'.  Passes that with the
// other coordinates and rotation values to _paint.
void drawtet(uint8_t t, uint8_t x, uint8_t y, int8_t r) {
  _paint(t, (t * 8) + 0x80, x, y, r);
}

// Tetris game logic: calls _pain with a space character for the glyph to erase the shape 't' at the given coordinates and
// rotation.
void erasetet(uint8_t t, uint8_t x, uint8_t y, int8_t r) {
  _paint(t, 0x20, x, y, r);
}

// Tetris game logic: Moves a shape left and right.  Checks if it will fit in the new location.  If it will, the shape
// at the existing location is erased then drawn again at the new location.  Does not handle rotation.
bool move_tet() {
  erasetet(current_tet, tetpos_x, tetpos_y, tet_r);
  if (_shape_fits(current_tet, test_x, test_y, test_r)) {
    tetpos_x = test_x;
    tetpos_y = test_y;
    tet_r    = test_r;
    drawtet(current_tet, tetpos_x, tetpos_y, tet_r);
    return true;
  } else {
    drawtet(current_tet, tetpos_x, tetpos_y, tet_r);
    return false;
  }
}

// Tetris game logic: SRS rotation.  dir is +1 for clockwise, -1 for counter-clockwise. Tries the plain rotation first,
// then each of the 4 wall kick offsets.
bool rotate_tet(int8_t dir) {
  uint8_t nr = (tet_r + dir) & 3;
  // wall_kicks transition order: 0>1 1>0 1>2 2>1 2>3 3>2 3>0 0>3
  // if (dir > 0) {
  //     idx = tet_r * 2;
  // } else {
  //     idx = tet_r * 2;
  //     idx = idx + 7;      // same as subtracting 1, modulo 8
  //     idx = idx & 7;      // wrap into the range 0..7
  // }
  //
  // If dir > 0, the index is tet_r * 2. Otherwise it is tet_r * 2 - 1, wrapped so that -1 becomes 7.
  //
  // Adding 7 and masking with & 7 is the same as subtracting 1 modulo 8. It avoids a negative value on an unsigned
  // type, and it's cheap on a Z80.
  uint8_t idx = (dir > 0) ? (tet_r << 1) : (((tet_r << 1) + 7) & 7);
  const int8_t *k = &wall_kicks[current_tet][idx][0][0];
  int8_t dx = 0, dy = 0;
  uint8_t i;

  erasetet(current_tet, tetpos_x, tetpos_y, tet_r);
  for (i = 0;; ++i) { // i == 0 is the plain, no-kick test
    if (_shape_fits(current_tet, tetpos_x + dx, tetpos_y + dy, nr)) {
      tetpos_x += dx;
      tetpos_y += dy;
      tet_r = nr;
      drawtet(current_tet, tetpos_x, tetpos_y, tet_r);
      return true;
    }
    if (i == 4 || current_tet == O) break;
    dx = *k++;
    dy = *k++;
  }
  drawtet(current_tet, tetpos_x, tetpos_y, tet_r); // failed: restore
  return false;
}

// Tetris game logic: Drops tet by one cell.  If tet collides, then return true, else return false
bool drop_tet() {
  if (speed_ctr-- == 0) {
    test_y ++;
    speed_ctr = speed;
    return move_tet();
  }
  return true;
}

// Draws score, level and lines cleared into the stats panel.
void update_stats() {
  sprintf(score_buf, "%5u", score);
  printAtLocationBuf(23, 10, score_buf);
  sprintf(score_buf, "%2u", plyr_level);
  printAtLocationBuf(23, 18, score_buf);
  sprintf(score_buf, "%5u", plyr_lines_cleared);
  printAtLocationBuf(23, 22, score_buf);
}

// Tetris game logic: drops the tet all the way down as quickly as possible.  Accumulates score as it goes.  Score is
// increased by 1 for every cell dropped plus 1 at the end.
void hard_drop_tet() {
  nt2_sfx(tetris_main_theme, TETRIS_MAIN_THEME_SFX_DROP, 2);
  //playNoteEnvelope(1,24,15);
  uint8_t cells_dropped = 0;
  do {
    test_y ++;
    cells_dropped ++;
    vdp_waitVDPReadyInt();
    nt2_tick();
    vdp_refreshViewPort();
  } while (move_tet());
  score += cells_dropped + 1;
  update_stats();
}

// Tetris game logic: when a line is cleared, drop all the lines above down one cell.
void drop_all(uint8_t row) {
  for (uint8_t i = row; i > 2; --i) {
    for (uint8_t j = 11; j < 21; ++j) {
      _vdp_textBuffer[i*32 + j] = _vdp_textBuffer[(i-1)*32 + j];
    }
  }
  for (uint8_t j = 11; j < 21; ++j) {
    _vdp_textBuffer[2*32 + j] = ' ';
  }
}

#ifndef TARGET_RETRO
// Multiplayer game logic: moves all the lines up by n cells to make room at the bottom for n "garbage" rows.  Each
// garbage row is solid except for one random hole.  Anything pushed off the top ends the game.
void raise_all(uint8_t n) {
  uint8_t r, c, k, hole;
  for (r = 2; r < 2 + n; ++r) {
    for (c = 11; c < 21; ++c) {
      if (_vdp_textBuffer[r*32 + c] != ' ') game_over = true;
    }
  }
  for (r = 2; r + n < 24; ++r) {
    memcpy(&_vdp_textBuffer[r*32 + 11], &_vdp_textBuffer[(r+n)*32 + 11], 10);
  }
  // the oldest waiting line (index 0) becomes the bottom row, matching the attack meter
  for (k = 0; k < n; ++k) {
    r = 23 - k;
    hole = 11 + mp_holes[k];
    for (c = 11; c < 21; ++c) {
      _vdp_textBuffer[r*32 + c] = (c == hole) ? ' ' : GARBAGE_GLYPH;
    }
  }
}

// Multiplayer game logic: removes the n oldest waiting garbage lines from the queue.
void pending_drop(uint8_t n) {
  if (n > mp_pending) n = mp_pending;
  mp_pending -= n;
  memmove(mp_holes, mp_holes + n, mp_pending);
}

// Multiplayer game logic: draws the attack meter in columns 0-9, rows 2-23.  Each waiting garbage line is a row of
// gray blocks with its hole, the oldest at the bottom.
void draw_meter() {
  uint8_t r, c, i;
  for (r = 2; r < 24; ++r) {
    i = 23 - r;
    for (c = 0; c < 10; ++c) {
      _vdp_textBuffer[r*32 + c] = (i < mp_pending && c != mp_holes[i]) ? GARBAGE_GLYPH : ' ';
    }
  }
}

// Multiplayer: sends a single byte packet to the other player (lines > 0, or an EVT_* event < 0).
void mp_send_packet(int8_t value) {
  uint8_t pkt = (uint8_t)value; // the library takes unsigned bytes
  mp_send(MP_TARGET_OTHERS, MP_CHANNEL_RELIABLE, 1, &pkt);
}

// Multiplayer: handles the packets waiting from the other player.
void mp_receive() {
  uint8_t buf[4], from, channel, n = 0, k;
  int8_t v;
  while (n++ < 4 && mp_recv(buf, sizeof(buf), &from, &channel) >= 1) {
    v = (int8_t)buf[0];
    if (v > 0) {
      for (k = v > 4 ? 4 : v; k > 0 && mp_pending < MAX_PENDING; --k)
        mp_holes[mp_pending++] = rand() % 10;
      draw_meter();
    } else if (mp_outcome == OUTCOME_NONE) {
      if (v == EVT_LOSE) {
        mp_outcome = OUTCOME_WIN;
        game_over = true;
      } else if (v == EVT_WIN) {
        mp_outcome = OUTCOME_LOSE;
        game_over = true;
      }
    }
  }
}
#endif

// Tetris game logic: Check if a line complete and clear it.  Count lines cleared and move the remaining pieces down by
// that many lines.  Calculate score for number of cleared lines and update the level if another 10 lines has been
// cleared.  Increase speed when level updates.
uint8_t clear_lines() {
  uint8_t i = 23;
  uint8_t line_count = 0;  // number of lines cleared this turn.
  while (i > 2) {
    bool line_cleared = true;
    for (uint8_t j = 11; j < 21; ++j) {
      if (_vdp_textBuffer[i*32 + j] == ' ') {
        line_cleared = false;
        break;
      }
    }
    if (line_cleared) {
      line_count ++;
      drop_all(i);  // row i now holds the old row i-1: re-test it
    } else {
      --i;
    }
  }

  if (line_count > 0) {
    if (line_count == 4) {
      nt2_sfx(tetris_main_theme, TETRIS_MAIN_THEME_SFX_TETRIS, 2);
    } else {
      nt2_sfx(tetris_main_theme, TETRIS_MAIN_THEME_SFX_CLEAR, 2);
    }
    uint8_t old_tens = plyr_lines_cleared / 10;
    plyr_lines_cleared += line_count;
    score += line_count_score[line_count - 1];
    if ((plyr_lines_cleared / 10) != old_tens) {
      plyr_level ++;
      speed = speeds[(plyr_level > 21 ? 21 : plyr_level) - 1];
    }
    update_stats();
  }
  return line_count;
}

void new_tet(void);

// Called when the current piece has landed.  Clears lines, then in a 2 player game: a clear of N lines cancels up to N
// garbage lines waiting against us and sends any attack left over, and a lock with no clear lets the waiting garbage land.
void lock_piece() {
#ifdef TARGET_RETRO
  clear_lines();
#else
  uint8_t lines = clear_lines();
  if (mp_started) {
    if (lines > 0) {
      uint8_t atk = attack_lines[lines];
      if (mp_pending > 0) {
        // A clear of N lines removes N waiting garbage lines; any attack strength left over is sent.
        uint8_t cancel = (lines < mp_pending) ? lines : mp_pending;
        pending_drop(cancel);
        atk = (atk > cancel) ? atk - cancel : 0;
      }
      if (atk > 0) mp_send_packet((int8_t)atk);
    } else if (mp_pending > 0) {
      uint8_t n = (mp_pending < MAX_RAISE) ? mp_pending : MAX_RAISE;
      raise_all(n);
      pending_drop(n);
    }
    draw_meter();
  }
#endif
  new_tet();
}

// Tetris game logic: Bag of 7 selection mechanism for finding the next tetris block.  Shapes are selected randomly,
// until the bag is empty.  Once empty, the bag is filled again and shape selection continues.  This means tha every
// shape type will be selected without there being any repeats.  It works like the bag of scrablle pieces.
int new_block(void) {
  if (bag_cp < 0) bag_cp = 6;
  int pos = rand() % (bag_cp + 1);
  int current_item = bag[pos];
  bag[pos] = bag[bag_cp];
  bag[bag_cp] = current_item;
  bag_cp --;
  return current_item;
}

// Tetris game logic: make the next shape the current shape and select a new next shape.  Draw it on the next shape UI
// areas.
void new_tet() {
  current_tet = next_tet;
  next_tet = new_block();
  erasetet(current_tet, 26,4,0);
  drawtet(next_tet, 26, 4, 0);
  tetpos_x = 15;
  tetpos_y = 2;
  tet_r = R0;
  // game over: the new piece has no room to spawn
  if (!_shape_fits(current_tet, tetpos_x, tetpos_y, tet_r)) {
    game_over = true;
  }
  drawtet(current_tet, tetpos_x, tetpos_y, tet_r);
}

// Writes a label centered in the 10 column meter panel (columns 0-9), clearing whatever was there.
static void meter_label_line(uint8_t row, char *text) {
  memset(&_vdp_textBuffer[row * 32], ' ', 10);
  printAtLocationBuf((10 - strlen(text)) / 2, row, text);
}

// Sets the label above the attack meter to match the current game type.
void update_meter_label() {
#ifndef TARGET_RETRO
  if (!mp_mode) {
#endif
    meter_label_line(0, "SINGLE");
    meter_label_line(1, "PLAYER");
#ifndef TARGET_RETRO
  } else if (mp_host && !mp_started) {
    meter_label_line(0, "WAITING");
    meter_label_line(1, "PLAYER TWO");
  } else {
    meter_label_line(0, "ATTACK");
    meter_label_line(1, "METER");
  }
#endif
}

void start_new_game() {
  gamemode = GAMEMODE_PLAYING;
  srand(seed);
  vdp_disableSprite(BLINKY);
  vdp_disableSprite(BLINKY_EYES_BLACK);
  vdp_disableSprite(BLINKY_EYES_L);
  vdp_disableSprite(BLINKY_EYES_R);
  paint_game_map();
  update_meter_label();
  score = 0;
  plyr_lines_cleared = 0;
  plyr_level = 1;
  speed = speeds[0];
  speed_ctr = speed;
  bag_cp = 6;
  game_over = false;
#ifndef TARGET_RETRO
  mp_outcome = OUTCOME_NONE;
  mp_pending = 0;
  draw_meter();
#endif
  update_stats();
  next_tet = new_block();
  new_tet();
  current_song = 0;
  nt2_init(tetris_main_theme); // Always start on main theme.
}

#ifndef TARGET_RETRO
// True while a joining player waits for the host to start the game.  The music stays off during this time.
static bool joiner_waiting() {
  return mp_mode && !mp_host && !mp_started;
}

// Leaves the multiplayer session (if any) and clears the multiplayer state.  If we are the host this removes the
// session from the server, so no stale host is left behind.
void mp_leave_game() {
  if (mp_mode) mp_shutdown();
  mp_mode = false;
  mp_host = false;
  mp_started = false;
}

// Returns the id of the TetrisMP session on the server, or 0 if there isn't one.
uint16_t find_session() {
  uint8_t count = 0, i;
  MpSessionInfo info;
  if (mp_listSessions(MP_LIST_ALL, &count) != MP_OK) return 0;
  for (i = 0; i < count; i++) {
    mp_getSessionInfo(i, &info);
    if (info.sessionId != 0 && strncmp((char *)info.name, MP_SESSION_NAME, sizeof(info.name)) == 0)
      return info.sessionId;
  }
  return 0;
}

// Two player entry point.  If a session already exists we join it, otherwise we create it and become the host.
// Either way we go straight into a game; the host's game restarts when the second player arrives.
void gamemode_2p() {
  uint16_t sid;

  if (!mp_isSupported()) {
    display_banner(true, "MP: MODE NOT SUPPORTED\nUpdate your Internet Adapter\n(Press a key)");
    return;
  }
  centerText("*** PLEASE WAIT ***", 16);
  vdp_waitVDPReadyInt();
  vdp_refreshViewPort();

  if (!mp_init_multiplayer()) {
    display_banner(true, "MP: COULD NOT INIT\n%s\n(Press a key)", mp_resultName(result));
    mp_shutdown();
    return;
  }

  sid = find_session();
  if (sid != 0) {
    result = mp_join(sid, NULL, "PLAYER", &mp_my_id);
    if (result != MP_OK) {
      display_banner(true, "MP: COULD NOT JOIN\n%s\n(Press a key)", mp_resultName(result));
      mp_shutdown();
      return;
    }
    mp_host = false;
  } else {
    result = mp_create(2, MP_FLAG_NO_DISCORD, NULL, NULL, MP_SESSION_NAME, "Multiplayer Tetris", &mp_session_id, &mp_my_id);
    if (result != MP_OK) {
      display_banner(true, "MP: COULD NOT CREATE GAME\n%s\n(Press a key)", mp_resultName(result));
      mp_shutdown();
      return;
    }
    mp_host = true;
  }
  mp_mode = true;
  mp_started = false;
  if (mp_host) {
    start_new_game(); // host plays solo until the second player arrives
  } else {
    // Joiner: show the game screen with a banner and wait for the host to start the game.
    nt2_stop(); // silence the music completely while we wait
    current_song = 0;
    paint_game_map();
    update_meter_label();
    display_banner(false, "GAME STARTING");
    gamemode = GAMEMODE_PLAYING;
  }
}

// Polls the multiplayer session while playing.  The host starts the game when the second player arrives; the joiner
// restarts when it sees the game start.  Each side plays its own seed.  Returns false if the session ended and we are
// back at the title screen.
bool mp_poll() {
  if (!mp_mode || (ticks & POLL_MASK) != 0) return true;

  mp_status(&_status);

  if (_status.state == MP_STATE_CLOSED || _status.state == MP_STATE_ENDED || _status.state == MP_STATE_NONE) {
    // A loser sends GAME_OVER and then leaves, which closes the session.  If that happens mid-game we are the winner,
    // not the victim of a dropped connection.
    if (mp_started && mp_outcome == OUTCOME_NONE) {
      mp_receive(); // pick up a GAME_OVER (and attacks) that may still be queued
      if (mp_outcome == OUTCOME_NONE) mp_outcome = OUTCOME_WIN;
      game_over = true;
      return true;
    }
    mp_leave_game();
    nt2_stop();
    display_banner(true, "MP: SESSION CLOSED\n(Press a key)");
    return false;
  }

  if (mp_started && _status.playerCount < 2 && mp_outcome == OUTCOME_NONE) {
    mp_outcome = OUTCOME_WIN; // opponent left mid-game
    game_over = true;
    return true;
  }

  if (!mp_started) {
    if (mp_host && _status.state == MP_STATE_LOBBY && _status.playerCount == 2) {
      result = mp_start();
      // The server may already have started the game itself (e.g. the other player marked ready), which is fine.
      if (result != MP_OK && result != MP_ERR_STARTED) {
        mp_leave_game();
        nt2_stop();
        display_banner(true, "MP: COULD NOT START GAME\n%s\n(Press a key)", mp_resultName(result));
        return false;
      }
      mp_status(&_status); // pick up the new state right away
    }
    if (_status.state == MP_STATE_IN_GAME) {
      mp_started = true;
      if (mp_host) {
        nt2_stop(); // silence the music while the banner is up; start_new_game() restarts it from the main theme
        current_song = 0;
        display_banner(false, "PLAYER 2 JOINED");
      }
      start_new_game(); // true multiplayer game begins: repaints the screen and resets the board
    }
  }
  return true;
}
#endif

// Menu logic: the title menu animations, menu selection logic, player notifications and mode selection.
void gamemode_title() {
  get_keyboard_input();
  get_joystick_input();
  seed ++;

  if (right_pressed && selected_menu < MENU_QUIT) {
    clear_menu_highlight();
    selected_menu += 1;
    menu_highlight();
  } else if (left_pressed && selected_menu > MENU_ONEUP) {
    clear_menu_highlight();
    selected_menu -= 1;
    menu_highlight();
  } else if (space_pressed || button_pressed) {
    switch (selected_menu) {
    case MENU_QUIT:
      gamemode = GAMEMODE_QUIT;
      break;
    case MENU_ONEUP:
      start_new_game();
      break;
    case MENU_TWOUP:
#ifdef TARGET_RETRO
      display_banner(true, "MULTIPLAYER NOT SUPPORTED\n(Press a key)");
#else
      gamemode_2p();
#endif
      break;
    }
  }
  // escape to quit is a core featue of productiondave games.
  if (esc_pressed) {
    gamemode = GAMEMODE_QUIT;
  }
}

void gamemode_playing() {
#ifndef TARGET_RETRO
  if (!mp_poll()) return;

  // Joiner waiting for the host to start: nothing to play yet, only ESC to leave.
  if (joiner_waiting()) {
    get_keyboard_input();
    if (esc_pressed) {
      mp_leave_game();
      nt2_stop();
      gamemode = GAMEMODE_TITLE;
      paint_title_map();
      blinky_x = 0;
    }
    return;
  }

  if (mp_started && (ticks & POLL_MASK) == 0 && _status.rxWaiting > 0) mp_receive(); // _status was refreshed by mp_poll() this frame
  if (game_over) { // opponent declared the game over
    nt2_stop();
    gamemode = GAMEMODE_GAMEOVER;
    return;
  }
#endif

  get_keyboard_input();
  get_joystick_input();

  // each move only changes one axis, so start from the current state
  test_x = tetpos_x;
  test_y = tetpos_y;
  test_r = tet_r;

  if (right_pressed) {
    test_x = tetpos_x + 1; 
    move_tet();
  } else if (left_pressed) {
    test_x = tetpos_x - 1;
    move_tet();
  } else if (rotate_ccw_pressed) {
    rotate_tet(-1);
  } else if (rotate_cw_pressed) {
    rotate_tet(1);
  } else if (space_pressed) {
    hard_drop_tet();
    lock_piece();  // force new tet - no ability to move tet after hard drop.
  } else if (esc_pressed) {
#ifndef TARGET_RETRO
    mp_leave_game();
#endif
    nt2_stop();
    gamemode = GAMEMODE_TITLE;
    paint_title_map();
    blinky_x = 0;
  }
  // a blocked move or a kicked rotation leaves test_* stale; resync
  // so gravity doesn't apply a leftover x/r offset.
  test_x = tetpos_x;
  test_y = tetpos_y;
  test_r = tet_r;
  if (!drop_tet()) {
    lock_piece();
  }
  if (game_over) {
#ifndef TARGET_RETRO
    if (mp_started && mp_outcome == OUTCOME_NONE) {
      mp_outcome = OUTCOME_LOSE;
      mp_send_packet(EVT_LOSE);
    }
#endif
    nt2_stop();
    gamemode = GAMEMODE_GAMEOVER;
  }
}



// main entry point of the application.
void main() {
  init();
  paint_title_map();

  // MAIN GAME LOOP
  while (running) {

    esc_pressed = false;
    space_pressed = false;
    left_pressed = false;
    right_pressed = false;
    rotate_ccw_pressed = false;
    rotate_cw_pressed = false;
    button_pressed = false;

    switch (gamemode) {
      case GAMEMODE_TITLE:
        animate_blinky();
        gamemode_title();
        break;
      case GAMEMODE_PLAYING:
#ifndef TARGET_RETRO
        if (!joiner_waiting())
#endif
          nt2_tick();
        gamemode_playing();
        break;
      case GAMEMODE_GAMEOVER:
#ifdef TARGET_RETRO
        display_banner(true, "GAME OVER\nPRESS ANY KEY TO RETURN TO MAIN MENU");
#else
        {
          uint8_t outcome = mp_outcome;
          mp_leave_game();
          if (outcome == OUTCOME_WIN)
            display_banner(true, "YOU WIN!\nPRESS ANY KEY TO RETURN TO MAIN MENU");
          else if (outcome == OUTCOME_LOSE)
            display_banner(true, "YOU LOSE\nPRESS ANY KEY TO RETURN TO MAIN MENU");
          else
            display_banner(true, "GAME OVER\nPRESS ANY KEY TO RETURN TO MAIN MENU");
        }
        mp_outcome = OUTCOME_NONE;
#endif
        game_over = false;
        gamemode = GAMEMODE_TITLE;
        break;
      case GAMEMODE_QUIT:
        running = false;
#ifndef TARGET_RETRO
        mp_shutdown();
#endif
      default:
        break;
    }

#ifdef TARGET_RETRO
    if (!nt2_isPlaying()) {
#else
    if (!joiner_waiting() && !nt2_isPlaying()) {
#endif
      if (current_song < 2) current_song ++;
      else current_song = 0;
      nt2_init(songs[current_song]);
    }
    vdp_waitVDPReadyInt();
    vdp_refreshViewPort();
      // Ticks apply to all game modes.  They are used to mark various counters and timers
      // thorught the game loop.
    ticks++;
  }
  // ALWAYS hard reset to exit.  Restores textmode and bdos properly.
#if BIN_TYPE==BIN_HOMEBREW
  hardReset();
#else
  vdp_disableVDPReadyInt();
  __asm
    jp 0;
  __endasm;
#endif
}
// vim: cc=120 tw=120 et:
