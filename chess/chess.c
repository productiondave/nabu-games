#define DISABLE_CURSOR
#include "NABU-LIB.h"
#ifndef TARGET_RETRO
#include "RetroNET-Multiplayer.h"
#endif

#include "nabu-games.h"
#include "chess_rules.c"
#include "chess_ai.c"
#ifndef TARGET_RETRO
#include "chess_net.c"
#endif
#include "chess_patterns.h"
#include <string.h>

#define GAME_VERSION "V5.0"

#define GAMEMODE_TITLE 0
#define GAMEMODE_PLAYING 1
#define GAMEMODE_ONLINE 2   // online menu: host or join
#define GAMEMODE_BROWSE 3   // list of games to join
#define GAMEMODE_WAIT 4     // waiting for the opponent / the host to start
#define GAMEMODE_ATTRACT 5  // demo: the computer plays itself, any key leaves
#define GAMEMODE_QUIT 255

#define ATTRACT_FRAMES 1200 // idle time on the title screen before the demo starts (20 s)
#define DEMO_MAX_PLIES 120  // a demo game that has not ended by now is abandoned

#define CHESS_GAME_ID 31    // registered at nabu.ca/my/multiplayer
#define POLL_MASK 0x07      // poll the adapter every 8 frames: each call blocks the frame

// Menu entries, top to bottom. LEVEL and PLAY AS are options of 1 PLAYER (A/D changes them).
#define MENU_ONEUP 0
#define MENU_LEVEL 1
#define MENU_COLOUR 2
#define MENU_HOTSEAT 3
#define MENU_ONLINE 4
#define MENU_DEMO 5
#define MENU_QUIT 6
#define MENU_COUNT 7
static const uint8_t menu_rows[MENU_COUNT] = { 8, 9, 10, 12, 13, 14, 16 };
// Left column of the menu text. The widest line (PLAY AS < RANDOM >) ends at MENU_X + 19, which with the
// '>' marker two columns to the left of MENU_X puts the whole block in the middle of the 32 column screen.
#define MENU_X 7
#define MENU_ROW(i) (menu_rows[i])

// "PLAY AS" choices
#define COLOUR_WHITE 0
#define COLOUR_BLACK 1
#define COLOUR_RANDOM 2

// How a finished game ended
#define RESULT_NONE 0
#define RESULT_CHECKMATE 1
#define RESULT_STALEMATE 2
#define RESULT_INSUFFICIENT 3
#define RESULT_FIFTY 4
#define RESULT_RESIGN 6     // the player resigned against the computer
#define RESULT_NET 5        // online game ended by resignation, time, agreement, desync or a lost opponent

// ---------------------------------------------------------------------------
// Screen layout (32 x 24 text screen, every board square is 2 x 2 characters)
// ---------------------------------------------------------------------------
#define BOARD_X 3     // left column of the board
#define BOARD_Y 1     // top row of the board
#define PANEL_X 21    // left column of the side panel
#define MSG_Y 19      // first of the three message rows below the board

// ---------------------------------------------------------------------------
// Character set. The text font stays at 0x20-0x5F (upper case only, so the
// lower case slots 0x60-0x7F are free). Piece glyphs live at 0x60-0xEF: one
// block of 24 characters (6 pieces x 4 quadrants) per colour combination.
// Graphics Mode 1 colours are per group of 8 characters, so every combination
// of piece colour and square colour needs its own block.
// ---------------------------------------------------------------------------
#define BG_LIGHT 0
#define BG_DARK 1
#define BG_HILITE 2       // selected piece and its legal destinations
#define PIECE_BASE 0x60
#define EMPTY_CHAR(bg) ((uint8_t)((bg) * 8)) // chars 0x00, 0x08, 0x10: solid squares

// Square and piece colours.  Chosen for contrast against both white (WH) and black (BK) pieces.
#define COL_LIGHT VDP_LIGHT_BLUE
#define COL_DARK VDP_DARK_BLUE
#define COL_HILITE VDP_MED_GREEN
#define COL_CURSOR VDP_LIGHT_YELLOW

#define CLR(fg, bg) ((uint8_t)(((uint16_t)(fg) << 4) | (bg)))

uint8_t colors[32];

static const uint8_t square_colors[3] = { COL_LIGHT, COL_DARK, COL_HILITE };

// ---------------------------------------------------------------------------
// Game state
// ---------------------------------------------------------------------------
static Pos pos;
static Move legal[MAX_MOVES];
static uint8_t legal_n;
static uint8_t is_target[64];     // destinations of the selected piece
static uint8_t selected;          // selected square, or NO_SQ
static uint8_t cursor;            // cursor square 0-63
static bool flipped;              // true = black at the bottom
static bool board_dirty;          // board needs repainting
static bool panel_dirty;          // side panel needs repainting
static uint8_t result;            // RESULT_*
static char last_move[8];         // "E2-E4" or "E7-E8=Q"; empty before the first move
static uint8_t promo_from, promo_to;
static bool promoting;            // waiting for the player to pick a promotion piece

static uint8_t gamemode = GAMEMODE_TITLE;
static uint8_t selected_menu = MENU_ONEUP;
static bool vs_computer;          // 1UP game
static bool ai_thinking;          // the computer is searching
static uint8_t ai_side = BLACK;   // the colour the computer plays in a 1UP game
static uint8_t colour_choice = COLOUR_WHITE;
static uint8_t ai_level = 2;      // 1-3: search depth
static uint8_t ticks = 0;
static uint8_t joy_delay = 0;
static bool running = true;
static bool over_shown;           // the game over message is on the screen
static bool confirm_resign;       // "RESIGN THIS GAME? Y/N" is showing
static bool key_activity;         // read_input() saw a key or the joystick this frame
static bool in_from_joy;          // the input read_input() returned came from a joystick
static uint16_t idle_frames;      // frames since the last key press on the title screen
static uint16_t rng_seed;         // free running, seeds the demo
static bool snd_cap;              // the move being applied captured a piece
static uint8_t demo_phase, demo_wait, demo_grace, demo_joy;
static uint16_t demo_plies;
static Move demo_move;

#ifdef TARGET_RETRO
#define IS_ONLINE 0
#else
#define IS_ONLINE online
#endif

#ifndef TARGET_RETRO
static bool online;               // an online 2 player game is being played
static bool mp_active;            // mp_init() succeeded and the session is not shut down yet
static bool net_host;             // this machine created the session
static NetGame ng;
static MpStatus mst;
static MpSessionInfo sinfo;
static uint8_t net_tc = 2;        // time control the host creates the game with (index into tc_names)
static uint8_t my_id;
static uint8_t netbuf[NET_MAX_LEN + 1];
static uint32_t last_mp_time;     // mp_time() at the previous poll, for the clocks
static uint8_t ms_acc;            // milliseconds (0-99) not yet counted into a decisecond
static uint8_t online_sel;        // online menu line
static uint8_t sess_count, sess_sel;
static bool browse_dirty;
#endif

