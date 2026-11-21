#define DISABLE_CURSOR
#include "NABU-LIB.h"
#include "NabuTrackerV2.h"
#include "RetroNET-Multiplayer.h"

#include "nabu-games.h"
#include "tetris2p.h"
#include "tetris2p_patterns.h"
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

#define TETRISMP_GAME_ID 26

#define GAMEMODE_TITLE 0
#define GAMEMODE_PLAYING 1
#define GAMEMODE_GAMEOVER 2
#define GAMEMODE_JOINING 3
#define GAMEMODE_HOSTING 4
#define GAMEMODE_BANNER 5
#define GAMEMODE_WAITING 6
#define GAMEMODE_QUIT 255

#define MENU_HOST 0
#define MENU_JOIN 1
#define MENU_ONEUP 2
#define MENU_QUIT 3

#define BLINKY_Y 183
#define BLINKY 3
#define BLINKY_EYES_BLACK 1
#define BLINKY_EYES_R 2
#define BLINKY_EYES_L 2

#define POLL_FRAMES 30 // poll every 1/2 second
#define WAIT_ATTEMPTS 60 // timout after 30 seconds.  TODO: Make this longer for production.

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


const uint16_t line_count_score[4] = { 100, 300, 500, 800 };
const uint8_t speeds[21] = {53,49,45,41,37,33,28,22,17,11,10,9,8,7,6,6,5,5,4,4,3};
static bool button_pressed = false;
static bool button_state = false;
static bool down_state = false;
static bool esc_pressed = false;
static bool game_over = false;
static bool mp_mode = false;
static bool running = true;
static bool space_pressed = false;
static char score_buf[8];
static int8_t bag_cp = 6;
static int8_t tet_r;
static size_t seed = 0;
static uint16_t mp_session_id;
static uint16_t score = 0;
static uint8_t bag[7] = {0,1,2,3,4,5,6};
static uint8_t banner_timeout = 0;
static uint8_t blinky_x = 0;
static uint8_t current_tet, next_tet;
static uint8_t eyedir = 0;
static uint8_t gamemode = 0;
static uint8_t hourglass_frame = 12; // NOTE: CHECK THIS
static uint8_t inkey = 0;
static uint8_t left_pressed = false;
static uint8_t menu_lengths[4] = {4, 4, 3, 4};
static uint8_t menu_locations[4] = {5, 12, 18, 23};
static uint8_t mp_in_packet = 0;
static uint8_t mp_my_id;
static uint8_t plyr_level = 1;
static uint16_t plyr_lines_cleared = 0;
static uint8_t right_pressed = false;
static uint8_t rotate_ccw_pressed = false;
static uint8_t rotate_cw_pressed = false;
static uint8_t selected_menu = MENU_HOST;
static uint8_t speed = 53;
static uint8_t speed_ctr = 53;
static uint8_t result = MP_OK;
static uint8_t test_x, test_y, test_r;
static uint8_t tetpos_x, tetpos_y;
static uint8_t ticks = 0;
static uint16_t wait_attempts = 0;
static unsigned char * songs[3] = {(unsigned char*)tetris_main_theme, (unsigned char*)tetris_theme_b, (unsigned char*)tetris_theme_c};
static unsigned char current_song  = 0;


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

// Filled by mp_getStartInfo() once the game starts. Fields used: seed (identical
// on every machine) and startTime (different for every start, so it tells one game
// from the next). All zero before the first start.
MpStartInfo   _start;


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

  // Load the sprite patterns
  vdp_loadSpritePatternNameTable(12, sprite_patterns);
}


