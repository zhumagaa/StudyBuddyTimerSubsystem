#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <hd44780.h>
#include <esp_idf_lib_helpers.h>
#include "driver/gpio.h"

// Hardware Definitions
#define BUZZER GPIO_NUM_2
#define BUTTON GPIO_NUM_1      // Used as Pressure Sensor
#define switch_pin GPIO_NUM_47 // Countdown Enable/Pause Switch

// Buzzer Event Types
typedef enum {
    BUZZER_IDLE,
    BUZZER_ERROR,
    BUZZER_FINISHED
} buzzer_event_t;

volatile buzzer_event_t buzzer_event = BUZZER_IDLE;

// 7-Segment Display Pins
#define SEG_A 41 
#define SEG_B 19
#define SEG_C 9
#define SEG_D 5
#define SEG_E 4 
#define SEG_F 40 
#define SEG_G 10 
#define SEG_P 6 

#define DIG1 42
#define DIG2 21
#define DIG3 20
#define DIG4 11

// Global State Variables
volatile int mins = 0;
volatile int secs = 0;
volatile int entered_mins = 0;
volatile int entered_secs = 0;

volatile bool countdown_running = false;
volatile bool time_entered = false;
volatile bool timer_started = false;
volatile bool timer_finished = false;
volatile bool invalid_time_entered = false;
volatile bool showing_invalid = false;

// Keypad Configuration
#define LOOP_DELAY_MS 10
#define DEBOUNCE_TIME 40
#define NROWS 4
#define NCOLS 3
#define ACTIVE 0 // Active Low
#define NOPRESS '\0'
#define MAX_DIGITS 4

int row_pins[] = {GPIO_NUM_7, GPIO_NUM_15, GPIO_NUM_16, GPIO_NUM_17};
int col_pins[] = {GPIO_NUM_18, GPIO_NUM_8, GPIO_NUM_3};

char keypad_array[NROWS][NCOLS] = {
    {'1', '2', '3'},
    {'4', '5', '6'},
    {'7', '8', '9'},
    {'*', '0', '#'}
};

// FSM States
#define WAIT_FOR_PRESS 0
#define DEBOUNCE 1
#define WAIT_FOR_RELEASE 2

char digit_buffer[MAX_DIGITS];
int digit_index = 0;

// 7-Segment Maps
const uint8_t segment_map[10] = {
    0b00111111, 0b00000110, 0b01011011, 0b01001111, 0b01100110,
    0b01101101, 0b01111101, 0b00000111, 0b01111111, 0b01101111
};

// INIT FOR TIMER
void gpio_init_all()
{
    gpio_config_t io_conf = {
        .mode = GPIO_MODE_OUTPUT,
        .pin_bit_mask =
            (1ULL << SEG_A) |
            (1ULL << SEG_B) |
            (1ULL << SEG_C) |
            (1ULL << SEG_D) |
            (1ULL << SEG_E) |
            (1ULL << SEG_F) |
            (1ULL << SEG_G) |
            (1ULL << SEG_P) |
            (1ULL << DIG1) |
            (1ULL << DIG2) |
            (1ULL << DIG3) |
            (1ULL << DIG4)
    };
    gpio_config(&io_conf);
}

// INIT FOR KEYPAD
void init_keypad(void) {
    // Configure row pins as outputs
    for (int i=0; i<NROWS; i++){
        gpio_reset_pin(row_pins[i]);
        gpio_set_direction(row_pins[i], GPIO_MODE_OUTPUT);
        //rows stay inactive at the beginning
        if (ACTIVE == 0)
        { gpio_set_level(row_pins[i], 1); }   // inactive = high
        else
        { gpio_set_level(row_pins[i], 0); }   // inactive = low
    }
    // Configure col pins as outputs w pullup or pulldown
    for (int i=0; i<NCOLS; i++){
        gpio_reset_pin(col_pins[i]);
        gpio_set_direction(col_pins[i], GPIO_MODE_INPUT);
        if (ACTIVE == 0)
        {
            // when active low, use pullup
            gpio_pullup_en(col_pins[i]);
            gpio_pulldown_dis(col_pins[i]);
        }
        else
        {
            // when active high, use pulldown
            gpio_pulldown_en(col_pins[i]);
            gpio_pullup_dis(col_pins[i]);
        }
    }
}

