

#include "lcd.h"
#include "global.h"
#include "main.h"
#include "dht20.h"
#include <stdio.h>
#include <stdlib.h>

extern I2C_HandleTypeDef hi2c1;


static uint16_t lcd_addr = (0x21 << 1);   /* duoc ghi de boi lcd_probe() */
#define LCD_I2C_ADDR     lcd_addr
#define LCD_TIMEOUT_MS   5

#define LCD_PIN_RS       0x01
#define LCD_PIN_EN       0x04
#define LCD_PIN_BL       0x08

static uint8_t lcd_present = 0;
static uint8_t lcd_reinit   = 0;
static void lcd_wait_ms(uint32_t ms)
{
    uint32_t t0 = HAL_GetTick();
    while ((HAL_GetTick() - t0) <= ms) { }
}

static uint8_t lcd_send_nibble(uint8_t nib)         
{
    uint8_t buf[2] = { (uint8_t)(nib | LCD_PIN_BL | LCD_PIN_EN),
                       (uint8_t)(nib | LCD_PIN_BL) };
    if (HAL_I2C_Master_Transmit(&hi2c1, LCD_I2C_ADDR, buf, 2, LCD_TIMEOUT_MS) != HAL_OK) {
        lcd_present = 0;
        return 0;
    }
    return 1;
}

static uint8_t lcd_send_byte(uint8_t value, uint8_t rs)
{
    uint8_t hi = (uint8_t)(value & 0xF0);
    uint8_t lo = (uint8_t)((value << 4) & 0xF0);
    uint8_t fl = (uint8_t)(LCD_PIN_BL | (rs ? LCD_PIN_RS : 0));
    uint8_t buf[4] = { (uint8_t)(hi | fl | LCD_PIN_EN), (uint8_t)(hi | fl),
                       (uint8_t)(lo | fl | LCD_PIN_EN), (uint8_t)(lo | fl) };

    if (!lcd_present) return 0;
    if (HAL_I2C_Master_Transmit(&hi2c1, LCD_I2C_ADDR, buf, 4, LCD_TIMEOUT_MS) != HAL_OK) {
        lcd_present = 0;                
        return 0;
    }
    return 1;
}

static uint8_t lcd_probe(void)
{
    /* PCF8574: 0x20..0x27, PCF8574A: 0x38..0x3F (bo 0x38 vi la DHT20) */
    static const uint8_t cand[] = { 0x21, 0x27, 0x20, 0x22, 0x23, 0x24, 0x25, 0x26,
                                    0x3F, 0x3E, 0x3D, 0x3C, 0x3B, 0x3A, 0x39 };
    for (uint8_t i = 0; i < sizeof cand; i++) {
        uint16_t a = (uint16_t)(cand[i] << 1);
        if (HAL_I2C_IsDeviceReady(&hi2c1, a, 2, LCD_TIMEOUT_MS) == HAL_OK) {
            lcd_addr = a;
            return 1;
        }
    }
    return 0;
}

void lcd_init(void)
{
    lcd_wait_ms(50);                                     
    lcd_present = lcd_probe();
    if (!lcd_present) return;

    lcd_send_nibble(0x30); lcd_wait_ms(5);               
    lcd_send_nibble(0x30); lcd_wait_ms(1);
    lcd_send_nibble(0x30); lcd_wait_ms(1);
    lcd_send_nibble(0x20); lcd_wait_ms(1);
    lcd_send_byte(0x28, 0);                              
    lcd_send_byte(0x0C, 0);                              
    lcd_send_byte(0x06, 0);                              
    lcd_send_byte(0x01, 0); lcd_wait_ms(2);              
}

uint8_t lcd_consume_reinit(void)
{
    uint8_t r = lcd_reinit;
    lcd_reinit = 0;
    return r;
}

void lcd_clear(void)
{
    if (lcd_send_byte(0x01, 0)) {
        lcd_wait_ms(2);                  /* lenh clear can ~1.5 ms; chi goi o cac state INIT */
    }
}

void lcd_set_cursor(uint8_t row, uint8_t col)
{
    static const uint8_t base[4] = { 0x00, 0x40, 0x14, 0x54 };   /* LCD 20x4 */
    if (row > 3)  row = 3;
    if (col > 19) col = 19;
    lcd_send_byte((uint8_t)(0x80 | (base[row] + col)), 0);
}

void lcd_print(const char *str)
{
    while (*str && lcd_present) {
        lcd_send_byte((uint8_t)*str++, 1);
    }
}

void lcd_print_int(int32_t value)
{
    char buf[12];
    uint8_t n = 0;
    uint32_t u = (value < 0) ? (uint32_t)(-(value + 1)) + 1u : (uint32_t)value;

    do { buf[n++] = (char)('0' + (u % 10u)); u /= 10u; } while (u);
    if (value < 0) lcd_send_byte('-', 1);
    while (n) lcd_send_byte((uint8_t)buf[--n], 1);
}


void lcd_env_task(void)
{
    static SystemMode last_mode = MODE_TUNING;           
    static int32_t    last_t10  = -9999;
    static int32_t    last_h    = -1;
    char    line[17];
    int     n;
    int32_t t10, h;

    if (!lcd_present) {
        if (lcd_probe()) {
            lcd_init();
            lcd_reinit = 1;                              /* FSM ve lai hang 0 */
            last_t10 = -9999;                            
        }
        return;
    }
    if (mode == MODE_TUNING) { last_mode = mode; return; }

    if (!dht20_valid) {
        if (mode == last_mode && last_t10 == -8888) return;
        last_mode = mode; last_t10 = -8888;
        lcd_set_cursor(1, 0);
        lcd_print("T:--.-C H:--%   ");
        return;
    }

    t10 = (int32_t)(dht20_temperature * 10.0f + (dht20_temperature >= 0 ? 0.5f : -0.5f));
    h   = (int32_t)(dht20_humidity + 0.5f);
    if (mode == last_mode && t10 == last_t10 && h == last_h) return;
    last_mode = mode; last_t10 = t10; last_h = h;

    n = snprintf(line, sizeof line, "T:%ld.%ldC H:%ld%%",
                 (long)(t10 / 10), (long)abs((int)(t10 % 10)), (long)h);
    if (n < 0)  n = 0;
    if (n > 16) n = 16;
    while (n < 16) line[n++] = ' ';                     
    line[16] = '\0';

    lcd_set_cursor(1, 0);
    lcd_print(line);
}
