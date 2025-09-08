#include <avr/io.h>
#include <util/delay.h>
#include <stdio.h>  
#include <avr/interrupt.h>

#define LCD_DDR   DDRC
#define LCD_PORT  PORTC
#define RS 0
#define RW 1
#define E  2

#define LED_DDR   DDRA
#define LED_PORT  PORTA

#define BUZZER_DDR   DDRB
#define BUZZER_PORT  PORTB
#define BUZZER_PIN   PB4

#define SW3_PIN PINE
#define SW3_BIT PE0
#define SW4_PIN PINE
#define SW4_BIT PE1
#define SW5_PIN PINE
#define SW5_BIT PE2
#define SW6_PIN PINE
#define SW6_BIT PE3

#define PHOTO1_PIN   PIND
#define PHOTO1_BIT   PD1
#define PHOTO2_PIN   PIND
#define PHOTO2_BIT   PD2
#define PHOTO3_PIN   PIND
#define PHOTO3_BIT   PD3

#define MAX_MESSAGES 3
#define MAX_LENGTH   16

#define TOLL_LED_DDR   DDRA
#define TOLL_LED_PORT  PORTA
#define TOLL_LED_PIN   PA0







char messages[MAX_MESSAGES][MAX_LENGTH + 1];
uint8_t current_index = 0;

uint8_t is_photo_blocked(uint8_t n) {
    switch (n) {
        case 1: return !(PHOTO1_PIN & (1 << PHOTO1_BIT)); // LOW면 감지
        case 2: return !(PHOTO2_PIN & (1 << PHOTO2_BIT));
        case 3: return !(PHOTO3_PIN & (1 << PHOTO3_BIT));
        default: return 0;
    }
}

// ----------- LCD 함수 -----------
void lcd_enable_pulse(void) {
    LCD_PORT |= (1 << E);
    _delay_us(1);
    LCD_PORT &= ~(1 << E);
    _delay_us(100);
}

void lcd_send_nibble(unsigned char nibble) {
    LCD_PORT &= 0x0F;
    LCD_PORT |= (nibble & 0xF0);
    lcd_enable_pulse();
}

void lcd_send_byte(unsigned char byte, unsigned char isData) {
    if (isData) LCD_PORT |= (1 << RS);
    else        LCD_PORT &= ~(1 << RS);

    LCD_PORT &= ~(1 << RW);
    lcd_send_nibble(byte & 0xF0);
    lcd_send_nibble((byte << 4) & 0xF0);
    _delay_ms(2);
}

void lcd_command(unsigned char cmd) {
    lcd_send_byte(cmd, 0);
}

void lcd_data(unsigned char data) {
    lcd_send_byte(data, 1);
}

void message_input_mode(void);
void message_view_mode(void);
void speed_mode(void);
void tollgate_mode(void);


void lcd_init(void) {
    LCD_DDR |= 0xF7;
    _delay_ms(50);

    LCD_PORT &= ~(1 << RS);
    LCD_PORT &= ~(1 << RW);

    lcd_send_nibble(0x30); _delay_ms(5);
    lcd_send_nibble(0x30); _delay_us(100);
    lcd_send_nibble(0x30); _delay_us(100);
    lcd_send_nibble(0x20); _delay_us(100);

    lcd_command(0x28);
    lcd_command(0x0C);
    lcd_command(0x06);
    lcd_command(0x01);
    _delay_ms(2);
}

void lcd_gotoxy(unsigned char x, unsigned char y) {
    unsigned char address = (y == 0) ? x : (0x40 + x);
    lcd_command(0x80 | address);
}

void lcd_string(const char *str) {
    while (*str) lcd_data(*str++);
}

// -------- UART 함수 --------
void uart0_init(void) {
    UBRR0H = 0;
    UBRR0L = 103;
    UCSR0B = (1 << RXEN0) | (1 << TXEN0);
    UCSR0C = (1 << UCSZ01) | (1 << UCSZ00);
}

char uart0_receive(void) {
    while (!(UCSR0A & (1 << RXC0)));
    return UDR0;
}

void uart0_transmit(char data) {
    while (!(UCSR0A & (1 << UDRE0)));
    UDR0 = data;
}

void uart0_print(const char* str) {
    while (*str) uart0_transmit(*str++);
}