gpio_num_t segment_pins[8] = {SEG_A, SEG_B, SEG_C, SEG_D, SEG_E, SEG_F, SEG_G, SEG_P};
gpio_num_t digit_pins[4] = {DIG1, DIG2, DIG3, DIG4};

/* ---------------- BUZZER TASK ---------------- */
// Handles event beeps and the pressure sensor alarm
void buzzer_task(void *pv) {
    gpio_reset_pin(BUZZER);
    gpio_set_direction(BUZZER, GPIO_MODE_OUTPUT);
    gpio_set_level(BUZZER, 0);

    while (1) {
        bool button_state = gpio_get_level(BUTTON);
        
        // 1. Handle One-Shot Events Highest Priority
        if (buzzer_event == BUZZER_ERROR) {
            gpio_set_level(BUZZER, 1);
            vTaskDelay(pdMS_TO_TICKS(125));
            gpio_set_level(BUZZER, 0);
            buzzer_event = BUZZER_IDLE;
        } 
        else if (buzzer_event == BUZZER_FINISHED) {
            for (int i = 0; i < 2; i++) {
                gpio_set_level(BUZZER, 1);
                vTaskDelay(pdMS_TO_TICKS(125)); // sound
                gpio_set_level(BUZZER, 0);
                vTaskDelay(pdMS_TO_TICKS(125)); // interval
            }
            buzzer_event = BUZZER_IDLE;
        } 
        // 2. Handle Pressure Sensor Alarm during Countdown
        else if (countdown_running) {
            // If BUTTON (Pressure Sensor) is NOT pressed (Active High logic assumed for "enabled")
            // If sensor is active-low, change to !gpio_get_level
            if (!button_state) { 
                // Pressure detected: keep silent
                gpio_set_level(BUZZER, 0); // Silence
                vTaskDelay(pdMS_TO_TICKS(50)); // Fast polling
            } else {
                // Not pressed: keep beeping
                gpio_set_level(BUZZER, 1);
                // vTaskDelay(pdMS_TO_TICKS(50));
                vTaskDelay(pdMS_TO_TICKS(250));
                gpio_set_level(BUZZER, 0);
                vTaskDelay(pdMS_TO_TICKS(250));
            }
        } 
        else {
            gpio_set_level(BUZZER, 0);
            vTaskDelay(pdMS_TO_TICKS(50));
        }
    }
}

/* ---------------- TIMER LOGIC ---------------- */
void set_segments(uint8_t value) {
    for (int i = 0; i < 8; i++) {
        gpio_set_level(segment_pins[i], (value >> i) & 0x01);
    }
}

void disable_all_digits() {
    for (int i = 0; i < 4; i++) gpio_set_level(digit_pins[i], 1);
}

void display_time(int min, int sec) {
    int digits[4] = {min / 10, min % 10, sec / 10, sec % 10};
    for (int i = 0; i < 4; i++) {
        disable_all_digits();
        uint8_t pattern = segment_map[digits[i]];
        if (i == 1) pattern |= 0b10000000; // Decimal point
        set_segments(pattern);
        gpio_set_level(digit_pins[i], 0);
        vTaskDelay(pdMS_TO_TICKS(2));
    }
}

