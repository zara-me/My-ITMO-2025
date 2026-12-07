#ifndef TETRIS_APP_H
#define TETRIS_APP_H
/* Must be called after initializing HAL / GPIO / I2C1 / OLED,
   before calling vTaskStartScheduler(). */
void Tetris_RTOS_Init(void);
#endif
