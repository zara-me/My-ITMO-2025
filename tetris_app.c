#include "tetris_app.h"
#include "tetris_engine.h"
#include "main.h"
#include "kb.h"
#include "oled.h"
#include "fonts.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"
#include <stdio.h>

static QueueHandle_t key_queue;
static SemaphoreHandle_t i2c_mutex;
static SemaphoreHandle_t game_mutex;
static TaskHandle_t display_task_handle;
static TetrisGame game;
static const uint8_t rows[4] = {ROW1,ROW2,ROW3,ROW4};
static const char keymap[4][3] = {
    {'1','2','3'}, {'4','5','6'}, {'7','8','9'}, {'C','0','S'}
};

/* Important: the original Check_Row() uses synchronous I2C HAL calls.
   One mutex serializes those calls with OLED updates. */
static char read_key_once(void) {
    char detected=0;
    if (xSemaphoreTake(i2c_mutex,pdMS_TO_TICKS(100))!=pdTRUE) return 0;
    for (int i=0;i<4;++i) {
        uint8_t k=Check_Row(rows[i]);
        int col=(k==0x04)?0:(k==0x02)?1:(k==0x01)?2:-1;
        if (col>=0) { detected=keymap[i][col]; break; }
    }
    xSemaphoreGive(i2c_mutex);
    return detected;
}

static void keyboard_task(void *unused) {
    (void)unused;
    char candidate=0,stable=0;
    uint8_t count=0;
    for (;;) {
        char k=read_key_once();
        if (k!=candidate) { candidate=k; count=0; }
        else if (count<3) ++count;
        if (count>=2 && candidate!=stable) {
            stable=candidate;
            if (stable) (void)xQueueSend(key_queue,&stable,0);
        }
        vTaskDelay(pdMS_TO_TICKS(15));
    }
}

static uint32_t now_ms(void) {
    return (uint32_t)xTaskGetTickCount()*portTICK_PERIOD_MS;
}

static void game_task(void *unused) {
    (void)unused;
    TickType_t last=xTaskGetTickCount();
    for (;;) {
        char key;
        int change=0;
        if (xSemaphoreTake(game_mutex,pdMS_TO_TICKS(50))==pdTRUE) {
            while (xQueueReceive(key_queue,&key,0)==pdTRUE) {
                Tetris_Command(&game,key,now_ms());
                change=1;
            }
            TetrisGame before=game; /* Small snapshot to detect gravity movement. */
            Tetris_Tick(&game,now_ms());
            if (before.y!=game.y || before.piece!=game.piece ||
                before.lines!=game.lines || before.game_over!=game.game_over) change=1;
            xSemaphoreGive(game_mutex);
        }
        if (change && display_task_handle) xTaskNotifyGive(display_task_handle);
        vTaskDelayUntil(&last,pdMS_TO_TICKS(25));
    }
}

static void pixel_block(int x, int y) {
    for (int yy=y; yy<y+3; ++yy)
        for (int xx=x; xx<x+3; ++xx)
            oled_DrawPixel((uint8_t)xx,(uint8_t)yy,White);
}

static void display_frame(const TetrisGame *g) {
    char msg[18];
    oled_Fill(Black);
    /* 10x20 board: 3x3 pixels per cell, with a one-pixel border.
       Text rows on the right are 0,10,22,32,43,53 to avoid overlap. */
    oled_DrawSquare(1,32,1,62,White);
    for (int y=0;y<TETRIS_H;++y)
        for (int x=0;x<TETRIS_W;++x)
            if (Tetris_Cell(g,x,y)) pixel_block(2+3*x,2+3*y);

    oled_SetCursor(40,2);
    oled_WriteString("SCORE",Font_7x10,White);
    (void)snprintf(msg,sizeof(msg),"%05lu",(unsigned long)(g->score%100000u));
    oled_SetCursor(40,13); oled_WriteString(msg,Font_7x10,White);
    oled_SetCursor(40,25); oled_WriteString("LINES",Font_7x10,White);
    (void)snprintf(msg,sizeof(msg),"%04u",(unsigned)g->lines);
    oled_SetCursor(40,36); oled_WriteString(msg,Font_7x10,White);
    (void)snprintf(msg,sizeof(msg),"LV:%u",(unsigned)g->level);
    oled_SetCursor(40,43); oled_WriteString(msg,Font_7x10,White);
    oled_SetCursor(40,53);
    if (g->game_over) oled_WriteString("OVER",Font_7x10,White);
    else if (!g->started) oled_WriteString("S START",Font_7x10,White);
    else if (g->paused) oled_WriteString("PAUSE",Font_7x10,White);
    else oled_WriteString("PLAY",Font_7x10,White);

    oled_SetCursor(90,3); oled_WriteString("NEXT",Font_7x10,White);
    for (int row=0;row<4;++row)
        for (int col=0;col<4;++col)
            if (Tetris_PieceCell(g->next_piece,0,col,row))
                pixel_block(95+col*3,23+row*3);
    oled_UpdateScreen();
}

static void display_task(void *unused) {
    (void)unused;
    TetrisGame snapshot;
    for (;;) {
        (void)ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(350));
        if (xSemaphoreTake(game_mutex,pdMS_TO_TICKS(100))!=pdTRUE) continue;
        snapshot=game;
        xSemaphoreGive(game_mutex);
        if (xSemaphoreTake(i2c_mutex,pdMS_TO_TICKS(250))!=pdTRUE) continue;
        display_frame(&snapshot);
        xSemaphoreGive(i2c_mutex);
    }
}

void Tetris_RTOS_Init(void) {
    Tetris_Init(&game,0x20261101u);
    key_queue=xQueueCreate(16,sizeof(char));
    game_mutex=xSemaphoreCreateMutex();
    i2c_mutex=xSemaphoreCreateMutex();
    if (!key_queue || !game_mutex || !i2c_mutex) Error_Handler();
    if (xTaskCreate(keyboard_task,"Keyboard",384,NULL,tskIDLE_PRIORITY+3,NULL)!=pdPASS) Error_Handler();
    if (xTaskCreate(game_task,"Tetris",512,NULL,tskIDLE_PRIORITY+2,NULL)!=pdPASS) Error_Handler();
    if (xTaskCreate(display_task,"Display",512,NULL,tskIDLE_PRIORITY+1,&display_task_handle)!=pdPASS) Error_Handler();
}