void timer_countdown_task(void *arg) {
    while (1) {
        bool switch_enable = gpio_get_level(switch_pin);

        if (switch_enable && time_entered && !timer_started) {
            mins = entered_mins;
            secs = entered_secs;
            countdown_running = true;
            timer_started = true;
            timer_finished = false;
        }

        if (!switch_enable && timer_started) countdown_running = false;
        if (switch_enable && timer_started) countdown_running = true;

        if (countdown_running && (mins > 0 || secs > 0)) {
            vTaskDelay(pdMS_TO_TICKS(1000));
            if (secs == 0) {
                if (mins > 0) { mins--; secs = 59; }
            } else {
                secs--;
            }
        }

        if (timer_started && mins == 0 && secs == 0) {
            countdown_running = false;
            timer_finished = true;
            buzzer_event = BUZZER_FINISHED;

            // Reset for next round
            timer_started = false;
            time_entered = false;
            entered_mins = 0;
            entered_secs = 0;
            digit_index = 0;
            for(int i=0; i<MAX_DIGITS; i++) digit_buffer[i] = 0;
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

/* ---------------- KEYPAD SCANNING ---------------- */
char scan_keypad() {
    char key = NOPRESS;
    for (int r = 0; r < NROWS; r++) {
        for (int ra = 0; ra < NROWS; ra++) {
            gpio_set_level(row_pins[ra], (ra == r) ? ACTIVE : !ACTIVE);
        }
        for (int c = 0; c < NCOLS; c++) {
            if (gpio_get_level(col_pins[c]) == ACTIVE) {
                key = keypad_array[r][c];
                for (int i = 0; i < NROWS; i++) gpio_set_level(row_pins[i], !ACTIVE);
                return key;
            }
        }
    }
    return key;
}

void keypad_time_input_task(void *arg) {
    int state = WAIT_FOR_PRESS;
    char last_key = NOPRESS;
    int time_counter = 0;
    int invalid_display_timer = 0;

    while (1) {
        char new_key = scan_keypad();
        time_counter += LOOP_DELAY_MS;

        if (showing_invalid) {
            invalid_display_timer += LOOP_DELAY_MS;
            if (invalid_display_timer >= 1000) {
                invalid_time_entered = false;
                showing_invalid = false;
            }
        }

        if (state == WAIT_FOR_PRESS) {
            if (new_key != NOPRESS) {
                last_key = new_key;
                time_counter = 0;
                state = DEBOUNCE;
            }
        } 
        else if (state == DEBOUNCE) {
            if (time_counter >= DEBOUNCE_TIME) {
                state = (new_key == last_key) ? WAIT_FOR_RELEASE : WAIT_FOR_PRESS;
            }
        } 
        else if (state == WAIT_FOR_RELEASE) {
            if (new_key == NOPRESS) {
                if (countdown_running && last_key == '#') {
                    mins = 0; secs = 0; // Trigger finish
                } 
                else if (!timer_started) {
                    if (last_key == '*') {
                        if (digit_index > 0) digit_index--;
                    } 
                    else if (last_key >= '0' && last_key <= '9' && digit_index < MAX_DIGITS) {
                        digit_buffer[digit_index++] = last_key;
                    }

                    // Update values
                    int temp[4] = {0};
                    for (int i = 0; i < digit_index; i++) temp[i] = digit_buffer[i] - '0';
                    entered_mins = temp[0] * 10 + temp[1];
                    entered_secs = temp[2] * 10 + temp[3];

                    if (digit_index == 4) {
                        if (entered_secs > 59) {
                            invalid_time_entered = true;
                            showing_invalid = true;
                            invalid_display_timer = 0;
                            buzzer_event = BUZZER_ERROR;
                            digit_index = 0;
                            entered_mins = 0; entered_secs = 0;
                        } else {
                            time_entered = true;
                        }
                    }
                }
                state = WAIT_FOR_PRESS;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(LOOP_DELAY_MS));
    }
}

/* ---------------- MAIN & DISPLAY ---------------- */
void display_task(void *arg) {
    while (1) {
        if (invalid_time_entered) {
            for (int i = 0; i < 4; i++) {
                disable_all_digits();
                set_segments(0b01000000); // Dash
                gpio_set_level(digit_pins[i], 0);
                vTaskDelay(pdMS_TO_TICKS(2));
            }
        } else {
            display_time(timer_started ? mins : entered_mins, timer_started ? secs : entered_secs);
        }
    }
}

void app_main() {
    // Initializations
    gpio_config_t btn_conf = {
        .pin_bit_mask = (1ULL << BUTTON) | (1ULL << switch_pin),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE
    };
    gpio_config(&btn_conf);

    gpio_init_all();
    init_keypad();
    disable_all_digits();

    xTaskCreate(buzzer_task, "buzzer", 2048, NULL, 10, NULL);
    xTaskCreate(keypad_time_input_task, "keypad", 4096, NULL, 5, NULL);
    xTaskCreate(timer_countdown_task, "timer", 4096, NULL, 5, NULL);
    xTaskCreate(display_task, "display", 4096, NULL, 5, NULL);
}