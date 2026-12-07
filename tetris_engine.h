#ifndef TETRIS_ENGINE_H
#define TETRIS_ENGINE_H

#include <stdint.h>

#define TETRIS_W 10
#define TETRIS_H 20

/* Pure game logic: no HAL and no FreeRTOS dependency. */
typedef struct {
    uint8_t board[TETRIS_H][TETRIS_W];
    uint8_t piece;      /* 0=I 1=O 2=T 3=S 4=Z 5=J 6=L */
    uint8_t next_piece;
    uint8_t rotation;
    int8_t x;
    int8_t y;
    uint32_t score;
    uint16_t lines;
    uint8_t level;
    uint8_t started;
    uint8_t paused;
    uint8_t game_over;
    uint32_t last_fall_ms;
    uint32_t rng;
} TetrisGame;

void Tetris_Init(TetrisGame *g, uint32_t seed);
void Tetris_Command(TetrisGame *g, char key, uint32_t now_ms);
void Tetris_Tick(TetrisGame *g, uint32_t now_ms);
uint8_t Tetris_Cell(const TetrisGame *g, int col, int row);
uint8_t Tetris_PieceCell(uint8_t piece, uint8_t rotation, int col, int row);
uint32_t Tetris_GravityMs(const TetrisGame *g);

#endif
