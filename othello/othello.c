// Othello for the NABU and Z80-Retro.
// Ported from the 6502-Retro version.  The game engine (othello_engine.c) was
// written by an LLM (see the header in that file) and is shared unchanged.
#define DISABLE_HCCA_RX_INT
#define DISABLE_CURSOR

#include "NABU-LIB.h"
#include "NabuTrackerV2.h"
#include "nabu-games.h"
#include "othello_engine.c"
#include "othello_graphics.h"
#include "othello_game_with_rabbit.h"
#include "othello_lost.h"
#include "othello_won.h"
#include "othello_world_title.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CURSOR_PATTERN 5 // sprite pattern number of the cursor
#define ARROW_PATTERN 6  // sprite pattern number of the menu pointer
#define FLIP_FPS 2       // frames between sprite animation frames

#define KEY_ESC 0x1B

// Sprite ids
#define SPR_FLIP 1
#define SPR_CURSOR 2
#define SPR_TURN 3
#define SPR_ARROW 4
#define SPR_COLOR 5

#define JOY_ANY()                                                              \
  (getJoyStatus(0) | getJoyStatus(1) | getJoyStatus(2) | getJoyStatus(3))

uint8_t i;

// Tile ids for the 4 tiles that make up a disc, indexed by
// (colour << 1) | ((x+y) & 1).  Each set: top left, bottom left, bottom
// right, top right.
static const uint8_t disc_tiles[24] = {
    144, 144, 144, 144, // blank, dark square
    136, 136, 136, 136, // blank, light square
    146, 145, 147, 148, // black, dark square
    137, 138, 139, 140, // black, light square
    161, 162, 163, 164, // white, dark square
    153, 154, 155, 156  // white, light square
};

#define DISC_SPRITE_COLOR(c) ((c) == OTH_WHITE ? VDP_WHITE : VDP_BLACK)

// The TMS9918 draws a sprite one line below its Y value and libnabu does not
// compensate, so subtract 1 to land on the pixel the 6502 version used.
static void spr(uint8_t id, uint8_t pat, uint8_t x, uint8_t y, uint8_t col) {
  vdp_spriteInit(id, pat, x, y - 1, col);
}

// Sound effects (AY channel 0).  No-ops on the Z80-Retro.  Note numbers are
// NABU-LIB note indexes (midi note - 36).  The menu music is stopped while
// playing, so these do not conflict with the tracker.
#define SND_PLACE 22 // low thud when a disc is placed
#define SND_FLIP 34  // first flip; each further flip climbs a pentatonic step
#define SND_BUZZ 14 // illegal move buzz

// Written straight to the AY (as chess.c does) using its hardware decay
// envelope: amplitude R8 = 0x10 selects the envelope, shape R13 = 0 is a single
// decay to silence.  One envelope step takes 16 * period / 1.789MHz, so a period
// of ~117 per frame gives a decay of about "len" frames (60 per second).
static void snd(uint8_t note, uint8_t len) {
  uint16_t period = (uint16_t)len * 117;
  ayWrite(7, 0b01111000); // tone on, noise off
  ayWrite(0, _NOTES_FINE[note]);
  ayWrite(1, _NOTES_COURSE[note]);
  ayWrite(11, period & 0xff); // envelope period, fine
  ayWrite(12, period >> 8);   // envelope period, coarse
  ayWrite(8, 0x10);           // channel A follows the envelope
  ayWrite(13, 0);             // restart the envelope: decay
}

// Illegal move: a sustained, full volume, slightly detuned two channel buzz
// (no envelope) held for about a third of a second, then cut off.
static void snd_buzz(void) {
  ayWrite(7, 0b01111000);
  ayWrite(0, _NOTES_FINE[SND_BUZZ]);
  ayWrite(1, _NOTES_COURSE[SND_BUZZ]);
  ayWrite(2, _NOTES_FINE[SND_BUZZ + 1]);
  ayWrite(3, _NOTES_COURSE[SND_BUZZ + 1]);
  ayWrite(8, 15);
  ayWrite(9, 15);
  delay(20);
  ayWrite(8, 0);
  ayWrite(9, 0);
}

// Detecting the end of a tracker song.  The songs loop, so the end is seen as
// the play position (order, row) going backwards.  That position is the *next*
// row to play, so wait for the last row to finish (speed - 1 frames) first.
static uint16_t song_last;
static uint8_t song_wait;

