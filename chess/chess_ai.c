/* Computer opponent: negamax + alpha-beta + capture quiescence over chess_rules.
 *
 * The search is time-sliced so the UI stays responsive on a Z80: ai_start() copies the position and
 * lists the root moves, then every call to ai_step() searches ONE root move and returns 1 once all
 * of them are done.  The chosen move is in ai_best.  Include after chess_rules.c. */

#include <stdlib.h>
#include <stdbool.h>
#include "chess_rules.h"

#define AI_MATE 30000
#define AI_INF 31000
#ifndef AI_QPLIES
#define AI_QPLIES 4                 /* capture-only plies searched past the nominal depth */
#endif
#define AI_MAXDEPTH 3
#define AI_MAXPLY (AI_MAXDEPTH + AI_QPLIES + 1)

static const int16_t ai_val[7] = { 0, 100, 320, 330, 500, 900, 0 };

/* 3 in the centre, 0 on the rim: a positional bonus for knights, bishops, queens and pawns */
static const uint8_t ai_centre[64] = {
  0,0,0,0,0,0,0,0,
  0,1,1,1,1,1,1,0,
  0,1,2,2,2,2,1,0,
  0,1,2,3,3,2,1,0,
  0,1,2,3,3,2,1,0,
  0,1,2,2,2,2,1,0,
  0,1,1,1,1,1,1,0,
  0,0,0,0,0,0,0,0
};

static Pos ai_work;
static uint8_t ai_ksq[2];
static Move ai_plist[AI_MAXPLY][MAX_MOVES];
static uint8_t ai_pkey[AI_MAXPLY][MAX_MOVES]; /* ordering keys, one set per ply (recursion must not clobber them) */
static uint8_t ai_key[MAX_MOVES];                 /* root only */
static int16_t ai_rscore[MAX_MOVES];              /* root only: shallow scores used for ordering */
static Move ai_root[MAX_MOVES];
static uint8_t ai_root_n, ai_root_i;
static int16_t ai_best_score;
static uint8_t ai_ties;
static Move ai_best;

/* Iterative deepening: depth 1, then 2, ... up to the level's depth. Every iteration searches the previous
 * iteration's best move first. From the second iteration on, each is limited by a node budget (a position
 * costs about 15-25 ms on a 3.58 MHz Z80, so this bounds the thinking time: level 2 about 7 s and level 3
 * about 18 s in the worst case). If an iteration runs out, the search stops and the answer from the completed
 * one before it stands, unless the unfinished one already found something better. A level that wants to reach
 * depth 3 needs a bigger depth-2 budget, or depth 2 would run out and depth 3 would never start.
 * Indexed [level][iteration]. */
static const uint16_t ai_budgets[AI_MAXDEPTH + 1][AI_MAXDEPTH + 1] = {
  { 0, 0,      0,   0   },
  { 0, 65535u, 0,   0   },   /* level 1: depth 1 */
  { 0, 65535u, 300, 0   },   /* level 2: depth 2 */
  { 0, 65535u, 450, 300 },   /* level 3: depth 3 */
};
static uint8_t ai_target, ai_iter, ai_iter_done;
static Move ai_prev_best;
static uint16_t ai_used, ai_budget;
static bool ai_abort;
#ifdef AI_STATS
uint32_t ai_nodes, ai_scans;
#endif

uint8_t ai_progress_done() { return ai_root_i; }
uint8_t ai_progress_total() { return ai_root_n; }

/* Value of a piece standing on a square, always positive (the caller applies the colour sign) */
static int16_t ai_pval(uint8_t pc, uint8_t sq) {
  uint8_t t = pc & 7;
  int16_t v = ai_val[t];
  if (t == PAWN) {
    uint8_t rank = (pc & BLACK_BIT) ? 7 - (sq >> 3) : (sq >> 3);
    v += rank * 4 + ai_centre[sq] * 2;
  } else if (t != ROOK && t != KING) {
    v += ai_centre[sq] * 5;
  }
  return v;
}

