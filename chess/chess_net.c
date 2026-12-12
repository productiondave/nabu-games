#include "chess_net.h"

/* Time controls. Index 0 is untimed. Times are in deciseconds. */
const char *const tc_names[TC_COUNT] = { "UNTIMED", "5 MIN", "10 MIN", "15 MIN + 10 SEC" };

uint16_t tc_initial_ds(uint8_t tc) {
  switch (tc) {
    case 1: return 3000;   /* 5 minutes  */
    case 2: return 6000;   /* 10 minutes */
    case 3: return 9000;   /* 15 minutes */
    default: return NET_CLOCK_NONE;
  }
}

uint16_t tc_increment_ds(uint8_t tc) {
  return tc == 3 ? 100 : 0; /* 10 seconds */
}

/* ---------------------------------------------------------------------------------------------
 * Wire format
 * ------------------------------------------------------------------------------------------- */
uint8_t net_encode(const NetMsg *m, uint8_t *buf) {
  buf[0] = m->type;
  if (m->type == NET_MOVE) {
    buf[1] = m->ply;
    buf[2] = m->from;
    buf[3] = m->to;
    buf[4] = m->promo;
    buf[5] = (uint8_t)(m->clock >> 8);
    buf[6] = (uint8_t)(m->clock & 0xFF);
    return 7;
  }
  return 1;
}

bool net_decode(const uint8_t *buf, uint16_t len, NetMsg *m) {
  if (len < 1) return false;
  m->type = buf[0];
  m->ply = m->from = m->to = m->promo = 0;
  m->clock = NET_CLOCK_NONE;
  switch (buf[0]) {
    case NET_MOVE:
      if (len != 7) return false;
      m->ply = buf[1];
      m->from = buf[2];
      m->to = buf[3];
      m->promo = buf[4];
      m->clock = ((uint16_t)buf[5] << 8) | buf[6];
      return true;
    case NET_RESIGN:
    case NET_DRAW_OFFER:
    case NET_DRAW_ACCEPT:
    case NET_DRAW_DECLINE:
    case NET_TIMEOUT:
    case NET_REMATCH:
      return len == 1;
    default:
      return false;
  }
}

static uint8_t encode_simple(uint8_t type, uint8_t *buf) {
  NetMsg m;
  m.type = type; m.ply = m.from = m.to = m.promo = 0; m.clock = NET_CLOCK_NONE;
  return net_encode(&m, buf);
}

/* ---------------------------------------------------------------------------------------------
 * Game state
 * ------------------------------------------------------------------------------------------- */
void netgame_init(NetGame *g, uint8_t my_side, uint8_t tc) {
  g->my_side = my_side;
  g->ply = 0;
  g->outcome = OUTCOME_NONE;
  g->reason = REASON_NONE;
  g->draw_offered = false;
  g->draw_pending = false;
  g->tc = tc;
  g->clock[WHITE] = g->clock[BLACK] = tc_initial_ds(tc);
  g->inc = tc_increment_ds(tc);
}

uint8_t net_host_side(uint32_t seed) {
  return (seed & 1) ? WHITE : BLACK;
}

static void win_for(NetGame *g, uint8_t side, uint8_t reason) {
  g->outcome = side == WHITE ? OUTCOME_WHITE : OUTCOME_BLACK;
  g->reason = reason;
}

static uint16_t add_clock(uint16_t clock, uint16_t inc) {
  uint32_t t;
  if (clock == NET_CLOCK_NONE) return clock;
  t = (uint32_t)clock + inc;
  return t >= NET_CLOCK_NONE ? NET_CLOCK_NONE - 1 : (uint16_t)t;
}

uint8_t netgame_local_move(NetGame *g, Pos *pos, const Move *m, uint8_t *buf) {
  NetMsg msg;
  Undo u;

  if (g->outcome != OUTCOME_NONE || pos->side != g->my_side) return 0;
  if (!chess_is_legal(pos, m)) return 0;

  chess_make(pos, m, &u);
  g->clock[g->my_side] = add_clock(g->clock[g->my_side], g->inc);
  g->draw_pending = false;   /* moving on without answering a draw offer declines it */

  msg.type = NET_MOVE;
  msg.ply = g->ply++;
  msg.from = m->from;
  msg.to = m->to;
  msg.promo = m->promo;
  msg.clock = g->clock[g->my_side];
  return net_encode(&msg, buf);
}