static void song_start(const uint8_t *song) {
  nt2_init(song);
  song_last = 0;
  song_wait = 0;
}

// Call once per frame after nt2_tick().  Returns 1 once the song has played
// through (it is then about to loop).
static uint8_t song_done(void) {
  uint16_t pos = ((uint16_t)nt2_getOrder() << 8) | nt2_getRow();
  if (song_wait)
    return --song_wait == 0;
  if (pos < song_last) {
    song_wait = _nt2Speed > 1 ? _nt2Speed - 1 : 1;
    return 0;
  }
  song_last = pos;
  return 0;
}

static void wait_release(void);

// Play a (short) song once, blocking.  Fire skips it.
static void play_once(const uint8_t *song) {
  song_start(song);
  for (;;) {
    vdp_waitVDPReadyInt();
    nt2_tick();
    if (song_done() || (JOY_ANY() & Joy_Button))
      break;
  }
  nt2_stop();
  wait_release();
}

static void jingle(const uint8_t *notes, uint8_t n) {
  uint8_t k;
  for (k = 0; k < n; ++k) {
    snd(notes[k], 14);
    delay(8);
  }
}

static const uint8_t jingle_pass[2] = {34, 29};

// Push the text buffer to the screen at the next frame.
static void flush(void) {
#ifdef TARGET_RETRO
  // The Retro polls the VDP frame flag, which stays set until read.  After a
  // long think it is stale, and the fast refresh would run mid-frame.
  vdpStatusRegVal = IO_VDPLATCH; // reading the status register clears it
#endif
  vdp_waitVDPReadyInt();
  vdp_refreshViewPort();
}

static void show_map(const uint8_t *map) {
  memcpy(_vdp_textBuffer, map, 768);
}

static void init_display(void) {
  initNABULib();
  vdp_clearVRAM();
  // 16x16 sprites, not magnified
  vdp_initG1Mode(VDP_GRAY, true, false, false, false);
  vdp_loadPatternTable(char_patterns, CHAR_COUNT * 8);
  vdp_setBackDropColor(VDP_DARK_YELLOW);
  vdp_loadColorTable(color_sets, 32);
  vdp_loadSpritePatternNameTable(SPRITE_COUNT, sprite_patterns);
  vdp_enableVDPReadyInt();
  show_map(map1_data); // menu first
  flush();
}

// Direction held on any joystick/keyboard: 0 or one of Joy_*
static uint8_t read_dir(void) {
  uint8_t j = JOY_ANY();
  if (j & Joy_Up)
    return Joy_Up;
  if (j & Joy_Down)
    return Joy_Down;
  if (j & Joy_Left)
    return Joy_Left;
  if (j & Joy_Right)
    return Joy_Right;
  return 0;
}

// Keyboard events (WASD = direction, SPACE = fire, ESC).  Keys are one-shot
// events, latched by poll_keys() and consumed by whoever handles them.
static uint8_t kdir;  // pending Joy_* direction from W/A/S/D, or 0
static uint8_t kfire; // pending SPACE press
static uint8_t kesc;  // pending ESC press

static void poll_keys(void) {
  switch (getKey()) {
  case 'a':
  case 'A':
    kdir = Joy_Left;
    break;
  case 'd':
  case 'D':
    kdir = Joy_Right;
    break;
  case 'w':
  case 'W':
    kdir = Joy_Up;
    break;
  case 's':
  case 'S':
    kdir = Joy_Down;
    break;
  case ' ':
    kfire = 1;
    break;
  case KEY_ESC:
    kesc = 1;
    break;
  }
}

static void clear_keys(void) { kdir = kfire = kesc = 0; }

// Direction for cursor/arrow movement.  A keyboard press moves immediately
// (frame is set so the caller's throttle passes); a joystick is throttled.
static uint8_t read_move(uint8_t *frame) {
  uint8_t d = kdir;
  if (d) {
    kdir = 0;
    *frame = 3; // caller does ++frame >= 4
    return d;
  }
  return read_dir();
}

static uint8_t fire_pressed(void) {
  if (kfire) {
    kfire = 0;
    return 1;
  }
  return JOY_ANY() & Joy_Button;
}
#define FIRE() fire_pressed()

static void wait_release(void) {
  kfire = 0;
  while (JOY_ANY() & Joy_Button) {
    vdp_waitVDPReadyInt();
    nt2_tick();
  }
}