/* The running evaluation, white's point of view. It is updated incrementally around every
 * move instead of rescanning the board at each leaf (that scan was 27% of the search time). */
static int16_t ai_score;

static void ai_eval_full() {
  uint8_t sq, pc;
  ai_score = 0;
  for (sq = 0; sq < 64; sq++) {
    pc = ai_work.board[sq];
    if (pc != EMPTY) ai_score += (pc & BLACK_BIT) ? -ai_pval(pc, sq) : ai_pval(pc, sq);
  }
}

/* Change in ai_score caused by move m, which must be played next on ai_work. */
static int16_t ai_delta(const Move *m) {
  uint8_t pc = ai_work.board[m->from], cap = ai_work.board[m->to], bit = pc & BLACK_BIT;
  uint8_t np = m->promo ? (m->promo | bit) : pc;
  int16_t gain = ai_pval(np, m->to) - ai_pval(pc, m->from);

  if (cap != EMPTY) gain += ai_pval(cap, m->to);
  else if ((pc & 7) == PAWN && ((m->from ^ m->to) & 7)) /* en passant */
    gain += ai_pval(PAWN | (bit ^ BLACK_BIT), bit ? m->to + 8 : m->to - 8);
  return bit ? -gain : gain;
}

/* Static evaluation from the point of view of the side to move */
static int16_t ai_eval() {
#ifdef AI_CHECK_EVAL
  { int16_t keep = ai_score; ai_eval_full(); if (keep != ai_score) { extern void ai_eval_mismatch(void); ai_eval_mismatch(); } ai_score = keep; }
#endif
  return ai_work.side == WHITE ? ai_score : -ai_score;
}

/* Move ordering key: captures first, most valuable victim by least valuable attacker; promotions high */
static uint8_t ai_order_key(const Move *m) {
  uint8_t victim = ai_work.board[m->to] & 7, attacker = ai_work.board[m->from] & 7, key = 0;
  if (victim == EMPTY && attacker == PAWN && ((m->from ^ m->to) & 7)) victim = PAWN; /* en passant */
  if (victim) key = victim * 8 + (7 - attacker);
  if (m->promo) key += 40;
  return key;
}

/* Moves the best remaining move (by ai_key) into slot k */
static void ai_pick(Move *list, uint8_t *key, uint8_t n, uint8_t k) {
  uint8_t i, bi = k, bk = key[k], tk;
  Move tm;
  for (i = k + 1; i < n; i++)
    if (key[i] > bk) { bk = key[i]; bi = i; }
  if (bi != k) {
    tm = list[k]; list[k] = list[bi]; list[bi] = tm;
    tk = key[k]; key[k] = key[bi]; key[bi] = tk;
  }
}

/* True when moving the piece on 'from' could expose a king on 'ksq' (they share a rank, file or diagonal) */
static bool ai_aligned(uint8_t ksq, uint8_t from) {
  int8_t dr = (int8_t)(from >> 3) - (int8_t)(ksq >> 3);
  int8_t dc = (int8_t)(from & 7) - (int8_t)(ksq & 7);
  return dr == 0 || dc == 0 || dr == dc || dr == -dc;
}

