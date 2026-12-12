#include "chess_rules.h"
#include "chess_tables.h"


static const uint8_t back_rank[8] = { ROOK, KNIGHT, BISHOP, QUEEN, KING, BISHOP, KNIGHT, ROOK };

void chess_init(Pos *p) {
  uint8_t i;
  for (i = 0; i < 64; ++i) p->board[i] = EMPTY;
  for (i = 0; i < 8; ++i) {
    p->board[i]      = back_rank[i];
    p->board[8 + i]  = PAWN;
    p->board[48 + i] = PAWN | BLACK_BIT;
    p->board[56 + i] = back_rank[i] | BLACK_BIT;
  }
  p->side = WHITE;
  p->castle = CASTLE_WK | CASTLE_WQ | CASTLE_BK | CASTLE_BQ;
  p->ep = NO_SQ;
  p->halfmove = 0;
  p->fullmove = 1;
}

/* Is square sq attacked by any piece of side bySide? */
uint8_t chess_attacked(const Pos *p, uint8_t sq, uint8_t bySide) {
  uint8_t bit = bySide ? BLACK_BIT : 0, pc, i, n, s, x;
  const uint8_t *t;
  int8_t step;
  uint8_t file = sq & 7;

  /* pawns: a white pawn attacks upward, so it sits one rank BELOW the target */
  if (bySide == WHITE) {
    if (sq >= 8) {
      if (file > 0 && p->board[sq - 9] == PAWN) return 1;
      if (file < 7 && p->board[sq - 7] == PAWN) return 1;
    }
  } else if (sq < 56) {
    if (file > 0 && p->board[sq + 7] == (PAWN | BLACK_BIT)) return 1;
    if (file < 7 && p->board[sq + 9] == (PAWN | BLACK_BIT)) return 1;
  }

  t = tbl_knight[sq];
  while ((x = *t++) != 0xFF) if (p->board[x] == (KNIGHT | bit)) return 1;
  t = tbl_king[sq];
  while ((x = *t++) != 0xFF) if (p->board[x] == (KING | bit)) return 1;

  for (i = 0; i < 8; ++i) {
    n = tbl_ray[sq][i];
    step = tbl_step[i];
    s = sq;
    while (n--) {
      s += step;
      pc = p->board[s];
      if (pc != EMPTY) {
        if ((pc & BLACK_BIT) == bit) {
          pc &= 7;
          if (pc == QUEEN || (i < 4 ? pc == BISHOP : pc == ROOK)) return 1;
        }
        break;
      }
    }
  }
  return 0;
}

static uint8_t find_king(const Pos *p, uint8_t side) {
  uint8_t i, k = KING | (side ? BLACK_BIT : 0);
  for (i = 0; i < 64; ++i) if (p->board[i] == k) return i;
  return NO_SQ;
}

uint8_t chess_in_check(const Pos *p, uint8_t side) {
  uint8_t k = find_king(p, side);
  return k != NO_SQ && chess_attacked(p, k, side ^ 1);
}

void chess_make(Pos *p, const Move *m, Undo *u) {
  uint8_t pc = p->board[m->from], cap = p->board[m->to], t = pc & 7;
  uint8_t bit = pc & BLACK_BIT;

  u->moved = pc; u->captured = cap; u->castle = p->castle; u->ep = p->ep; u->halfmove = p->halfmove;

  p->board[m->from] = EMPTY;
  if (t == PAWN && m->to == p->ep && cap == EMPTY) {
    /* en passant: captured pawn sits behind the target square */
    uint8_t csq = bit ? m->to + 8 : m->to - 8;
    u->captured = p->board[csq];
    p->board[csq] = EMPTY;
  }
  p->board[m->to] = m->promo ? (m->promo | bit) : pc;

  if (t == KING) {
    if (m->to == m->from + 2) { p->board[m->from + 1] = p->board[m->from + 3]; p->board[m->from + 3] = EMPTY; }
    else if (m->from == m->to + 2) { p->board[m->from - 1] = p->board[m->from - 4]; p->board[m->from - 4] = EMPTY; }
  }

  /* castling rights: any move from/to a rook or king home square clears them */
  if (m->from == 4  || m->to == 4)  p->castle &= ~(CASTLE_WK | CASTLE_WQ);
  if (m->from == 60 || m->to == 60) p->castle &= ~(CASTLE_BK | CASTLE_BQ);
  if (m->from == 0  || m->to == 0)  p->castle &= ~CASTLE_WQ;
  if (m->from == 7  || m->to == 7)  p->castle &= ~CASTLE_WK;
  if (m->from == 56 || m->to == 56) p->castle &= ~CASTLE_BQ;
  if (m->from == 63 || m->to == 63) p->castle &= ~CASTLE_BK;

  p->ep = NO_SQ;
  if (t == PAWN && (m->to - m->from == 16 || m->from - m->to == 16)) p->ep = (m->from + m->to) >> 1;

  if (t == PAWN || u->captured != EMPTY) p->halfmove = 0;
  else if (p->halfmove < 255) p->halfmove++;

  if (p->side == BLACK) p->fullmove++;
  p->side ^= 1;
}

void chess_unmake(Pos *p, const Move *m, const Undo *u) {
  uint8_t pc = u->moved, t = pc & 7, bit = pc & BLACK_BIT;

  p->side ^= 1;
  if (p->side == BLACK) p->fullmove--;

  p->board[m->from] = pc;
  if (t == PAWN && m->to == u->ep) {
    /* a pawn landing on the en-passant square is always an en-passant capture:
     * the destination was empty, the captured pawn was behind it */
    uint8_t csq = bit ? m->to + 8 : m->to - 8;
    p->board[m->to] = EMPTY;
    p->board[csq] = u->captured;
  } else {
    p->board[m->to] = u->captured;
  }

  if (t == KING) {
    if (m->to == m->from + 2) { p->board[m->from + 3] = p->board[m->from + 1]; p->board[m->from + 1] = EMPTY; }
    else if (m->from == m->to + 2) { p->board[m->from - 4] = p->board[m->from - 1]; p->board[m->from - 1] = EMPTY; }
  }

  p->castle = u->castle; p->ep = u->ep; p->halfmove = u->halfmove;
}