// Draw a disc with colour c (OTH_BLACK, OTH_WHITE or OTH_EMPTY) at x,y on the
// 8x8 board (zero indexed).  Cells are 2x2 tiles starting at tile (2,2).
static void place_disc(uint8_t c, uint8_t x, uint8_t y) {
  const uint8_t *s = disc_tiles + (((c << 1) | ((x + y) & 1)) << 2);
  uint8_t tx = (x << 1) + 2;
  uint8_t ty = (y << 1) + 2;
  vdp_setCharAtLocationBuf(tx, ty, s[0]);
  vdp_setCharAtLocationBuf(tx, ty + 1, s[1]);
  vdp_setCharAtLocationBuf(tx + 1, ty + 1, s[2]);
  vdp_setCharAtLocationBuf(tx + 1, ty, s[3]);
}

// Animate flipping one disc.  c is its current colour.
static uint8_t flip_n; // discs flipped so far this move (sound pitch)
static const uint8_t flip_steps[10] = {0, 2, 4, 7, 9, 12, 14, 16, 19, 21};

static void flip_disc(uint8_t c, uint8_t x, uint8_t y) {
  uint8_t sx = ((x << 1) + 2) << 3;
  uint8_t sy = ((y << 1) + 2) << 3;
  uint8_t k, n = OTH_OPPONENT(c);

  // sprite of the existing colour covers the disc, then blank the tiles
  spr(SPR_FLIP, 1, sx, sy, DISC_SPRITE_COLOR(c));
  place_disc(OTH_EMPTY, x, y);
  flush();

  // existing colour: full -> thin
  for (k = 2; k <= 4; ++k) {
    delay(FLIP_FPS);
    spr(SPR_FLIP, k, sx, sy, DISC_SPRITE_COLOR(c));
  }
  snd(SND_FLIP + flip_steps[flip_n < 9 ? flip_n : 9], 14); // plucky note
  ++flip_n;
  // new colour: thin -> full
  for (k = 4; k > 0; --k) {
    delay(FLIP_FPS);
    spr(SPR_FLIP, k, sx, sy, DISC_SPRITE_COLOR(n));
  }
  place_disc(n, x, y);
  flush();
  vdp_disableSprite(SPR_FLIP);
}

static char score_buf[4];

static void update_scores(void) {
  sprintf(score_buf, "%2u", (unsigned)oth_black);
  printAtLocationBuf(24, 4, score_buf);
  sprintf(score_buf, "%2u", (unsigned)oth_white);
  printAtLocationBuf(24, 10, score_buf);
  flush();
}

static uint8_t move_x = 3;
static uint8_t move_y = 3;
static uint8_t aborted; // set when the player confirmed leaving with ESC

static void draw_cursor(void) {
  uint8_t col =
      oth_is_legal(OTH_SQ(move_x, move_y)) ? VDP_WHITE : VDP_MED_RED;
  spr(SPR_CURSOR, CURSOR_PATTERN, ((move_x << 1) + 2) << 3,
                 ((move_y << 1) + 2) << 3, col);
}

// Ask in the side bar whether to leave the game.  Returns 1 for yes.
static uint8_t confirm_exit(void) {
  uint8_t k;
  printAtLocationBuf(22, 13, "EXIT TO");
  printAtLocationBuf(22, 14, "MENU?");
  printAtLocationBuf(22, 16, "Y=YES");
  printAtLocationBuf(22, 17, "N=NO");
  flush();
  for (;;) {
    vdp_waitVDPReadyInt();
    k = getKey();
    if (k == 'y' || k == 'Y' || k == 'n' || k == 'N' || k == KEY_ESC)
      break;
  }
  printAtLocationBuf(22, 13, "       ");
  printAtLocationBuf(22, 14, "     ");
  printAtLocationBuf(22, 16, "     ");
  printAtLocationBuf(22, 17, "    ");
  flush();
  clear_keys();
  return k == 'y' || k == 'Y';
}