uint8_t netgame_receive(NetGame *g, Pos *pos, const uint8_t *buf, uint16_t len, Move *applied) {
  NetMsg msg;
  uint8_t opp = g->my_side ^ 1;

  if (!net_decode(buf, len, &msg)) return EV_NONE;
  if (msg.type == NET_REMATCH) return EV_REMATCH;
  if (g->outcome != OUTCOME_NONE) return EV_NONE;   /* the game is over; late packets are ignored */

  switch (msg.type) {
    case NET_MOVE: {
      Move m;
      Undo u;
      m.from = msg.from; m.to = msg.to; m.promo = msg.promo;
      if (pos->side != opp || msg.ply != g->ply || !chess_is_legal(pos, &m)) {
        win_for(g, g->my_side, REASON_DESYNC);
        return EV_DESYNC;
      }
      chess_make(pos, &m, &u);
      g->ply++;
      g->clock[opp] = msg.clock;
      g->draw_offered = false;   /* an offer lapses when the opponent moves */
      g->draw_pending = false;   /* ... and so does one they made earlier */
      if (applied) *applied = m;
      return EV_MOVE;
    }
    case NET_RESIGN:
      win_for(g, g->my_side, REASON_RESIGN);
      return EV_RESIGN;
    case NET_DRAW_OFFER:
      g->draw_pending = true;
      return EV_DRAW_OFFER;
    case NET_DRAW_ACCEPT:
      if (!g->draw_offered) return EV_NONE;
      g->outcome = OUTCOME_DRAW;
      g->reason = REASON_AGREED;
      return EV_DRAW_ACCEPTED;
    case NET_DRAW_DECLINE:
      if (!g->draw_offered) return EV_NONE;
      g->draw_offered = false;
      return EV_DRAW_DECLINED;
    case NET_TIMEOUT:
      if (g->clock[opp] == NET_CLOCK_NONE) return EV_NONE;   /* an untimed game has no flag to fall */
      g->clock[opp] = 0;
      win_for(g, g->my_side, REASON_TIMEOUT);
      return EV_TIMEOUT;
    default:
      return EV_NONE;
  }
}

uint8_t netgame_resign(NetGame *g, uint8_t *buf) {
  if (g->outcome != OUTCOME_NONE) return 0;
  win_for(g, g->my_side ^ 1, REASON_RESIGN);
  return encode_simple(NET_RESIGN, buf);
}

uint8_t netgame_offer_draw(NetGame *g, uint8_t *buf) {
  if (g->outcome != OUTCOME_NONE || g->draw_offered) return 0;
  g->draw_offered = true;
  return encode_simple(NET_DRAW_OFFER, buf);
}

uint8_t netgame_accept_draw(NetGame *g, uint8_t *buf) {
  if (g->outcome != OUTCOME_NONE || !g->draw_pending) return 0;
  g->draw_pending = false;
  g->outcome = OUTCOME_DRAW;
  g->reason = REASON_AGREED;
  return encode_simple(NET_DRAW_ACCEPT, buf);
}

uint8_t netgame_decline_draw(NetGame *g, uint8_t *buf) {
  if (g->outcome != OUTCOME_NONE || !g->draw_pending) return 0;
  g->draw_pending = false;
  return encode_simple(NET_DRAW_DECLINE, buf);
}

bool netgame_tick(NetGame *g, const Pos *pos, uint16_t ds, uint8_t *buf, uint8_t *out_len) {
  uint8_t side = pos->side;

  *out_len = 0;
  if (g->outcome != OUTCOME_NONE || g->clock[side] == NET_CLOCK_NONE) return false;
  if (ds < g->clock[side]) {
    g->clock[side] -= ds;
    return false;
  }
  g->clock[side] = 0;
  win_for(g, side ^ 1, REASON_TIMEOUT);
  if (side == g->my_side) *out_len = encode_simple(NET_TIMEOUT, buf);   /* tell the opponent we flagged */
  return true;
}

void netgame_abandoned(NetGame *g) {
  if (g->outcome == OUTCOME_NONE) win_for(g, g->my_side, REASON_ABANDONED);
}

void netgame_set_result(NetGame *g, const Pos *pos, uint8_t reason) {
  if (g->outcome != OUTCOME_NONE) return;
  g->reason = reason;
  if (reason == REASON_CHECKMATE) g->outcome = pos->side == WHITE ? OUTCOME_BLACK : OUTCOME_WHITE; /* side to move is mated */
  else g->outcome = OUTCOME_DRAW;
}
