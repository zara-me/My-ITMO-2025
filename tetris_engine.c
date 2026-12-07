#include "tetris_engine.h"
#include <string.h>

/* Base cells in a 4x4 matrix; each pair is (x,y). */
static const uint8_t shapes[7][4][2] = {
    {{0,1},{1,1},{2,1},{3,1}}, /* I */
    {{1,0},{2,0},{1,1},{2,1}}, /* O */
    {{1,0},{0,1},{1,1},{2,1}}, /* T */
    {{1,0},{2,0},{0,1},{1,1}}, /* S */
    {{0,0},{1,0},{1,1},{2,1}}, /* Z */
    {{0,0},{0,1},{1,1},{2,1}}, /* J */
    {{2,0},{0,1},{1,1},{2,1}}  /* L */
};

static uint32_t rand_next(TetrisGame *g) {
    uint32_t r = g->rng;
    if (r == 0) r = 0xBADC0DEu;
    r ^= r << 13;
    r ^= r >> 17;
    r ^= r << 5;
    g->rng = r;
    return r;
}

static void cell_coords(uint8_t piece, uint8_t rotation, int k, int *x, int *y) {
    int px = shapes[piece][k][0];
    int py = shapes[piece][k][1];
    if (piece != 1) {
        for (unsigned i=0; i<(rotation & 3u); ++i) {
            int temp = px;
            px = 3 - py;
            py = temp;
        }
    }
    *x = px;
    *y = py;
}

uint8_t Tetris_PieceCell(uint8_t piece, uint8_t rotation, int col, int row) {
    if (piece > 6) return 0;
    for (int k=0; k<4; ++k) {
        int x,y;
        cell_coords(piece,rotation,k,&x,&y);
        if (x == col && y == row) return 1;
    }
    return 0;
}

static int can_place(const TetrisGame *g, int nx, int ny, uint8_t rot) {
    for (int k=0; k<4; ++k) {
        int x,y;
        cell_coords(g->piece,rot,k,&x,&y);
        x += nx; y += ny;
        if (x < 0 || x >= TETRIS_W || y >= TETRIS_H) return 0;
        if (y >= 0 && g->board[y][x]) return 0;
    }
    return 1;
}

static void spawn(TetrisGame *g) {
    g->piece = g->next_piece;
    g->next_piece = (uint8_t)(rand_next(g) % 7u);
    g->rotation = 0;
    g->x = 3;
    g->y = 0;
    if (!can_place(g,g->x,g->y,g->rotation)) {
        g->game_over = 1;
        g->started = 0;
    }
}

void Tetris_Init(TetrisGame *g, uint32_t seed) {
    memset(g, 0, sizeof(*g));
    g->rng = seed ? seed : 0xBADC0DEu;
    g->level = 1;
    g->next_piece = (uint8_t)(rand_next(g) % 7u);
    spawn(g);
    g->started = 0; /* Start with S; do not fall before start. */
}

uint32_t Tetris_GravityMs(const TetrisGame *g) {
    uint32_t reduction = ((uint32_t)(g->level-1u)) * 65u;
    if (reduction >= 600u) return 120u;
    return 720u - reduction;
}

static void clear_lines(TetrisGame *g) {
    uint8_t removed = 0;
    for (int y=TETRIS_H-1; y>=0; --y) {
        int full=1;
        for (int x=0; x<TETRIS_W; ++x) {
            if (!g->board[y][x]) { full=0; break; }
        }
        if (full) {
            for (int k=y; k>0; --k)
                memcpy(g->board[k],g->board[k-1],TETRIS_W);
            memset(g->board[0],0,TETRIS_W);
            ++removed;
            ++y; /* Recheck shifted row. */
        }
    }
    if (removed) {
        static const uint16_t points[5]={0,100,300,500,800};
        g->score += (uint32_t)points[removed] * g->level;
        g->lines = (uint16_t)(g->lines+removed);
        g->level = (uint8_t)(1u+g->lines/10u);
        if (g->level > 10) g->level = 10;
    }
}

static void lock_piece(TetrisGame *g) {
    for (int k=0; k<4; ++k) {
        int x,y;
        cell_coords(g->piece,g->rotation,k,&x,&y);
        x += g->x; y += g->y;
        if (y < 0) { g->game_over=1; g->started=0; return; }
        if (y < TETRIS_H && x>=0 && x<TETRIS_W) g->board[y][x] = (uint8_t)(g->piece+1);
    }
    clear_lines(g);
    spawn(g);
}

static int step_down(TetrisGame *g) {
    if (can_place(g,g->x,g->y+1,g->rotation)) {
        ++g->y;
        return 1;
    }
    lock_piece(g);
    return 0;
}

void Tetris_Tick(TetrisGame *g, uint32_t now_ms) {
    if (!g->started || g->paused || g->game_over) return;
    /* Catch up gradually and without blocking other RTOS tasks. */
    uint8_t steps=0;
    uint32_t period=Tetris_GravityMs(g);
    while ((uint32_t)(now_ms-g->last_fall_ms) >= period && steps < 4) {
        g->last_fall_ms += period;
        step_down(g);
        ++steps;
        if (g->game_over) break;
    }
    /* If very delayed, discard the excess backlog rather than freezing. */
    if ((uint32_t)(now_ms-g->last_fall_ms) > period*4u) g->last_fall_ms=now_ms;
}

void Tetris_Command(TetrisGame *g, char key, uint32_t now_ms) {
    if (key=='C') { Tetris_Init(g,now_ms^g->rng); return; }
    if (key=='S') {
        if (g->game_over) { Tetris_Init(g,now_ms^g->rng); g->started=1; }
        else if (!g->started) { g->started=1; g->paused=0; }
        else g->paused=(uint8_t)!g->paused;
        g->last_fall_ms=now_ms;
        return;
    }
    if (!g->started || g->paused || g->game_over) return;
    if (key=='4') { if (can_place(g,g->x-1,g->y,g->rotation)) --g->x; }
    else if (key=='6') { if (can_place(g,g->x+1,g->y,g->rotation)) ++g->x; }
    else if (key=='5') { if (step_down(g)) ++g->score; g->last_fall_ms=now_ms; }
    else if (key=='2') {
        int count=0;
        while (step_down(g) && count<TETRIS_H) ++count;
        g->score += (uint32_t)count*2u;
        g->last_fall_ms=now_ms;
    }
    else if (key=='8' || key=='0') {
        uint8_t next=(uint8_t)((g->rotation+(key=='8'?1u:3u))&3u);
        if (g->piece == 1) return;
        static const int8_t kicks[]={0,-1,1,-2,2};
        for (unsigned k=0;k<sizeof(kicks)/sizeof(kicks[0]);++k) {
            if (can_place(g,g->x+kicks[k],g->y,next)) {
                g->x += kicks[k]; g->rotation=next; break;
            }
        }
    }
}

uint8_t Tetris_Cell(const TetrisGame *g, int col, int row) {
    if (col<0 || col>=TETRIS_W || row<0 || row>=TETRIS_H) return 0;
    if (!g->game_over && g->started) {
        for (int k=0;k<4;++k) {
            int x,y;
            cell_coords(g->piece,g->rotation,k,&x,&y);
            if (x+g->x == col && y+g->y == row) return (uint8_t)(g->piece+1);
        }
    }
    return g->board[row][col];
}