static unsigned char get_player_move(void) {
  uint8_t frame = 0, dir;
  clear_keys();
  draw_cursor();
  for (;;) {
    delay(2);
    poll_keys();
    if (kesc) {
      kesc = 0;
      if (!confirm_exit())
        continue;
      aborted = 1;
      vdp_disableSprite(SPR_CURSOR);
      return 0;
    }
    dir = read_move(&frame);
    if (dir && ++frame >= 4) { // throttle cursor speed
      frame = 0;
      switch (dir) {
      case Joy_Left:
        move_x -= 1;
        break;
      case Joy_Right:
        move_x += 1;
        break;
      case Joy_Up:
        move_y -= 1;
        break;
      case Joy_Down:
        move_y += 1;
        break;
      }
      move_x &= 7;
      move_y &= 7;
      draw_cursor();
    }
    if (FIRE()) {
      if (oth_is_legal(OTH_SQ(move_x, move_y)))
        break;
      snd_buzz();
      wait_release();
    }
  }
  vdp_disableSprite(SPR_CURSOR);
  wait_release();
  return OTH_SQ(move_x, move_y);
}

// Difficulty settings.  For each level:
//   depth   0 = greedy (most discs flipped), 1.. = minimax plies
//   mistake the computer plays a random legal move 1 time in N (0 = never)
static const uint8_t level_depth[4] = {0, 0, 1, 2};
static const uint8_t level_mistake[4] = {3, 0, 0, 0};

static unsigned char depth = 1; // 1 = Easy .. 4 = Hardest
static unsigned int rand_seed;  // counts while the menu is open
static unsigned char human = OTH_BLACK;

static unsigned char computer_move(void) {
  uint8_t l = depth - 1;
  if (level_mistake[l] && rand() % level_mistake[l] == 0)
    return oth_random_move((unsigned char)rand());
  if (level_depth[l] == 0)
    return oth_greedy_move();
  return oth_best_move(level_depth[l]);
}

#define MENU_DOT_TILE 141
#define MENU_COL 14 // tile column of the pointer / difficulty dot
#define MENU_ITEMS 8
// Pointer y positions: Black, White, Easy, Medium, Hard, Hardest, Play, Quit
static const uint8_t menu_y[MENU_ITEMS] = {36, 60, 80, 88, 96, 104, 120, 136};
static const uint8_t menu_row[4] = {10, 11, 12, 13};
// tile column of the first empty tile after each difficulty word
static const uint8_t menu_dot_col[4] = {19, 21, 19, 22};

static void menu_select_color(uint8_t c) {
  human = c;
  spr(SPR_COLOR, CURSOR_PATTERN, 120, c == OTH_BLACK ? 32 : 56,
                 VDP_WHITE);
}

static void menu_select_depth(uint8_t d) {
  uint8_t k;
  depth = d;
  for (k = 0; k < 4; ++k) {
    vdp_setCharAtLocationBuf(MENU_COL, menu_row[k], 0x20);
    vdp_setCharAtLocationBuf(menu_dot_col[k], menu_row[k],
                             (k + 1 == d) ? MENU_DOT_TILE : 0x20);
  }
}

static void arrow(uint8_t x, uint8_t y) {
  spr(SPR_ARROW, ARROW_PATTERN, x, y, VDP_WHITE);
}

// Returns 1 to play, 0 to quit.
static uint8_t run_menu(void) {
  uint8_t quit = 0, rabbit;
  clear_keys();
  uint8_t pos = 2, frame = 0, dir, odd = 0;
  show_map(map1_data);
  menu_select_color(human);
  menu_select_depth(depth);
  printAtLocationBuf(15, 17, "QUIT");
  printAtLocationBuf(23,17, GAME_VERSION);
  arrow(MENU_COL << 3, menu_y[pos]);
  flush();
  song_start(othello_world_title); // menu music: title, then rabbit, repeat
  rabbit = 0;
  for (;;) {
    vdp_waitVDPReadyInt();
    nt2_tick();
    if (song_done()) {
      rabbit ^= 1;
      song_start(rabbit ? othello_game_with_rabbit : othello_world_title);
    }
    ++rand_seed;
    poll_keys(); // every frame so key presses are not missed
    odd ^= 1;
    if (odd)
      continue; // joystick logic runs every 2nd frame, as before
    dir = read_move(&frame);
    if (dir && ++frame >= 4) {
      frame = 0;
      if (dir == Joy_Up)
        pos = pos ? pos - 1 : MENU_ITEMS - 1;
      else if (dir == Joy_Down)
        pos = (pos + 1 == MENU_ITEMS) ? 0 : pos + 1;
      arrow(MENU_COL << 3, menu_y[pos]);
    }
    if (FIRE()) {
      if (pos == 0)
        menu_select_color(OTH_BLACK);
      else if (pos == 1)
        menu_select_color(OTH_WHITE);
      else if (pos < 6)
        menu_select_depth(pos - 1);
      else {
        quit = (pos == 7);
        break;
      }
      flush();
      wait_release();
    }
  }
  wait_release();
  nt2_stop();
  // The tracker leaves the AY mixer set for its last note (possibly noise only,
  // which gives just a tick).  Restore tone-on-all-channels for the effects.
  initNABULIBAudio();
  srand(rand_seed);
  vdp_disableSprite(SPR_ARROW);
  vdp_disableSprite(SPR_COLOR);
  return !quit;
}