// Short sound effects (AY channel 0). Silent in the demo.
static uint8_t tick_frames;   // frames until the cursor tick is cut off

static void snd(uint8_t note, uint16_t len) {
  if (gamemode == GAMEMODE_ATTRACT) return;
  tick_frames = 0;   // a real sound replaces a tick that is still playing
  playNoteDelay(0, note, len);
}

// The cursor's tick: low and at medium volume (AY amplitude 0-15), a couple of frames long, so that
// moving across the board is not intrusive. Written straight to the AY because playNoteDelay is loud.
static void snd_tick() {
  if (gamemode == GAMEMODE_ATTRACT) return;
  ayWrite(0, _NOTES_FINE[12]);     // channel A tone, C3
  ayWrite(1, _NOTES_COURSE[12]);
  ayWrite(8, 11);                  // fixed amplitude (no envelope)
  tick_frames = 2;
}

// ---------------------------------------------------------------------------
// Setup
// ---------------------------------------------------------------------------
static void build_colors() {
  uint8_t i, c;

  for (i = 0; i < 32; i++) colors[i] = CLR(VDP_WHITE, VDP_BLACK);
  for (i = 0; i < 3; i++) colors[i] = CLR(square_colors[i], square_colors[i]); // empty squares
  for (c = 0; c < 6; c++) {                                                     // piece blocks
    uint8_t fg = (c & 1) ? VDP_BLACK : VDP_WHITE;
    uint8_t bg = square_colors[c >> 1];
    uint8_t g = (PIECE_BASE >> 3) + c * 3;
    colors[g] = colors[g + 1] = colors[g + 2] = CLR(fg, bg);
  }
}