// -------- 스위치 입력 --------
uint8_t read_sw_pressed(volatile uint8_t *pin, uint8_t bit) {
    static uint8_t prev[8] = {1,1,1,1,1,1,1,1};
    uint8_t curr = *pin & (1 << bit);
    uint8_t index = bit;

    if (!curr && prev[index]) {
        _delay_ms(20);
        prev[index] = 0;
        return 1;
    } else if (curr) {
        prev[index] = 1;
    }
    return 0;
}
// JKIT 내부에 있는 스위치1, 2를 의식한 스위치 변수 명 //
#define read_sw3_pressed() read_sw_pressed(&SW3_PIN, SW3_BIT)
#define read_sw4_pressed() read_sw_pressed(&SW4_PIN, SW4_BIT)
#define read_sw5_pressed() read_sw_pressed(&SW5_PIN, SW5_BIT)
#define read_sw6_pressed() read_sw_pressed(&SW6_PIN, SW6_BIT)

// -------- 시스템 초기화 --------
void system_init(void) {
    LED_DDR = 0xFF; LED_PORT = 0x00;
    BUZZER_DDR |= (1 << BUZZER_PIN); BUZZER_PORT &= ~(1 << BUZZER_PIN);

    DDRE &= ~((1 << SW3_BIT) | (1 << SW4_BIT) | (1 << SW5_BIT) | (1 << SW6_BIT));
    PORTE |= (1 << SW3_BIT) | (1 << SW4_BIT) | (1 << SW5_BIT) | (1 << SW6_BIT);
   
   DDRD &= ~((1 << PHOTO1_BIT) | (1 << PHOTO2_BIT) | (1 << PHOTO3_BIT)); // 입력모드
   PORTD |= (1 << PHOTO1_BIT) | (1 << PHOTO2_BIT) | (1 << PHOTO3_BIT);   // 풀업저항

    lcd_init();
    uart0_init();
}

void display_initial_screen(void) {
    lcd_gotoxy(0, 0); lcd_string("   Expressway   ");
    lcd_gotoxy(0, 1); lcd_string("    Manager     ");
}

void display_menu(uint8_t mode) {
    lcd_command(0x01);
    _delay_ms(2);
    switch (mode) {
        case 1:
            lcd_gotoxy(0, 0); lcd_string("1. Message Input");
            lcd_gotoxy(0, 1); lcd_string("2. Speed        "); break;
        case 2:
            lcd_gotoxy(0, 0); lcd_string("2. Speed        ");
            lcd_gotoxy(0, 1); lcd_string("3. TollGate     "); break;
        case 3:
            lcd_gotoxy(0, 0); lcd_string("3. TollGate     ");
            lcd_gotoxy(0, 1); lcd_string("4. Message Veiw "); break;
        case 4:
            lcd_gotoxy(0, 0); lcd_string("4. Message Veiw ");
            lcd_gotoxy(0, 1); lcd_string("1. Message Input"); break;
    }
}

// -------- Message Input Mode --------
void message_input_mode(void) {
    while (1) {
        // 화면 출력
        lcd_command(0x01);
        _delay_ms(2);
        lcd_gotoxy(1, 0); lcd_string("   < Input >    ");
        lcd_gotoxy(1, 1); lcd_string("  < Message >   ");

        // 대기: SW6 누르면 입력 시작, SW3 누르면 종료
        while (1) {
            if (read_sw3_pressed()) return;
            if (read_sw6_pressed()) break;
        }

        // 입력 시작
        lcd_command(0x01); _delay_ms(2);
        lcd_gotoxy(0, 0);

        char buffer[MAX_LENGTH + 1] = {0};
        uint8_t i = 0;

        while (1) {
            if (read_sw6_pressed()) break;

            if (UCSR0A & (1 << RXC0)) {
                char c = uart0_receive();
                if (c == '\r' || c == '\n') break;

                if (i < MAX_LENGTH) {
                    buffer[i] = c;
                    lcd_gotoxy(i, 0);
                    lcd_data(c);
                    uart0_transmit(c);
                    i++;
                    buffer[i] = '\0';
                }
            }
        }

        // 메시지 저장
        for (uint8_t j = 0; j <= MAX_LENGTH; j++)
            messages[current_index][j] = buffer[j];
        current_index = (current_index + 1) % MAX_MESSAGES;

        // 저장 완료 메시지 출력
        lcd_command(0x01);
        _delay_ms(2);
        lcd_gotoxy(0, 1); lcd_string("Message Saved");
        _delay_ms(1000);
    }
}