/* lastto: destination of the move just played; deep capture-only plies only consider recaptures there */
static int16_t ai_search(int8_t depth, int16_t alpha, int16_t beta, uint8_t ply, uint8_t lastto) {
  Move *list = ai_plist[ply];
  uint8_t *key = ai_pkey[ply];
  uint8_t n, k, side = ai_work.side, legal_count = 0, saved_k = ai_ksq[side];
  int16_t best = -AI_INF, score, stand = 0;
  bool quiet = depth <= 0, incheck = false;
  Undo u;

#ifdef AI_STATS
  ai_nodes++;
#endif
  if (++ai_used > ai_budget) { ai_abort = true; return 0; }

  if (quiet) {
    score = stand = ai_eval();
    if (ply >= AI_MAXPLY - 1 || score >= beta || score + 1100 < alpha) return score; /* nothing to gain, even a queen */
    if (score > alpha) alpha = score;
    best = score;
    n = chess_captures(&ai_work, list);
    /* Quiescence skips legality entirely. A capturable king means the previous move was illegal. */
    for (k = 0; k < n; k++)
      if ((ai_work.board[list[k].to] & 7) == KING) return AI_MATE;
  } else {
    n = chess_pseudo(&ai_work, list);
    /* One attack scan per node. Afterwards a move needs its own legality scan only when it could
     * expose the king: we are in check, the king moves, it is en passant, or the piece is lined up with the king. */
    incheck = chess_attacked(&ai_work, saved_k, side ^ 1);
#ifdef AI_STATS
    ai_scans++;
#endif
  }

  for (k = 0; k < n; k++) key[k] = ai_order_key(&list[k]);
  for (k = 0; k < n; k++) {
    Move m;
    uint8_t pc;
    bool check_it;
    int16_t delta;

    ai_pick(list, key, n, k);
    m = list[k];
    /* delta pruning: even winning this victim plus a margin cannot lift us to alpha, and the
     * moves are sorted by victim, so neither can any later one (promotions sort first) */
    if (depth < 0 && m.to != lastto && !m.promo) continue; /* second capture ply onward: recaptures only */
    if (quiet && !m.promo && stand + ai_val[ai_work.board[m.to] & 7] + 200 < alpha) break;
    pc = ai_work.board[m.from] & 7;
    check_it = !quiet && (incheck || pc == KING || (pc == PAWN && m.to == ai_work.ep) || ai_aligned(saved_k, m.from));
    delta = ai_delta(&m);

    chess_make(&ai_work, &m, &u);
    if (pc == KING) ai_ksq[side] = m.to;
    if (check_it) {
#ifdef AI_STATS
      ai_scans++;
#endif
      if (chess_attacked(&ai_work, ai_ksq[side], side ^ 1)) {
        chess_unmake(&ai_work, &m, &u);
        ai_ksq[side] = saved_k;
        continue;
      }
    }
    legal_count++;
    ai_score += delta;
    score = -ai_search(depth - 1, -beta, -alpha, ply + 1, m.to);
    ai_score -= delta;
    chess_unmake(&ai_work, &m, &u);
    ai_ksq[side] = saved_k;
    if (ai_abort) return 0;

    if (score > best) {
      best = score;
      if (score > alpha) {
        alpha = score;
        if (alpha >= beta) break;
      }
    }
  }

  if (!quiet && legal_count == 0) return incheck ? -AI_MATE + ply : 0;
  return best;
}

static uint8_t ai_find_king(uint8_t side) {
  uint8_t i, k = KING | (side ? BLACK_BIT : 0);
  for (i = 0; i < 64; i++) if (ai_work.board[i] == k) return i;
  return 0;
}