// After game over: returns 0 for AGAIN, 1 for MENU, 2 for QUIT.
static uint8_t ask_again(void) {
  uint8_t sel = 0, frame = 0, dir;
  printAtLocationBuf(22, 13, "AGAIN");
  printAtLocationBuf(22, 15, "MENU");
  printAtLocationBuf(22, 17, "QUIT");
  arrow(168, 104);
  flush();
  clear_keys();
  for (;;) {
    delay(2);
    poll_keys();
    dir = read_move(&frame);
    if (dir && ++frame >= 4) {
      frame = 0;
      if (dir == Joy_Up || dir == Joy_Down) {
        if (dir == Joy_Up)
          sel = sel ? sel - 1 : 2;
        else
          sel = (sel == 2) ? 0 : sel + 1;
        arrow(168, (uint8_t)((13 + (sel << 1)) << 3));
      }
    }
    if (FIRE())
      break;
  }
  wait_release();
  vdp_disableSprite(SPR_ARROW);
  vdp_disableSprite(SPR_TURN);
  return sel;
}

static unsigned char next_move;
static unsigned char plyr;
static unsigned char num_to_flip;

// Returns 1 if the player left the game with ESC.
static uint8_t play_game(void) {
  aborted = 0;
  show_map(map0_data); // board, starting discs in the map
  flush();
  oth_new_game();
  while (!oth_game_over()) {
    if (!oth_has_move()) {
      printAtLocationBuf(24, oth_to_move == OTH_BLACK ? 5 : 11, "PASS");
      flush();
      jingle(jingle_pass, 2);
      oth_pass();
      continue;
    }
    printAtLocationBuf(23, 5, "      ");
    printAtLocationBuf(23, 11, "      ");
    plyr = oth_to_move;
    if (plyr == OTH_BLACK)
      spr(SPR_TURN, 1, 174, 29, VDP_BLACK);
    else
      spr(SPR_TURN, 1, 174, 76, VDP_WHITE);
    if (plyr == human)
      next_move = get_player_move();
    else
      next_move = computer_move();
    if (aborted) {
      vdp_disableSprite(SPR_TURN);
      return 1;
    }

    num_to_flip = oth_play(next_move);
    place_disc(plyr, OTH_COL(next_move), OTH_ROW(next_move));
    flush();
    snd(SND_PLACE, 16);
    delay(8);
    flip_n = 0;
    for (i = 0; i < num_to_flip; ++i)
      flip_disc(OTH_OPPONENT(plyr), OTH_COL(oth_flipped[i]),
                OTH_ROW(oth_flipped[i]));
    update_scores();
  }
  update_scores();
  if (oth_black > oth_white)
    spr(SPR_TURN, 1, 174, 29, VDP_BLACK);
  else
    spr(SPR_TURN, 1, 174, 76, VDP_WHITE);
  flush();
  if (oth_black == oth_white)
  {
    snd(SND_PLACE, 16);
    delay(30);
  } else if ((oth_black > oth_white) == (human == OTH_BLACK))
    play_once(othello_won);
  else
    play_once(othello_lost);
  nt2_stop();
  initNABULIBAudio(); // tone mixer back on for the effects of the next game
  return 0;
}

void main(void) {
  uint8_t a;
  init_display();
  while (run_menu()) {
    a = 0;
    while (a == 0) {
      if (play_game()) { // left with ESC: back to the menu
        a = 1;
        break;
      }
      a = ask_again();
    }
    if (a == 2)
      break;
  }
  vdp_disableVDPReadyInt();
  vdp_clearVRAM();
  initNABULIBAudio();
#if BIN_TYPE == BIN_HOMEBREW
  hardReset();
#else
  __asm
    jp 0;
  __endasm;
#endif
}