// -------- Message View Mode --------
void message_view_mode(void) {
    uint8_t index = 0;
    while (1) {
        if (read_sw3_pressed()) return; // SW3(나가기) 누르면 종료

        // 첫 번째 줄 메시지
        lcd_command(0x01);
        _delay_ms(2);
        lcd_gotoxy(0, 0);
        if (messages[index][0] != '\0')
            lcd_string(messages[index]);
        else
            lcd_string("(empty)");

        // 두 번째 줄 메시지
        lcd_gotoxy(0, 1);
        if (messages[(index + 1) % MAX_MESSAGES][0] != '\0')
            lcd_string(messages[(index + 1) % MAX_MESSAGES]);
        else
            lcd_string("(empty)");

        // 1초 대기, 도중 SW3 누르면 빠져나감
        for (int j = 0; j < 100; j++) {
            _delay_ms(10);
            if (read_sw3_pressed()) return;
        }

        index = (index + 1) % MAX_MESSAGES; // 다음 세트로 이동 (1→2→3→1 순환)
    }
}
        
// -------- Main --------
int main(void) {
    system_init();

    display_initial_screen();
    _delay_ms(3000);

    uint8_t mode = 1;

    while (1) {
        display_menu(mode);

        for (int i = 0; i < 10; i++) {
            _delay_ms(100);
            if (read_sw4_pressed() || (mode == 1 && read_sw6_pressed())) {
                lcd_command(0x01);
                _delay_ms(2);
                lcd_gotoxy(0, 0);

               switch (mode) {
    case 1:
        lcd_string("Message Input"); _delay_ms(1000);
        message_input_mode(); break;
    case 2:
        lcd_string("Speed Mode"); _delay_ms(1000);
        speed_mode(); break;
    case 3:
        lcd_string("TollGate"); _delay_ms(1000);
        tollgate_mode(); break;
    case 4:
        lcd_string("Message View"); _delay_ms(1000);
        message_view_mode(); break;
}

                break;
            }
        }

        mode = (mode % 4) + 1;
    }
}