static void init() {
  uint8_t c, t, q;
  static const uint8_t blank[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };

  initNABULib();
  vdp_clearVRAM();
  vdp_initG1Mode(VDP_DARK_YELLOW, true, false, false, false); // the border colour, as in the other games
  vdp_enableVDPReadyInt();

  build_colors();
  vdp_loadPatternTable(FAT, 0x400);
  vdp_loadColorTable(colors, 32);

  // empty squares: the pattern is blank, the colour group supplies the square colour
  for (c = 0; c < 3; c++) vdp_loadPatternToId(EMPTY_CHAR(c), (uint8_t *)blank);

  for (c = 0; c < 6; c++)
    for (t = 0; t < 6; t++)
      for (q = 0; q < 4; q++)
        vdp_loadPatternToId((uint8_t)(PIECE_BASE + c * 24 + t * 4 + q), (uint8_t *)piece_patterns[t][q]);


  vdp_loadSpritePatternNameTable(2, (uint8_t *)cursor_sprites);
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------
static void clear_screen() {
  memset(_vdp_textBuffer, ' ', 768);
}

static void clear_cols(uint8_t x, uint8_t y, uint8_t len) {
  memset(&_vdp_textBuffer[(uint16_t)y * 32 + x], ' ', len);
}

static void text_at(uint8_t x, uint8_t y, const char *text) {
  printAtLocationBuf(x, y, (char *)text);
}

// Screen column / row (0-7) of a board square, taking the board orientation into account.
static uint8_t sq_col(uint8_t sq) { return flipped ? 7 - (sq & 7) : (sq & 7); }
static uint8_t sq_row(uint8_t sq) { return flipped ? (sq >> 3) : 7 - (sq >> 3); }

static void draw_square(uint8_t sq) {
  uint8_t pc = pos.board[sq];
  uint8_t bg, x, y;
  uint8_t base;

  if (sq == selected || is_target[sq]) bg = BG_HILITE;
  else bg = (((sq & 7) + (sq >> 3)) & 1) ? BG_LIGHT : BG_DARK; // a1 is a dark square

  x = BOARD_X + sq_col(sq) * 2;
  y = BOARD_Y + sq_row(sq) * 2;

  if (pc == EMPTY) {
    base = EMPTY_CHAR(bg);
    vdp_setCharAtLocationBuf(x, y, base);
    vdp_setCharAtLocationBuf(x + 1, y, base);
    vdp_setCharAtLocationBuf(x, y + 1, base);
    vdp_setCharAtLocationBuf(x + 1, y + 1, base);
  } else {
    base = (uint8_t)(PIECE_BASE + (bg * 2 + (pc >> 3)) * 24 + ((pc & 7) - 1) * 4);
    vdp_setCharAtLocationBuf(x, y, base);
    vdp_setCharAtLocationBuf(x + 1, y, base + 1);
    vdp_setCharAtLocationBuf(x, y + 1, base + 2);
    vdp_setCharAtLocationBuf(x + 1, y + 1, base + 3);
  }
}

static void draw_labels() {
  uint8_t i;
  for (i = 0; i < 8; i++) {
    // rank numbers on the left, file letters underneath
    vdp_setCharAtLocationBuf(BOARD_X - 2, BOARD_Y + i * 2, (uint8_t)(flipped ? '1' + i : '8' - i));
    vdp_setCharAtLocationBuf(BOARD_X + i * 2, BOARD_Y + 16, (uint8_t)(flipped ? 'H' - i : 'A' + i));
  }
}

static void draw_board() {
  uint8_t sq;
  for (sq = 0; sq < 64; sq++) draw_square(sq);
  draw_labels();
  board_dirty = false;
}

static void move_cursor_sprite() {
  vdp_setSpritePosition(0, (uint8_t)((BOARD_X + sq_col(cursor) * 2) * 8),
                        (uint8_t)((BOARD_Y + sq_row(cursor) * 2) * 8 - 1));
}

#ifndef TARGET_RETRO
static void draw_clocks();
#endif

static void draw_panel() {
  uint8_t i;
  const char *msg = "";

  for (i = 2; i < 16; i++) clear_cols(PANEL_X, i, 11);

  text_at(PANEL_X, 2, pos.side == WHITE ? "WHITE" : "BLACK");
  text_at(PANEL_X, 3, "TO MOVE");
#ifndef TARGET_RETRO
  if (online) text_at(PANEL_X, 4, ng.my_side == WHITE ? "YOU: WHITE" : "YOU: BLACK");
#endif

  if (ai_thinking) msg = "THINKING";
  else if (result == RESULT_NONE && chess_in_check(&pos, pos.side)) msg = "CHECK!";
  text_at(PANEL_X, 5, msg);

  if (last_move[0]) {
    text_at(PANEL_X, 7, "LAST MOVE");
    text_at(PANEL_X, 8, last_move);
  }

  if (gamemode == GAMEMODE_ATTRACT) {
    text_at(PANEL_X, 11, "DEMO");
    text_at(PANEL_X, 13, "PRESS");
    text_at(PANEL_X, 14, "ANY KEY");
  } else {
    text_at(PANEL_X, 11, "WASD  MOVE");
    text_at(PANEL_X, 12, "SPACE PICK");
    text_at(PANEL_X, 13, "F     FLIP");
#ifndef TARGET_RETRO
    if (online) {
      text_at(PANEL_X, 14, "R RESIGN");
      text_at(PANEL_X, 15, "X DRAW");
      draw_clocks();
    } else
#endif
    text_at(PANEL_X, 14, vs_computer ? "ESC RESIGN" : "ESC   MENU");
  }
  panel_dirty = false;
}

// Writes n (0-999) right-aligned in a 3 character field
static void put_num(uint8_t x, uint8_t y, uint16_t n) {
  vdp_setCharAtLocationBuf(x, y, n >= 100 ? '0' + n / 100 : ' ');
  vdp_setCharAtLocationBuf(x + 1, y, n >= 10 ? '0' + (n / 10) % 10 : ' ');
  vdp_setCharAtLocationBuf(x + 2, y, '0' + n % 10);
}

// While the computer thinks: how many of its candidate moves have been searched
static void draw_progress() {
  put_num(PANEL_X, 6, ai_progress_done());
  vdp_setCharAtLocationBuf(PANEL_X + 3, 6, '/');
  put_num(PANEL_X + 4, 6, ai_progress_total());
}

static void show_message(const char *l1, const char *l2, const char *l3) {
  uint8_t i;
  for (i = 0; i < 3; i++) clear_cols(0, MSG_Y + i, 32);
  if (l1) centerText((char *)l1, MSG_Y);
  if (l2) centerText((char *)l2, MSG_Y + 1);
  if (l3) centerText((char *)l3, MSG_Y + 2);
}

// ---------------------------------------------------------------------------
// Game logic glue
// ---------------------------------------------------------------------------
static void clear_selection() {
  memset(is_target, 0, sizeof(is_target));
  selected = NO_SQ;
}

static void select_square(uint8_t sq) {
  uint8_t i;
  clear_selection();
  selected = sq;
  snd(62, 2);
  for (i = 0; i < legal_n; i++)
    if (legal[i].from == sq) is_target[legal[i].to] = 1;
  board_dirty = true;
}

static bool has_moves_from(uint8_t sq) {
  uint8_t i;
  for (i = 0; i < legal_n; i++)
    if (legal[i].from == sq) return true;
  return false;
}

static void format_move(const Move *m, char *out) {
  out[0] = 'A' + (m->from & 7);
  out[1] = '1' + (m->from >> 3);
  out[2] = '-';
  out[3] = 'A' + (m->to & 7);
  out[4] = '1' + (m->to >> 3);
  if (m->promo) {
    out[5] = '=';
    out[6] = "?PNBRQK"[m->promo]; // promo is a piece type: KNIGHT..QUEEN
    out[7] = 0;
  } else {
    out[5] = 0;
  }
}

// Works out the position's status after a move and refreshes the legal move list.
static void update_status() {
  legal_n = chess_legal(&pos, legal);
  if (result == RESULT_NET || result == RESULT_RESIGN) return;   // an online game that was ended by the network layer stays ended
  if (legal_n == 0) result = chess_in_check(&pos, pos.side) ? RESULT_CHECKMATE : RESULT_STALEMATE;
  else if (chess_insufficient(&pos)) result = RESULT_INSUFFICIENT;
  else if (pos.halfmove >= 100) result = RESULT_FIFTY; // fifty full moves without a capture or pawn move
  else result = RESULT_NONE;
}

static void new_game(bool computer) {
  vs_computer = computer;
  ai_thinking = false;
  over_shown = false;
  confirm_resign = false;
#ifndef TARGET_RETRO
  online = false;
#endif
  chess_init(&pos);
  clear_selection();
  if (computer) {
    uint8_t human = colour_choice == COLOUR_RANDOM ? (ticks & 1) : colour_choice;
    ai_side = human ^ 1;
    flipped = (human == BLACK);        // the human always plays from the bottom of the screen
    cursor = human == WHITE ? 12 : 52; // on their e-pawn: e2 or e7
  } else {
    flipped = false;
    cursor = 12;  // e2
  }
  result = RESULT_NONE;
  last_move[0] = 0;
  promoting = false;
  update_status();
  clear_screen();
  text_at(PANEL_X, 0, "CHESS");
  board_dirty = true;
  panel_dirty = true;
  show_message(NULL, NULL, NULL);
  vdp_spriteInit(0, 1, 0, 0, COL_CURSOR);
  move_cursor_sprite();
}

#ifndef TARGET_RETRO
static void net_after_move();
static void net_send_move(const Move *m);
#endif

// The position changed: refresh the legal moves and the result.
static void after_move() {
  clear_selection();
  update_status();
  board_dirty = true;
  panel_dirty = true;
  if (result == RESULT_NONE && chess_in_check(&pos, pos.side)) snd(70, 6);
  else snd(snd_cap ? 30 : 42, snd_cap ? 6 : 3);
  snd_cap = false;
#ifndef TARGET_RETRO
  if (online) net_after_move();
#endif
}

static void apply_move(const Move *m) {
  Undo u;
  snd_cap = pos.board[m->to] != EMPTY;
  format_move(m, last_move);
#ifndef TARGET_RETRO
  if (online) net_send_move(m);   // plays the move on pos and tells the opponent
  else
#endif
  chess_make(&pos, m, &u);
  after_move();
}

// Tries to play from -> to. Pawns reaching the last rank wait for a promotion choice.
static void try_move(uint8_t from, uint8_t to) {
  uint8_t i;
  for (i = 0; i < legal_n; i++) {
    if (legal[i].from == from && legal[i].to == to) {
      if (legal[i].promo) {
        promoting = true;
        promo_from = from;
        promo_to = to;
        show_message("PROMOTE TO:  (JOY UP/RT/DN/LT)", "Q QUEEN  R ROOK", "B BISHOP  N KNIGHT");
      } else {
        apply_move(&legal[i]);
      }
      return;
    }
  }
}

static void finish_promotion(uint8_t piece) {
  uint8_t i;
  for (i = 0; i < legal_n; i++) {
    if (legal[i].from == promo_from && legal[i].to == promo_to && legal[i].promo == piece) {
      promoting = false;
      show_message(NULL, NULL, NULL);
      apply_move(&legal[i]);
      return;
    }
  }
}

static void press_select() {
#ifndef TARGET_RETRO
  if (online && pos.side != ng.my_side) return;   // the cursor moves, but the opponent is on the move
#endif
  if (selected == NO_SQ) {
    if (pos.board[cursor] != EMPTY && (pos.board[cursor] >> 3) == pos.side && has_moves_from(cursor))
      select_square(cursor);
    else snd(22, 3);
  } else if (cursor == selected) {
    clear_selection();
    snd(50, 2);
    board_dirty = true;
  } else if (is_target[cursor]) {
    try_move(selected, cursor);
  } else if (pos.board[cursor] != EMPTY && (pos.board[cursor] >> 3) == pos.side && has_moves_from(cursor)) {
    select_square(cursor); // switch to another of our pieces
  } else {
    snd(22, 3);
  }
}

static void move_cursor(int8_t dcol, int8_t drow) {
  // dcol/drow are screen directions, so they feel the same whichever way the board faces
  int8_t col = sq_col(cursor) + dcol;
  int8_t row = sq_row(cursor) + drow;
  if (col < 0 || col > 7 || row < 0 || row > 7) return;
  cursor = flipped ? (uint8_t)(row * 8 + (7 - col)) : (uint8_t)((7 - row) * 8 + col);
  move_cursor_sprite();
  snd_tick();
}

static const char *result_text(uint8_t r) {
  switch (r) {
    case RESULT_CHECKMATE: return pos.side == WHITE ? "CHECKMATE - BLACK WINS" : "CHECKMATE - WHITE WINS";
    case RESULT_STALEMATE: return "STALEMATE - DRAW";
    case RESULT_INSUFFICIENT: return "NOT ENOUGH PIECES - DRAW";
    case RESULT_RESIGN: return "YOU RESIGNED - COMPUTER WINS";
    default: return "50 MOVE RULE - DRAW";
  }
}

// ---------------------------------------------------------------------------
// Title screen
// ---------------------------------------------------------------------------
static void paint_title() {
  clear_screen();
  vdp_disableSprite(0);
  centerText("CHESS", 4);
  text_at(0, 23, GAME_VERSION " BY PRODUCTIONDAVE");
  text_at(25, 23, "(C)2026");  // right aligned: 7 characters ending in the last column
  centerText("W/S CHOOSE   A/D CHANGE", 18);
  centerText("SPACE TO START", 19);
  idle_frames = 0;
  gamemode = GAMEMODE_TITLE;
}

static void draw_menu() {
  static const char *const colour_names[3] = { "WHITE", "BLACK", "RANDOM" };
  uint8_t i;

  text_at(MENU_X, MENU_ROW(MENU_ONEUP), "1 PLAYER");
  text_at(MENU_X, MENU_ROW(MENU_HOTSEAT), "2 PLAYER HOTSEAT");
  text_at(MENU_X, MENU_ROW(MENU_ONLINE), "2 PLAYER ONLINE");
  text_at(MENU_X, MENU_ROW(MENU_DEMO), "DEMO");
  text_at(MENU_X, MENU_ROW(MENU_QUIT), "QUIT");

  // the options of 1 PLAYER, indented under it: "<" at MENU_X+10, value at MENU_X+12
  clear_cols(MENU_X, MENU_ROW(MENU_LEVEL), 20);
  text_at(MENU_X + 2, MENU_ROW(MENU_LEVEL), "LEVEL   <");
  vdp_setCharAtLocationBuf(MENU_X + 12, MENU_ROW(MENU_LEVEL), '0' + ai_level);
  vdp_setCharAtLocationBuf(MENU_X + 14, MENU_ROW(MENU_LEVEL), '>');
  clear_cols(MENU_X, MENU_ROW(MENU_COLOUR), 20);
  text_at(MENU_X + 2, MENU_ROW(MENU_COLOUR), "PLAY AS <");
  text_at(MENU_X + 12, MENU_ROW(MENU_COLOUR), (char *)colour_names[colour_choice]);
  vdp_setCharAtLocationBuf(MENU_X + 12 + strlen(colour_names[colour_choice]) + 1, MENU_ROW(MENU_COLOUR), '>');

  for (i = 0; i < MENU_COUNT; i++)
    vdp_setCharAtLocationBuf(MENU_X - 2, MENU_ROW(i), i == selected_menu ? '>' : ' ');
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------
// One logical input per frame, from keyboard or joystick.
#define IN_NONE 0
#define IN_LEFT 1
#define IN_RIGHT 2
#define IN_UP 3
#define IN_DOWN 4
#define IN_SELECT 5
#define IN_ESC 6
#define IN_FLIP 7
#define IN_Q 8
#define IN_R 9
#define IN_B 10
#define IN_N 11
#define IN_X 12
#define IN_Y 13

#define JOY_ANY() (getJoyStatus(0) | getJoyStatus(1) | getJoyStatus(2) | getJoyStatus(3))
// Yes and no answers: Y and N, or the joystick button and left
#define ANSWER_YES(in) ((in) == IN_Y || ((in) == IN_SELECT && in_from_joy))
#define ANSWER_NO(in) ((in) == IN_N || ((in) == IN_LEFT && in_from_joy))

static uint8_t read_input() {
  uint8_t k = getKey();
  uint8_t j;

  key_activity = k != 0;
  in_from_joy = false;
  switch (k) {
    case 'a': case 'A': case '<': case ',': return IN_LEFT;
    case 'd': case 'D': case '>': case '.': return IN_RIGHT;
    case 'w': case 'W': return IN_UP;
    case 's': case 'S': return IN_DOWN;
    case ' ': case 0x0D: return IN_SELECT;
    case 0x1B: return IN_ESC;
    case 'f': case 'F': return IN_FLIP;
    case 'q': case 'Q': return IN_Q;
    case 'r': case 'R': return IN_R;
    case 'b': case 'B': return IN_B;
    case 'n': case 'N': return IN_N;
    case 'x': case 'X': return IN_X;
    case 'y': case 'Y': return IN_Y;
    default: break;
  }

  // The joystick repeats while held, but slowly enough to steer one square at a time.
  j = JOY_ANY();   // any of the four joystick ports
  if (j) key_activity = true;
  in_from_joy = true;
  if (j == 0) {
    joy_delay = 0;
    return IN_NONE;
  }
  if (joy_delay > 0) {
    joy_delay--;
    return IN_NONE;
  }
  joy_delay = (j & Joy_Button) ? 15 : 8;
  if (j & Joy_Button) return IN_SELECT;
  if (j & Joy_Left) return IN_LEFT;
  if (j & Joy_Right) return IN_RIGHT;
  if (j & Joy_Up) return IN_UP;
  if (j & Joy_Down) return IN_DOWN;
  return IN_NONE;
}

// ---------------------------------------------------------------------------
// Online play (NABU only: the Z80-Retro build has no multiplayer)
// ---------------------------------------------------------------------------
static void paint_title();

// A message over the middle of the screen; waits for a key.
static void show_banner(const char *l1, const char *l2) {
  uint8_t i;
  for (i = 0; i < 4; i++) clear_cols(0, 11 + i, 32);
  centerText((char *)l1, 11);
  if (l2) centerText((char *)l2, 12);
  centerText("PRESS A KEY", 14);
  vdp_waitVDPReadyInt();
  vdp_refreshViewPort();
  while (!getKey()) {}
}

#ifndef TARGET_RETRO

static const char *const tc_short[TC_COUNT] = { "UNTIMED", "5 MIN", "10 MIN", "15+10" };

// Copies a name from the server into a buffer the font can show: the font has capitals only
// (the lower case slots hold the pieces).
static void name_upper(char *dst, const uint8_t *src, uint8_t max) {
  uint8_t i, c;
  for (i = 0; i < max && src[i]; i++) {
    c = src[i];
    if (c >= 'a' && c <= 'z') c -= 32;
    dst[i] = (c < 0x20 || c > 0x5F) ? '?' : c;
  }
  dst[i] = 0;
}

static void error_banner(const char *what, uint8_t code) {
  char text[32];
  name_upper(text, (const uint8_t *)mp_resultName(code), 31);
  show_banner(what, text);
}

// Shows a one line status while a blocking adapter call runs.
static void busy(const char *text) {
  clear_cols(0, 16, 32);
  centerText((char *)text, 16);
  vdp_waitVDPReadyInt();
  vdp_refreshViewPort();
}

static void net_leave() {
  if (!mp_active) return;
  if (online && net_host && result != RESULT_NONE) {
    uint16_t mask = 0;   // tell the server who won, so it can record the result
    if (ng.outcome == OUTCOME_WHITE || ng.outcome == OUTCOME_BLACK)
      mask = 1 << ((ng.outcome == (ng.my_side == WHITE ? OUTCOME_WHITE : OUTCOME_BLACK)) ? my_id : (my_id ^ 1));
    mp_end(mask, MP_END_FLAG_NONE);
  }
  mp_shutdown();
  mp_active = false;
  online = false;
}

// Starts multiplayer. Returns false (after telling the player) when it is not available.
static bool net_open() {
  uint8_t r;
  busy("CONNECTING...");
  if (!mp_isSupported()) {
    show_banner("UPDATE YOUR INTERNET", "ADAPTER FOR ONLINE PLAY");
    return false;
  }
  r = mp_init(CHESS_GAME_ID);
  if (r != MP_OK) {
    error_banner("COULD NOT START ONLINE", r);
    mp_shutdown();
    return false;
  }
  mp_active = true;
  return true;
}

static void paint_wait(const char *l1, const char *l2) {
  clear_screen();
  vdp_disableSprite(0);
  centerText("ONLINE CHESS", 4);
  centerText((char *)l1, 10);
  if (l2) centerText((char *)l2, 12);
  centerText("ESC TO CANCEL", 19);
  gamemode = GAMEMODE_WAIT;
}

// ---- the online menu: host or join ----
#define OM_HOST 0
#define OM_TIME 1
#define OM_JOIN 2
#define OM_BACK 3
#define OM_COUNT 4
static const uint8_t om_rows[OM_COUNT] = { 8, 9, 11, 13 };

static void paint_online() {
  clear_screen();
  vdp_disableSprite(0);
  centerText("ONLINE CHESS", 4);
  text_at(0, 23, GAME_VERSION " BY PRODUCTIONDAVE");
  centerText("W/S CHOOSE   A/D CHANGE", 18);
  centerText("SPACE TO SELECT   ESC BACK", 19);
  gamemode = GAMEMODE_ONLINE;
}

static void draw_online_menu() {
  uint8_t i;
  text_at(MENU_X, om_rows[OM_HOST], "HOST A GAME");
  clear_cols(MENU_X, om_rows[OM_TIME], 20);
  text_at(MENU_X + 2, om_rows[OM_TIME], "TIME    <");
  text_at(MENU_X + 12, om_rows[OM_TIME], (char *)tc_short[net_tc]);
  vdp_setCharAtLocationBuf(MENU_X + 12 + strlen(tc_short[net_tc]) + 1, om_rows[OM_TIME], '>');
  text_at(MENU_X, om_rows[OM_JOIN], "JOIN A GAME");
  text_at(MENU_X, om_rows[OM_BACK], "BACK");
  for (i = 0; i < OM_COUNT; i++)
    vdp_setCharAtLocationBuf(MENU_X - 2, om_rows[i], i == online_sel ? '>' : ' ');
}

// ---- hosting ----
static void start_host() {
  uint16_t sid;
  uint8_t r, tc = net_tc;

  if (!net_open()) return;
  busy("CREATING GAME...");
  r = mp_create(2, MP_FLAG_NO_DISCORD, NULL, NULL, "CHESS", "NABU CHESS", &sid, &my_id);
  if (r != MP_OK) {
    error_banner("COULD NOT CREATE GAME", r);
    net_leave();
    return;
  }
  mp_setSessionData(0, 1, &tc);   // the time control, visible to anyone browsing
  net_host = true;
  paint_wait("WAITING FOR AN OPPONENT", tc_names[net_tc]);
}

// ---- joining: the list of games ----
#define MAX_SESS 8
#define SESS_Y 5

static void paint_browse() {
  uint8_t i, tc;
  char name[16];

  clear_screen();
  centerText("JOIN A GAME", 2);
  if (sess_count == 0) centerText("NO GAMES FOUND", 9);
  for (i = 0; i < sess_count; i++) {
    mp_getSessionInfo(i, &sinfo);
    name_upper(name, sinfo.hostName, 15);
    text_at(2, SESS_Y + i, name);
    tc = sinfo.sessionData[0];
    text_at(18, SESS_Y + i, tc < TC_COUNT ? tc_short[tc] : "?");
    put_num(26, SESS_Y + i, sinfo.ageSeconds / 60);
    vdp_setCharAtLocationBuf(29, SESS_Y + i, 'M');
  }
  centerText("W/S CHOOSE   SPACE JOIN", 20);
  centerText("R REFRESH   ESC BACK", 21);
  gamemode = GAMEMODE_BROWSE;
  browse_dirty = false;
}

static void browse_refresh() {
  uint8_t r;
  clear_screen();
  centerText("JOIN A GAME", 2);
  busy("SEARCHING...");
  sess_count = 0;
  r = mp_listSessions(MP_LIST_JOINABLE, &sess_count);
  if (r != MP_OK) {
    sess_count = 0;
    error_banner("COULD NOT LIST GAMES", r);
  }
  if (sess_count > MAX_SESS) sess_count = MAX_SESS;
  if (sess_sel >= sess_count) sess_sel = 0;
  paint_browse();
}

static void start_join() {
  if (!net_open()) return;
  sess_sel = 0;
  browse_refresh();
}

static void join_selected() {
  uint8_t r;
  if (sess_count == 0) return;
  mp_getSessionInfo(sess_sel, &sinfo);
  busy("JOINING...");
  r = mp_join(sinfo.sessionId, NULL, NULL, &my_id);
  if (r != MP_OK) {
    error_banner("COULD NOT JOIN", r);
    browse_refresh();   // the game is probably gone or full: show what is left
    return;
  }
  net_host = false;
  paint_wait("WAITING FOR THE HOST", "TO START THE GAME");
}

static void gamemode_browse() {
  uint8_t in = read_input(), i;

  switch (in) {
    case IN_UP: if (sess_sel > 0) { sess_sel--; } break;
    case IN_DOWN: if (sess_sel + 1 < sess_count) { sess_sel++; } break;
    case IN_SELECT: join_selected(); return;
    case IN_R: browse_refresh(); return;
    case IN_ESC:
      net_leave();
      paint_online();
      return;
    default: break;
  }
  for (i = 0; i < MAX_SESS; i++) vdp_setCharAtLocationBuf(0, SESS_Y + i, i == sess_sel && i < sess_count ? '>' : ' ');
}

static void gamemode_online() {
  uint8_t in = read_input();

  switch (in) {
    case IN_UP: if (online_sel > 0) online_sel--; break;
    case IN_DOWN: if (online_sel < OM_COUNT - 1) online_sel++; break;
    case IN_LEFT:
      if (online_sel <= OM_TIME) net_tc = net_tc == 0 ? TC_COUNT - 1 : net_tc - 1;
      break;
    case IN_RIGHT:
      if (online_sel <= OM_TIME) net_tc = net_tc == TC_COUNT - 1 ? 0 : net_tc + 1;
      break;
    case IN_SELECT:
      if (online_sel == OM_JOIN) start_join();
      else if (online_sel == OM_BACK) paint_title();
      else start_host();
      return;
    case IN_ESC:
      paint_title();
      return;
    default: break;
  }
  draw_online_menu();
}

// ---- the game ----
static void draw_clock(uint8_t y, uint8_t side) {
  uint16_t s = ng.clock[side] / 10;
  uint8_t m = s / 60;
  uint8_t x = PANEL_X;

  if (m > 99) { m = 99; s = 59; } else s %= 60;
  vdp_setCharAtLocationBuf(x, y, side == WHITE ? 'W' : 'B');
  vdp_setCharAtLocationBuf(x + 2, y, '0' + m / 10);
  vdp_setCharAtLocationBuf(x + 3, y, '0' + m % 10);
  vdp_setCharAtLocationBuf(x + 4, y, ':');
  vdp_setCharAtLocationBuf(x + 5, y, '0' + (uint8_t)s / 10);
  vdp_setCharAtLocationBuf(x + 6, y, '0' + (uint8_t)s % 10);
  vdp_setCharAtLocationBuf(x + 8, y, side == pos.side ? '<' : ' ');
}

static void draw_clocks() {
  if (ng.clock[WHITE] == NET_CLOCK_NONE) return;   // untimed
  draw_clock(9, WHITE);
  draw_clock(10, BLACK);
}

// The game has ended some way other than checkmate and the like.
static void net_end() {
  result = RESULT_NET;
  confirm_resign = false;
  panel_dirty = true;
}

static void set_status_text() {
  char t[32];
  uint8_t n = (ng.ply >> 1) + 1;
  uint8_t i = 0;

  if (!net_host) return;
  if (result != RESULT_NONE) {
    mp_setStatusText("Game over");
    return;
  }
  memcpy(t, "Move ", 5); i = 5;
  if (n >= 100) t[i++] = '0' + n / 100;
  if (n >= 10) t[i++] = '0' + (n / 10) % 10;
  t[i++] = '0' + n % 10;
  strcpy(t + i, pos.side == WHITE ? " - White to play" : " - Black to play");
  mp_setStatusText(t);
}

// The position changed during an online game.
static void net_after_move() {
  if (result != RESULT_NONE && result != RESULT_NET) {
    static const uint8_t reasons[5] = { 0, REASON_CHECKMATE, REASON_STALEMATE, REASON_INSUFFICIENT, REASON_FIFTY };
    netgame_set_result(&ng, &pos, reasons[result]);
  }
  set_status_text();
}

// We play a move: apply it, tell the opponent.
static void net_send_move(const Move *m) {
  uint8_t len = netgame_local_move(&ng, &pos, m, netbuf);
  if (len) mp_send(MP_TARGET_OTHERS, MP_CHANNEL_RELIABLE, len, netbuf);
}

static void net_send(uint8_t len) {
  if (len) mp_send(MP_TARGET_OTHERS, MP_CHANNEL_RELIABLE, len, netbuf);
}

static void start_online_game() {
  MpStartInfo si;
  uint8_t sd[MP_SESSION_DATA_SIZE];
  uint8_t host_side, my_side, tc;

  mp_getStartInfo(&si);
  mp_getSessionData(sd);
  tc = sd[0] < TC_COUNT ? sd[0] : 0;
  host_side = net_host_side(si.seed);
  my_side = net_host ? host_side : (host_side ^ 1);

  new_game(false);
  online = true;
  netgame_init(&ng, my_side, tc);
  flipped = (my_side == BLACK);
  cursor = my_side == WHITE ? 12 : 52;
  move_cursor_sprite();
  last_mp_time = mp_time();
  ms_acc = 0;
  set_status_text();
  gamemode = GAMEMODE_PLAYING;
}

// Once every few frames: the session, incoming packets and the clocks.
static void online_poll() {
  uint8_t from, ch, ev, n = 0;
  uint16_t len, ds;
  uint32_t t;
  Move m;

  if ((ticks & POLL_MASK) != 0 || result != RESULT_NONE) return;
  mp_status(&mst);

  // packets first: a final move can still be queued when the session is already closing
  while (n++ < 6 && (len = mp_recv(netbuf, sizeof(netbuf), &from, &ch)) > 0) {
    if (len > sizeof(netbuf)) continue;   // nothing we send is this long
    snd_cap = false;
    ev = netgame_receive(&ng, &pos, netbuf, len, &m);
    switch (ev) {
      case EV_MOVE:
        format_move(&m, last_move);
        after_move();
        break;
      case EV_RESIGN: case EV_TIMEOUT: case EV_DESYNC: case EV_DRAW_ACCEPTED:
        net_end();
        break;
      case EV_DRAW_OFFER: case EV_DRAW_DECLINED:
        panel_dirty = true;
        break;
      default: break;
    }
    if (result != RESULT_NONE) return;
  }

  if (mst.flags & MP_STATUS_RX_OVERFLOW) {   // packets were lost: the game cannot be trusted any more
    ng.outcome = ng.my_side == WHITE ? OUTCOME_WHITE : OUTCOME_BLACK;
    ng.reason = REASON_DESYNC;
    net_end();
    return;
  }
  if (mst.state == MP_STATE_CLOSED || mst.state == MP_STATE_ENDED || mst.state == MP_STATE_NONE ||
      (mst.state == MP_STATE_IN_GAME && mst.playerCount < 2)) {
    netgame_abandoned(&ng);
    net_end();
    return;
  }

  t = mp_time();
  {
    uint32_t dms = t - last_mp_time + ms_acc;
    last_mp_time = t;
    ds = (uint16_t)(dms / 100);
    ms_acc = (uint8_t)(dms % 100);
  }
  if (ds) {
    uint8_t out = 0;
    if (netgame_tick(&ng, &pos, ds, netbuf, &out)) {
      net_send(out);
      net_end();
    }
  }
  draw_clocks();
}

// Key presses that only exist online: resign, draw offers and their answers.
static void online_input(uint8_t in) {
  if (result != RESULT_NONE || promoting) return;
  if (confirm_resign) {
    if (ANSWER_YES(in)) {
      net_send(netgame_resign(&ng, netbuf));
      net_end();
    } else if (ANSWER_NO(in)) {
      confirm_resign = false;
      panel_dirty = true;
    }
  } else if (ng.draw_pending) {
    if (in == IN_Y) {   // keys only: the joystick button has to stay free for moving
      net_send(netgame_accept_draw(&ng, netbuf));
      net_end();
    } else if (in == IN_N) {
      net_send(netgame_decline_draw(&ng, netbuf));
      panel_dirty = true;
    }
  } else if (in == IN_R) {
    confirm_resign = true;
    panel_dirty = true;
  } else if (in == IN_X && !ng.draw_offered) {
    net_send(netgame_offer_draw(&ng, netbuf));
    panel_dirty = true;
  }
}

static const char *net_result_text() {
  bool won = ng.outcome == (ng.my_side == WHITE ? OUTCOME_WHITE : OUTCOME_BLACK);
  switch (ng.reason) {
    case REASON_RESIGN: return won ? "OPPONENT RESIGNED" : "YOU RESIGNED";
    case REASON_TIMEOUT: return won ? "OPPONENT'S TIME RAN OUT" : "YOUR TIME RAN OUT";
    case REASON_AGREED: return "DRAW AGREED";
    case REASON_ABANDONED: return "OPPONENT LEFT THE GAME";
    case REASON_DESYNC: return "OPPONENT DESYNC";
    default: return "GAME OVER";
  }
}

static const char *net_outcome_text() {
  if (ng.outcome == OUTCOME_DRAW) return "DRAW";
  return ng.outcome == (ng.my_side == WHITE ? OUTCOME_WHITE : OUTCOME_BLACK) ? "YOU WIN!" : "YOU LOSE";
}

// Waiting for the opponent (host) or for the host to start (joiner)
static void gamemode_wait() {
  uint8_t in = read_input(), r;

  if (in == IN_ESC) {
    net_leave();
    paint_title();
    return;
  }
  if ((ticks & POLL_MASK) != 0) return;
  mp_status(&mst);
  if (mst.state == MP_STATE_CLOSED || mst.state == MP_STATE_ENDED || mst.state == MP_STATE_NONE) {
    net_leave();
    show_banner(net_host ? "THE SESSION CLOSED" : "THE HOST LEFT", NULL);
    paint_title();
    return;
  }
  if (net_host && mst.state == MP_STATE_LOBBY && mst.playerCount >= 2) {
    busy("OPPONENT JOINED");
    r = mp_start();
    if (r != MP_OK && r != MP_ERR_STARTED) {
      error_banner("COULD NOT START", r);
      net_leave();
      paint_title();
      return;
    }
    mp_status(&mst);
  }
  if (mst.state == MP_STATE_IN_GAME) start_online_game();
}

#endif // !TARGET_RETRO

// The message lines under the board: prompts, then a warning when the side to move is in check.
static void status_message() {
  if (promoting || result != RESULT_NONE) return;
  if (confirm_resign) show_message("RESIGN THIS GAME?", NULL, "Y YES   N NO (JOY BTN/LEFT)");
#ifndef TARGET_RETRO
  else if (online && ng.draw_pending) show_message("OPPONENT OFFERS A DRAW", NULL, "Y ACCEPT   N DECLINE");
  else if (online && ng.draw_offered) show_message("DRAW OFFERED", NULL, NULL);
#endif
  else if (chess_in_check(&pos, pos.side)) show_message(NULL, pos.side == WHITE ? "WHITE IS IN CHECK" : "BLACK IS IN CHECK", NULL);
  else show_message(NULL, NULL, NULL);
}

// ---------------------------------------------------------------------------
// Demo (attract mode): the computer plays itself on the title screen's behalf
// ---------------------------------------------------------------------------
static void start_demo() {
  srand(rng_seed);
  new_game(false);
  demo_phase = 0;
  demo_wait = 0;
  demo_plies = 0;
  gamemode = GAMEMODE_ATTRACT;
  if (demo_grace == 0) demo_grace = 45;   // the key that started the demo may still be down or repeating: ignore keys for a moment
}

static void gamemode_attract() {
  {
    // A key press leaves the demo. The joystick counts when it changes to a new non-zero state, so a
    // direction that is stuck "on" (a missed key release) cannot keep the demo from being left, or
    // end it by itself. The grace period is a fixed length for the same reason.
    uint8_t k = getKey();
    uint8_t j = JOY_ANY();
    bool pressed = k != 0 || (j != 0 && j != demo_joy);
    demo_joy = j;
    if (demo_grace) {
      demo_grace--;
    } else if (pressed) {
      paint_title();
      return;
    }
  }
  if (demo_wait) {
    demo_wait--;
  } else {
    switch (demo_phase) {
      case 0:   // choose the next move: random for the first few so the games differ, then the search
        if (result != RESULT_NONE || demo_plies >= DEMO_MAX_PLIES) {
          if (result != RESULT_NONE) show_message(result_text(result), NULL, NULL);
          demo_phase = 3;
          demo_wait = 180;
        } else if (demo_plies < 4) {
          demo_move = legal[rand() % legal_n];
          demo_phase = 1;
        } else {
          ai_start(&pos, 1);
          demo_phase = 4;
        }
        break;
      case 4:
        if (ai_step()) {
          demo_move = ai_best;
          demo_phase = 1;
        }
        break;
      case 1:   // the cursor goes to the piece and picks it up
        cursor = demo_move.from;
        select_square(cursor);
        move_cursor_sprite();
        demo_phase = 2;
        demo_wait = 30;
        break;
      case 2:   // ...and carries it to its destination
        cursor = demo_move.to;
        move_cursor_sprite();
        demo_phase = 5;
        demo_wait = 25;
        break;
      case 5:
        apply_move(&demo_move);
        demo_plies++;
        demo_phase = 0;
        demo_wait = 10;
        break;
      default:  // 3: the game is over; start another
        start_demo();
        demo_grace = 0;
        return;
    }
  }
  if (board_dirty) draw_board();
  if (panel_dirty) {
    draw_panel();
    status_message();
  }
}

// ---------------------------------------------------------------------------
// Game modes
// ---------------------------------------------------------------------------
static void gamemode_title() {
  uint8_t in = read_input();

  if (key_activity) idle_frames = 0;
  else if (++idle_frames >= ATTRACT_FRAMES) {
    start_demo();
    return;
  }

  switch (in) {
    case IN_UP:
      if (selected_menu > 0) selected_menu--;
      break;
    case IN_DOWN:
      if (selected_menu < MENU_COUNT - 1) selected_menu++;
      break;
    case IN_LEFT:
      if (selected_menu == MENU_LEVEL && ai_level > 1) ai_level--;
      else if (selected_menu == MENU_COLOUR) colour_choice = colour_choice == 0 ? COLOUR_RANDOM : colour_choice - 1;
      break;
    case IN_RIGHT:
      if (selected_menu == MENU_LEVEL && ai_level < AI_MAXDEPTH) ai_level++;
      else if (selected_menu == MENU_COLOUR) colour_choice = colour_choice == COLOUR_RANDOM ? 0 : colour_choice + 1;
      break;
    case IN_SELECT:
      if (selected_menu == MENU_QUIT) {
        gamemode = GAMEMODE_QUIT;
      } else if (selected_menu == MENU_DEMO) {
        start_demo();
      } else if (selected_menu == MENU_ONLINE) {
#ifdef TARGET_RETRO
        show_banner("MULTIPLAYER NOT SUPPORTED", "ON THIS COMPUTER");
        paint_title();
#else
        online_sel = OM_HOST;
        paint_online();
#endif
      } else {
        // 1 PLAYER and its two option lines all start a game against the computer
        new_game(selected_menu != MENU_HOTSEAT);
        gamemode = GAMEMODE_PLAYING;
      }
      return;
    case IN_ESC:
      gamemode = GAMEMODE_QUIT;
      return;
    default:
      break;
  }
  draw_menu();
}

static void gamemode_playing() {
  uint8_t in = read_input();

  if (in == IN_ESC) {
    if (promoting) {  // ESC while choosing a promotion piece just cancels the move
      promoting = false;
      panel_dirty = true;
      return;
    }
    if (result == RESULT_NONE && (IS_ONLINE || vs_computer)) {   // leaving a game against someone is resigning it
      confirm_resign = !confirm_resign;
      panel_dirty = true;
      return;
    }
#ifndef TARGET_RETRO
    net_leave();
#endif
    paint_title();
    return;
  }

#ifndef TARGET_RETRO
  if (online) {
    online_poll();
    online_input(in);
    if (!promoting && (in == IN_R || in == IN_X || in == IN_Y || in == IN_N)) in = IN_NONE;   // used up (N and R are also promotion keys)
  }
#endif

  if (!IS_ONLINE && vs_computer && confirm_resign && result == RESULT_NONE) {   // resigning against the computer
    if (ANSWER_YES(in)) {
      confirm_resign = false;
      ai_thinking = false;
      result = RESULT_RESIGN;
      panel_dirty = true;
    } else if (ANSWER_NO(in)) {
      confirm_resign = false;
      panel_dirty = true;
    }
  }
  if (confirm_resign) in = IN_NONE;   // only Y and N count while the question is up

  if (result != RESULT_NONE) {
    if (!over_shown) {
      // the game just ended: show how
      over_shown = true;
      snd(36, 12);
      if (board_dirty) draw_board();
      if (panel_dirty) draw_panel();
#ifndef TARGET_RETRO
      if (online) show_message(result == RESULT_NET ? net_result_text() : result_text(result), net_outcome_text(), "PRESS A KEY");
      else
#endif
      show_message(result_text(result), NULL, "PRESS A KEY");
      vdp_disableSprite(0);
    } else if (in != IN_NONE) {
      // any key (or the joystick button) returns to the menu
#ifndef TARGET_RETRO
      net_leave();
#endif
      paint_title();
    }
    return;
  }

  if (ai_thinking) {
    if (in == IN_FLIP) {
      flipped = !flipped;
      board_dirty = true;
      move_cursor_sprite();
    }
    if (ai_step()) {
      ai_thinking = false;
      apply_move(&ai_best);
    } else {
      draw_progress();
    }
  } else if (promoting) {
    switch (in) {
      case IN_Q: case IN_UP: finish_promotion(QUEEN); break;     // the joystick: up, right, down, left
      case IN_R: case IN_RIGHT: finish_promotion(ROOK); break;
      case IN_B: case IN_DOWN: finish_promotion(BISHOP); break;
      case IN_N: case IN_LEFT: finish_promotion(KNIGHT); break;
      default: break;
    }
  } else {
    switch (in) {
      case IN_LEFT: move_cursor(-1, 0); break;
      case IN_RIGHT: move_cursor(1, 0); break;
      case IN_UP: move_cursor(0, -1); break;
      case IN_DOWN: move_cursor(0, 1); break;
      case IN_SELECT: press_select(); break;
      case IN_FLIP:
        flipped = !flipped;
        board_dirty = true;
        move_cursor_sprite();
        break;
      default: break;
    }
  }

  // the computer answers as soon as the human's move is on the board
  if (vs_computer && result == RESULT_NONE && !promoting && !ai_thinking && pos.side == ai_side) {
    clear_selection();
    ai_thinking = true;
    ai_start(&pos, ai_level);
    board_dirty = true;
    panel_dirty = true;
  }

  if (board_dirty) draw_board();
  if (panel_dirty) {
    draw_panel();
    if (ai_thinking) draw_progress();
#ifndef TARGET_RETRO
    status_message();
#endif
  }
}

// main entry point of the application.
void main() {
  init();
  paint_title();
  start_demo();   // the program opens with the demo; any key leaves it for the title screen

  while (running) {
    switch (gamemode) {
      case GAMEMODE_TITLE:
        gamemode_title();
        break;
      case GAMEMODE_PLAYING:
        gamemode_playing();
        break;
      case GAMEMODE_ATTRACT:
        gamemode_attract();
        break;
#ifndef TARGET_RETRO
      case GAMEMODE_ONLINE:
        gamemode_online();
        break;
      case GAMEMODE_BROWSE:
        gamemode_browse();
        break;
      case GAMEMODE_WAIT:
        gamemode_wait();
        break;
#endif
      case GAMEMODE_QUIT:
        running = false;
      default:
        break;
    }
    vdp_waitVDPReadyInt();
    vdp_refreshViewPort();
    ticks++;
    rng_seed++;
    if (tick_frames && --tick_frames == 0) ayWrite(8, 0);   // end of a cursor tick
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