/* chess_captures() sets this so that chess_pseudo() skips quiet moves */
static uint8_t gen_caps;

/* Stores a move. A macro, not a function: this is the innermost loop of the AI search. */
#define ADD(f, t_, pr) do { mv->from = (f); mv->to = (t_); mv->promo = (pr); mv++; n++; } while (0)

/* Pseudo-legal moves (may leave own king in check). */
uint8_t chess_pseudo(const Pos *p, Move *out) {
  const uint8_t *board = p->board;
  const uint8_t caps = gen_caps;
  const uint8_t bit = p->side ? BLACK_BIT : 0;
  Move *mv = out;
  uint8_t n = 0, sq, pc, t, i, dst, target;
  const uint8_t *tt;

  for (sq = 0; sq < 64; ++sq) {
    pc = board[sq];
    if (pc == EMPTY || (pc & BLACK_BIT) != bit) continue;
    t = pc & 7;

    if (t == PAWN) {
      uint8_t file = sq & 7;
      int8_t fwd = bit ? -8 : 8;
      uint8_t push = sq + fwd;
      uint8_t last = (push < 8 || push >= 56); /* the push reaches the last rank: promotion */

      if (board[push] == EMPTY) {
        if (last) { for (i = QUEEN; i >= KNIGHT; --i) ADD(sq, push, i); }
        else if (!caps) {
          ADD(sq, push, 0);
          if ((bit ? sq >= 48 : sq < 16) && board[push + fwd] == EMPTY) ADD(sq, push + fwd, 0);
        }
      }
      for (i = 0; i < 2; ++i) {
        if (i ? file == 7 : file == 0) continue;
        dst = i ? push + 1 : push - 1;
        target = board[dst];
        if ((target != EMPTY && (target & BLACK_BIT) != bit) || dst == p->ep) {
          if (last) { uint8_t k; for (k = QUEEN; k >= KNIGHT; --k) ADD(sq, dst, k); }
          else ADD(sq, dst, 0);
        }
      }
    } else if (t == KNIGHT || t == KING) {
      tt = (t == KNIGHT) ? tbl_knight[sq] : tbl_king[sq];
      while ((dst = *tt++) != 0xFF) {
        target = board[dst];
        if (target == EMPTY ? !caps : (target & BLACK_BIT) != bit) ADD(sq, dst, 0);
      }
      if (t == KING && !caps && sq == (bit ? 60 : 4)) {
        uint8_t them = bit ? WHITE : BLACK;
        uint8_t ks = bit ? CASTLE_BK : CASTLE_WK, qs = bit ? CASTLE_BQ : CASTLE_WQ;
        if ((p->castle & (ks | qs)) && !chess_attacked(p, sq, them)) {
          if ((p->castle & ks) && board[sq + 1] == EMPTY && board[sq + 2] == EMPTY
              && !chess_attacked(p, sq + 1, them) && !chess_attacked(p, sq + 2, them))
            ADD(sq, sq + 2, 0);
          if ((p->castle & qs) && board[sq - 1] == EMPTY && board[sq - 2] == EMPTY && board[sq - 3] == EMPTY
              && !chess_attacked(p, sq - 1, them) && !chess_attacked(p, sq - 2, them))
            ADD(sq, sq - 2, 0);
        }
      }
    } else {
      const uint8_t *rays = tbl_ray[sq];
      uint8_t lo = (t == ROOK) ? 4 : 0, hi = (t == BISHOP) ? 4 : 8, len;
      for (i = lo; i < hi; ++i) {
        int8_t step = tbl_step[i];
        len = rays[i];
        dst = sq;
        while (len--) {
          dst += step;
          target = board[dst];
          if (target == EMPTY) {
            if (!caps) ADD(sq, dst, 0);
          } else {
            if ((target & BLACK_BIT) != bit) ADD(sq, dst, 0);
            break;
          }
        }
      }
    }
  }
  return n;
}

/* Pseudo-legal captures and promotions only (for quiescence search). */
uint8_t chess_captures(const Pos *p, Move *out) {
  uint8_t n;
  gen_caps = 1;
  n = chess_pseudo(p, out);
  gen_caps = 0;
  return n;
}

uint8_t chess_legal(Pos *p, Move *out) {
  Move tmp[MAX_MOVES + 32];
  Undo u;
  uint8_t n, i, count = 0, side = p->side;

  n = chess_pseudo(p, tmp);
  for (i = 0; i < n; ++i) {
    chess_make(p, &tmp[i], &u);
    if (!chess_in_check(p, side)) out[count++] = tmp[i];
    chess_unmake(p, &tmp[i], &u);
  }
  return count;
}

uint8_t chess_is_legal(Pos *p, const Move *m) {
  Move list[MAX_MOVES];
  uint8_t n = chess_legal(p, list), i;
  for (i = 0; i < n; ++i)
    if (list[i].from == m->from && list[i].to == m->to && list[i].promo == m->promo) return 1;
  return 0;
}

uint8_t chess_insufficient(const Pos *p) {
  uint8_t i, minors = 0, pc;
  for (i = 0; i < 64; ++i) {
    pc = p->board[i] & 7;
    if (pc == EMPTY || pc == KING) continue;
    if (pc == KNIGHT || pc == BISHOP) { if (++minors > 1) return 0; }
    else return 0;
  }
  return 1;
}