// Paint the title map and initialise the blinky runner
void paint_title_map() {
  memcpy(_vdp_textBuffer, title_map, 768);
  vdp_spriteInit(BLINKY, 1, 0, BLINKY_Y, 6);            // blinky
  vdp_spriteInit(BLINKY_EYES_R, 2, 0, BLINKY_Y, 15);    // eyes-right
  vdp_spriteInit(BLINKY_EYES_BLACK, 4, 0, BLINKY_Y, 1); // eyes-right
  selected_menu = MENU_HOST;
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
    banner_timeout = 180;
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



// TODO: Multiplayer code
bool mp_init_multiplayer() {
  if (!mp_isSupported()) return false;
  result = mp_init(TETRISMP_GAME_ID);
  return result == MP_OK;
}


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

// TODO: Multiplayer Game Logic: Moves all the lines up by one cell to make room at the bottom for a "garbage" row.
void raise_all() {
  ;;
}

// Tetris game logic: Check if a line complete and clear it.  Count lines cleared and move the remaining pieces down by
// that many lines.  Calculate score for number of cleared lines and update the level if another 10 lines has been
// cleared.  Increase speed when level updates.
void clear_lines() {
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

void start_new_game() {
  gamemode = GAMEMODE_PLAYING;
  srand(seed);
  vdp_disableSprite(BLINKY);
  vdp_disableSprite(BLINKY_EYES_BLACK);
  vdp_disableSprite(BLINKY_EYES_L);
  vdp_disableSprite(BLINKY_EYES_R);
  paint_game_map();
  score = 0;
  plyr_lines_cleared = 0;
  plyr_level = 1;
  speed = speeds[0];
  speed_ctr = speed;
  bag_cp = 6;
  game_over = false;
  update_stats();
  next_tet = new_block();
  new_tet();
  mp_mode = false;
  current_song = 0;
  nt2_init(tetris_main_theme); // Always start on main theme.
}

// polls status and waitis for start event from mp server.
// allows escape to exit and return to title.  If hosting, this nukes the game that was created.
void gamemode_waiting() {
  while (wait_attempts-- > 0) {
    delay(POLL_FRAMES);

    // mp_status(): cheap poll, see _status above for the fields
    mp_status(&_status);

    if (_status.state == MP_STATE_CLOSED || _status.state == MP_STATE_ENDED || _status.state == MP_STATE_NONE) {
      display_banner(true, "MP: SESSION CLOSED\n(Press a key)");
      mp_mode = false;
      gamemode = GAMEMODE_TITLE;
      mp_shutdown();
      return;
    }

    if ((_status.flags & MP_STATUS_IS_HOST) && _status.playerCount == 2) {

      result = mp_start();

      if (result != MP_OK) {
        display_banner(true,"MP:COULD NOT START GAME\n%s\n(Press a key)",mp_resultName(result));
        gamemode = GAMEMODE_TITLE;
        mp_mode = false;
        mp_shutdown();
        return;
      } else {
        vdp_clearRows(13, 14);
        vdp_setCursor2(10, 13);
        start_new_game();
        return;
      }
    }
  }
  mp_shutdown();
  display_banner(true, "MP: TIMEOUT WAITING\nFOR OPPONENT\n(Press a key)");
  mp_mode = false;
}


void gamemode_hosting() {
  if (!mp_isSupported()) {
    display_banner(true, "MP: MODE NOT SUPPORTED\nUpdate your Internet Adapter\n(Press a key)");
  } else {

    centerText("*** PLEASE WAIT ***", 16);
    vdp_waitVDPReadyInt();
    vdp_refreshViewPort();

    display_banner(false, "MP: STARTING GAME");
    if (mp_init_multiplayer()) {
        result = mp_create(2, MP_FLAG_NO_DISCORD, NULL, NULL, "TetrisMP", "Multiplayer Tetris", &mp_session_id, &mp_my_id);
        if (result == MP_OK) {
          display_banner(false, "Game ID: %04x,\nWaiting for player to join...", mp_session_id);
          mp_mode = true;
          wait_attempts = WAIT_ATTEMPTS;
          gamemode = GAMEMODE_WAITING;
        } else {
          display_banner(true, "MP: COULD NOT CREATE NEW GAME\n%s\n(Press a Key)",mp_resultName(result));
          mp_shutdown();
        }
    } else {
      mp_mode = false;
      display_banner(true, "MP: COULD INIT GAME\n%s\n(Press a key)", mp_resultName(result));  // returns to the title screen
      mp_shutdown();
    }
  }
}

void gamemode_joining() {
  if (!mp_isSupported()) {
    display_banner(false, "MP: MODE NOT SUPPORTED\nUpdate your Internet Adapter");
  } else {
    if (mp_init_multiplayer()) {
      wait_attempts = WAIT_ATTEMPTS;
      gamemode = GAMEMODE_WAITING;
      mp_mode = true;
    } else {
      display_banner(true, "MP: COULD NOT INIT\n%s\n(Press a key)", mp_resultName(result));
      mp_mode = false;
      paint_title_map();
      mp_shutdown();
    }
  }
}

// Menu logic: the title menu animations, menu selection logic, player notifications and mode selection.
void gamemode_title() {
  get_keyboard_input();
  get_joystick_input();
  seed ++;

  if (right_pressed && selected_menu < MENU_QUIT) {
    clear_menu_highlight();
    selected_menu += 1;
    menu_highlight();
  } else if (left_pressed && selected_menu > MENU_HOST) {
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
    case MENU_HOST:
      gamemode_hosting();
      break;
    case MENU_JOIN:
      gamemode_joining();
      break;
    }
  }
  // escape to quit is a core featue of productiondave games.
  if (esc_pressed) {
    gamemode = GAMEMODE_QUIT;
  }
}

void gamemode_playing() {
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
    clear_lines();
    new_tet();  // force new tet - no ability to move tet after hard drop.
  } else if (esc_pressed) {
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
    clear_lines();
    new_tet();
  }
  if (game_over) {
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
      case GAMEMODE_HOSTING:
        gamemode_hosting();
        break;
      case GAMEMODE_JOINING:
        gamemode_joining();
        break;
      case GAMEMODE_WAITING:
        gamemode_waiting();
        break;
      case GAMEMODE_PLAYING:
        nt2_tick();
        gamemode_playing();
        break;
      case GAMEMODE_GAMEOVER:
        display_banner(true, "GAME OVER\nPRESS ANY KEY TO RETURN TO MAIN MENU");
        game_over = false;
        gamemode = GAMEMODE_TITLE;
        break;
      case GAMEMODE_QUIT:
        running = false;
        mp_shutdown();
      default:
        break;
    }

    if (!nt2_isPlaying()) {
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