/* Begin thinking about position p. depth 1-3. */
void ai_start(const Pos *p, uint8_t depth) {
  uint8_t i, j;
  Move tm;
  uint8_t tk;

  ai_work = *p;
  ai_target = depth > AI_MAXDEPTH ? AI_MAXDEPTH : (depth < 1 ? 1 : depth);
  ai_ksq[0] = ai_find_king(WHITE);
  ai_ksq[1] = ai_find_king(BLACK);
  ai_eval_full();
  ai_budget = 65535u;
  ai_used = 0;
  ai_abort = false;
  ai_root_n = chess_legal(&ai_work, ai_root);
  ai_root_i = 0;
  ai_best_score = -AI_INF;
  ai_ties = 0;
  ai_iter = 1;
  ai_iter_done = 0;
#ifdef AI_STATS
  ai_nodes = 0; ai_scans = 0;
#endif

  /* First order: static gain of each move, captures first on ties. The first iteration is cheap
   * (depth 1), and later iterations are ordered by the scores of the one before. */
  for (i = 0; i < ai_root_n; i++) {
    int16_t d = ai_delta(&ai_root[i]);
    ai_rscore[i] = ai_work.side == WHITE ? d : -d;
    ai_key[i] = ai_order_key(&ai_root[i]);
  }
  for (i = 1; i < ai_root_n; i++) {
    for (j = i; j > 0 && (ai_rscore[j] > ai_rscore[j - 1]
                          || (ai_rscore[j] == ai_rscore[j - 1] && ai_key[j] > ai_key[j - 1])); j--) {
      tm = ai_root[j]; ai_root[j] = ai_root[j - 1]; ai_root[j - 1] = tm;
      tk = ai_key[j]; ai_key[j] = ai_key[j - 1]; ai_key[j - 1] = tk;
      { int16_t ts = ai_rscore[j]; ai_rscore[j] = ai_rscore[j - 1]; ai_rscore[j - 1] = ts; }
    }
  }
  if (ai_root_n) { ai_best = ai_root[0]; ai_prev_best = ai_root[0]; }
}

/* Sorts the root moves by their scores from the iteration just finished, previous best first. */
static void ai_reorder() {
  uint8_t i, j;
  Move tm;
  int16_t ts;

  for (i = 0; i < ai_root_n; i++)
    if (ai_root[i].from == ai_best.from && ai_root[i].to == ai_best.to && ai_root[i].promo == ai_best.promo)
      ai_rscore[i] = AI_INF + 1;
  for (i = 1; i < ai_root_n; i++) {
    for (j = i; j > 0 && ai_rscore[j] > ai_rscore[j - 1]; j--) {
      tm = ai_root[j]; ai_root[j] = ai_root[j - 1]; ai_root[j - 1] = tm;
      ts = ai_rscore[j]; ai_rscore[j] = ai_rscore[j - 1]; ai_rscore[j - 1] = ts;
    }
  }
}

/* Searches one root move. Returns 1 when the search is complete (ai_best is then valid). */
uint8_t ai_step() {
  Move m;
  Undo u;
  int16_t score, delta;
  uint8_t side = ai_work.side, saved_k = ai_ksq[side];

  if (ai_root_n == 0) return 1;

  m = ai_root[ai_root_i];
  delta = ai_delta(&m);
  chess_make(&ai_work, &m, &u);
  if ((u.moved & 7) == KING) ai_ksq[side] = m.to;
  ai_score += delta;
  /* window (best-1, +inf): anything equal to the best so far scores exactly, so ties can be varied */
  score = -ai_search(ai_iter - 1, -AI_INF, -(ai_best_score - 1), 1, m.to);
  ai_score -= delta;
  chess_unmake(&ai_work, &m, &u);
  ai_ksq[side] = saved_k;

  if (ai_abort) {
    /* Out of budget part way through the final iteration. Keep what it found if at least one move
     * finished (the first one searched is the previous iteration's best, so the best so far is no
     * worse); otherwise fall back to the previous iteration's answer. */
    if (ai_iter_done == 0) ai_best = ai_prev_best;
    return 1;
  }

  ai_rscore[ai_root_i] = score;
  ai_root_i++;
  ai_iter_done++;
  if (score > ai_best_score) {
    ai_best_score = score;
    ai_best = m;
    ai_ties = 1;
  } else if (score == ai_best_score) {
    if (rand() % ++ai_ties == 0) ai_best = m;
  }

  if (ai_root_i >= ai_root_n) {            /* iteration finished */
    if (ai_iter >= ai_target) return 1;
    ai_prev_best = ai_best;
    ai_reorder();
    ai_iter++;
    ai_root_i = 0;
    ai_iter_done = 0;
    ai_best_score = -AI_INF;
    ai_ties = 0;
    ai_used = 0;
    ai_budget = ai_budgets[ai_target][ai_iter];
  }
  return 0;
}