void speed_mode(void) {
    while (1) {
        // 초기 안내 화면
        lcd_command(0x01); _delay_ms(2);
        lcd_gotoxy(0, 0); lcd_string("   measuring    ");
        lcd_gotoxy(0, 1); lcd_string("   speed mode   ");
        for (int i = 0; i < 100; i++) {
            _delay_ms(10);
            if (read_sw3_pressed()) return;
        }

        // 측정 준비
        lcd_command(0x01); _delay_ms(2);
        lcd_gotoxy(0, 0); lcd_string("measuring speed ");
        lcd_gotoxy(0, 1); lcd_string("Speed : xxx km/h");

        while (!is_photo_blocked(2)) {
            if (read_sw3_pressed()) return;
        }

        // 시간 측정
        uint32_t t = 0;
        while (!is_photo_blocked(3)) {
            _delay_ms(1);
            t++;
            if (read_sw3_pressed()) return;
        }

        float t_sec = t / 1000.0;
        uint16_t speed = 0;
        if (t_sec > 0)
            speed = (uint16_t)(360.0 / t_sec);  // 100m → km/h 환산

        char buf[17];
        BUZZER_PORT &= ~(1 << BUZZER_PIN);  // 기본적으로 부저 OFF

        // 1. 속도 출력 (2초)
        lcd_command(0x01); _delay_ms(2);
        lcd_gotoxy(0, 0); lcd_string("measuring speed ");
        snprintf(buf, 17, "speed : %3d km/h", speed);
        lcd_gotoxy(0, 1); lcd_string(buf);
        _delay_ms(2000);

        if (speed > 300) {
            // 2. 에러 메시지
            lcd_command(0x01); _delay_ms(2);
            lcd_gotoxy(0, 0); lcd_string("Measuring Speed ");
            lcd_gotoxy(0, 1); lcd_string("     ERROR!     ");
            _delay_ms(2000);

            // 3. 다시 속도 출력 + 멈춤
        lcd_command(0x01); _delay_ms(2);
        lcd_gotoxy(0, 0); lcd_string("measuring speed ");
        snprintf(buf, 17, "speed : %3d km/h", speed);
        lcd_gotoxy(0, 1); lcd_string(buf);
        }
        else if (speed > 140) {
            // 2. "so fast!" 메시지 + 부저 ON
            lcd_command(0x01); _delay_ms(2);
lcd_gotoxy(0, 0); lcd_string("measuring speed ");
lcd_gotoxy(0, 1); lcd_string("    so fast!    ");

// 부저 토글 (약 2초간)
for (int i = 0; i < 400; i++) {
    BUZZER_PORT ^= (1 << BUZZER_PIN);  // 토글
    _delay_ms(2);                      // 주기 조절
}
BUZZER_PORT &= ~(1 << BUZZER_PIN);     // OFF

            // 3. 다시 속도 출력 + 멈춤
        lcd_command(0x01); _delay_ms(2);
        lcd_gotoxy(0, 0); lcd_string("measuring speed ");
        snprintf(buf, 17, "speed : %3d km/h", speed);
        lcd_gotoxy(0, 1); lcd_string(buf);
        }
        else {
            // 2. "safe" 메시지 출력
            lcd_command(0x01); _delay_ms(2);
            lcd_gotoxy(0, 0); lcd_string("measuring speed ");
            lcd_gotoxy(0, 1); lcd_string("    --safe--    ");
            _delay_ms(2000);

            // 3. 다시 속도 출력 + 멈춤
        lcd_command(0x01); _delay_ms(2);
        lcd_gotoxy(0, 0); lcd_string("measuring speed ");
        snprintf(buf, 17, "speed : %3d km/h", speed);
        lcd_gotoxy(0, 1); lcd_string(buf);
        }
		// SW5 누르면 다시 측정 가능, SW3 누르면 종료
if (speed <= 300) {
    while (1) {
        if (read_sw5_pressed()) break;      // 다시 측정 허용
        if (read_sw3_pressed()) return;
        _delay_ms(100);
    }
} else {
    while (1) {
        if (read_sw3_pressed()) return;     // SW5 무시, 종료만 허용
        _delay_ms(100);
    }
}


        
    }
}

void tollgate_mode(void) {
    lcd_command(0x01);
    _delay_ms(2);
    lcd_gotoxy(0, 0); lcd_string("    Tollgate     ");
    lcd_gotoxy(0, 1); lcd_string("    Manage Mode  ");
    LED_PORT = 0xFF; // LED 점등
    _delay_ms(2000);

    lcd_command(0x01);
    _delay_ms(2);
    lcd_gotoxy(0, 0); lcd_string("Tollgate Manage ");

    // 대기: INT1(PD1)가 LOW로 떨어질 때까지
    while (!(is_photo_blocked(1))) {
        if (read_sw3_pressed()) {
            LED_PORT = 0x00;
            return;
        }
    }

    uint32_t t = 0;
    // 머무는 시간 측정: LOW 유지 시간
    while (is_photo_blocked(1)) {
        _delay_ms(10);
        t += 10;
        if (read_sw3_pressed()) {
            LED_PORT = 0x00;
            return;
        }
    }

    // 분류 및 요금 판단
    const char *size;
    uint16_t fee;
    if (t < 3000) {
        size = "Small"; fee = 1100;
    } else if (t < 5000) {
        size = "Medium"; fee = 1500;
    } else {
        size = "Large"; fee = 1800;
    }

    // 결과 표시
    char line1[17], line2[17];
    snprintf(line1, 17, "Tollgate Manage ");
    snprintf(line2, 17, "%s - %d ",size, fee);
    lcd_command(0x01); _delay_ms(2);
    lcd_gotoxy(0, 0); lcd_string(line1);
    lcd_gotoxy(0, 1); lcd_string(line2);

    // LED 점멸
    for (int i = 0; i < 5; i++) {
        LED_PORT = 0x00;
        _delay_ms(200);
        LED_PORT = 0xFF;
        _delay_ms(200);
    }
    LED_PORT = 0x00;

    // 두 번째 줄 clear
    lcd_gotoxy(0, 1);
    lcd_string("                "); // 공백으로 덮음

    // SW3 누를 때까지 대기
    while (!read_sw3_pressed()) {
        _delay_ms(10);
    }

}
