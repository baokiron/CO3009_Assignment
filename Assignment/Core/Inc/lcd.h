
#ifndef INC_LCD_H_
#define INC_LCD_H_

#include <stdint.h>

void lcd_init(void);
void lcd_clear(void);
void lcd_set_cursor(uint8_t row, uint8_t col);
void lcd_print(const char *str);
void lcd_print_int(int32_t value);
void lcd_env_task(void);
uint8_t lcd_consume_reinit(void);  /* 1 neu LCD vua init lai -> FSM can ve lai man hinh */   

#endif 