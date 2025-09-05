/*Your Name & E-mail: Sharon Lee - slee900@ucr.edu
 *Discussion Section: 023
 *Assignment: Custom Lab Project FINAL
 *Exercise Description: ~Labyrinth Run
 *
 *Demo Link: https://youtu.be/a1i2D6cQeqE  
 */ 
// ATTACHED FILES
#include "timerISR.h"
#include "helper.h"
#include "periph.h"
#include "LCD.h" //modded
#include "IRAVR.h"
#include <avr/eeprom.h>
#include <stdio.h>

// INITIALIZERS
#define NUM_TASKS 4
#define POWER_CODE 0x00FFA25D
#define PAUSE_CODE 0x00FF02FD
#define RESTART_CODE 0x00FFE21D
#define MAZE_HEIGHT 8
#define MAZE_WIDTH 32
#define RED_LED PORTB = (PORTB & 0xF1) | (1 << PB3)
#define YELLOW_LED PORTB = (PORTB & 0xF1) | (1 << PB2) | (1 << PB3)
#define GREEN_LED PORTB = (PORTB & 0xF1) | (1 << PB2)
#define LED_OFF PORTB &= ~(1 << PB1 | 1 << PB2 | 1 << PB3)
#define BUZZER PB1

int curr_row = 0; int curr_col = 0;
int view_row = 0; int view_col = 0;
int game_paused = 1; int game_on = 0; int game_start = 0;
volatile unsigned int ms = 0;
int time_remaining = 120; int timer_running = 0;
int count_step = 0; int final_score = 0;
volatile uint8_t success = 0; volatile uint8_t fail = 0; volatile uint8_t resume = 0; volatile uint8_t wall = 0;
volatile uint8_t buzzer_on = 0; volatile uint32_t end_time = 0;
uint16_t EEMEM saved_highscore = 0; uint16_t high_score = 0;

uint8_t bunbun[8] = {
    0b01010,
    0b01010,
    0b11111,
    0b10101,
    0b11111,
    0b01110,
    0b11110,
    0b01010
};

char maze[MAZE_HEIGHT][MAZE_WIDTH + 1] = { //final maze
    "  ##############################",
	"#     # #  #     #   # # #   # #",
	"# ###   # ## # ### ### #   #   #",
	"# # ### #    #   #   #   # ### #",
	"# #       ## # ### #   # # #   #",
	"# ## # # ##  # #   ##### # # ###",
	"#    # #    ##   #     #   #   #",
	"##############################  "
};

const uint16_t win_sound[] = {660, 660, 880, 660, 300, 440, 660};
const uint16_t w_duration[] = {150, 150, 300, 300, 100, 300, 600};
const uint8_t w_length = sizeof(win_sound) / sizeof(win_sound[0]);

const uint16_t fail_sound[] = {330, 300, 250, 200, 150};
const uint16_t f_duration[] = {100, 100, 100, 100, 400};
const uint8_t f_length = sizeof(fail_sound) / sizeof(fail_sound[0]);

const uint16_t resume_sound[] = {523, 659, 784};
const uint16_t r_duration[] = {100, 100, 150};
const uint8_t r_length = sizeof(resume_sound) / sizeof(resume_sound[0]);

// FUNCTIONS
typedef struct _task{
	signed 	 char state; 		//Task's current state
	unsigned long period; 		//Task period
	unsigned long elapsedTime; 	//Time elapsed since last task tick
	int (*TickFct)(int); 		//Task tick function
} task;

const unsigned long task0 = 100;
const unsigned long task1 = 30;
const unsigned long task2 = 1000;
const unsigned long task3 = 50;
const unsigned long GCD_PERIOD = 10;

task tasks[NUM_TASKS];

uint32_t timer_ms(){
    return ms;
}

void TimerISR(){
    ms += GCD_PERIOD;
	for(unsigned int i = 0; i < NUM_TASKS; i++ ){              // Iterate through each task in the task array
		if(tasks[i].elapsedTime == tasks[i].period){           // Check if the task is ready to tick
			tasks[i].state = tasks[i].TickFct(tasks[i].state); // Tick and set the next state for this task
			tasks[i].elapsedTime = 0;                          // Reset the elapsed time for the next tick
		}
		tasks[i].elapsedTime += GCD_PERIOD;                    // Increment the elapsed time by GCD_PERIOD
	}
}

void lcd_custom_char(uint8_t *pattern, uint8_t location){
	lcd_send_command(0x40 + (location * 8));
	for(uint8_t i = 0; i < 8; i++){
		lcd_send_data(pattern[i]);
	}
}

void displayMaze(){
    for(uint8_t row = 0; row < 2; row++){
        lcd_goto_xy(row, 0);
        for(uint8_t col = 0; col < 16; col++){
            uint8_t maze_row = view_row + row; uint8_t maze_col = view_col + col;
            if(maze_row < MAZE_HEIGHT && maze_col < MAZE_WIDTH){
                char ch = maze[maze_row][maze_col];
                lcd_write_character(ch);
            }
            else{
                lcd_write_character(' ');
            }
        }
    }
    if(curr_row >= view_row && curr_row < view_row + 2 && curr_col >= view_col && curr_col < view_col + 16){
        lcd_goto_xy(curr_row - view_row, curr_col - view_col);
        lcd_write_character(0);
    }
}

void displayScore(unsigned int score){
    static unsigned int high_score = 0;
    if(score > high_score){
        high_score = score;
    }
    char display[17];
    lcd_clear();
    lcd_goto_xy(0, 0);
    sprintf(display, "Score: %-3u", score);
    lcd_write_str(display);
    lcd_goto_xy(1, 0);
    sprintf(display, "Best Score: %-3u", high_score);
    lcd_write_str(display);
    _delay_ms(5000);
}

void playTone(uint16_t fHz, uint16_t duration){
    TCCR1A = (1 << COM1A1) | (1 << WGM11);
    TCCR1B = (1 << WGM13) | (1 << WGM12) | (1 << CS11);
    uint32_t top = (16000000UL / (2UL * 8UL * fHz)) - 1;
    if(top > 65535) top = 65535;
    ICR1 = (uint16_t)top;
    OCR1A = ICR1 / 2;
    buzzer_on = 1;
    end_time = timer_ms() + duration;
}

void stopTone(){
    TCCR1A = 0; TCCR1B = 0;
    PORTB = SetBit(PORTB, PB1, 0);
    buzzer_on = 0;
}

// TICK FUNCTIONS THEMSELVES
enum MoveStates {move};
enum IRStates {ircontrols};
enum TimeStates {time};
enum BuzzStates {buzz};

int TickMove(int state){
    int new_row = curr_row; int new_col = curr_col;
	unsigned int x = ADC_read(0); unsigned int y = ADC_read(1);
	switch(state){
		case move:
            if(game_on && game_start && !game_paused){
                if(curr_row == 7 && curr_col == 31){
                    int step_score = 100 - (count_step - 61);
                    if(step_score < 0){
                        step_score = 0;
                    }
                    int time_score = 0;
                    if(time_remaining > 30){
                        time_score = 100;
                    }
                    else if(time_remaining > 0){
                        time_score = 50;
                    }
                    final_score = step_score + time_score;
                    success = 1;
                    LED_OFF;
                    game_paused = 1; game_start = timer_running = 0;
                    return state;
                }
            }

            if(x < 450 && curr_col > 0 && maze[curr_row][curr_col - 1] != '#'){
                new_col--;
            }
            else if(x > 650 && curr_col < MAZE_WIDTH - 1 && maze[curr_row][curr_col + 1] != '#'){
                new_col++;
            }
            if(y < 450 && curr_row > 0 && maze[curr_row - 1][curr_col] != '#'){
                new_row--;
            }
            else if(y > 650 && curr_row < MAZE_HEIGHT - 1 && maze[curr_row + 1][curr_col] != '#'){
                new_row++;
            }

            if(new_row == curr_row && new_col == curr_col && (x < 450 || x > 650 || y < 450 || y > 650)){
                wall = 1;
            }
            
            if(new_row != curr_row || new_col != curr_col){
                count_step++;
                curr_row = new_row; curr_col = new_col;
                if(curr_row < view_row){
                    view_row = curr_row;
                }
                else if(curr_row >= view_row + 2){
                    view_row = curr_row - 1;
                }
                if(view_row > MAZE_HEIGHT - 2){
                    view_row = MAZE_HEIGHT - 2;
                }
                if(curr_col < view_col){
				    view_col = curr_col;
			    } 
                else if(curr_col >= view_col + 16){
				    view_col = curr_col - 15;
			    }
			    if(view_col > MAZE_WIDTH - 16){
				    view_col = MAZE_WIDTH - 16;
			    }
                displayMaze();
            }
	}
	return state;
}

int TickIR(int state){
    decode_results results;
    static unsigned int last_irtime = 0;
    switch(state){
        case ircontrols:
            if(IRdecode(&results)){
                unsigned int now = timer_ms();
                if(now - last_irtime > 300){
                    last_irtime = now;
                    switch(results.value){
                        case POWER_CODE:
                            if(!game_on){
                                game_on = game_paused = 1; game_start = 0;
                                curr_row = curr_col = view_row = view_col = 0;
                                lcd_clear();
                                lcd_write_str("Ready...");
                            }
                            else{
                                game_on = game_start = 0; game_paused = 1;
                                LED_OFF;
                                lcd_clear();
                            }
                            break;

                        case PAUSE_CODE:
                            if(game_on && game_start){
                                game_paused = !game_paused;
                                lcd_clear();
                                for(uint8_t row = 0; row < 2; row++){
                                    lcd_goto_xy(row, 0);
                                    for(uint8_t col = 0; col < 16; col++){
                                        lcd_write_character(' ');
                                    }
                                }
                                lcd_goto_xy(0, 0);
                                if(game_paused){
                                    LED_OFF;
                                    lcd_write_str("Paused");
                                }
                                else{
                                    resume = 1;
                                    if(time_remaining > 60){
                                        GREEN_LED;
                                    } 
                                    else if(time_remaining > 20){
                                        YELLOW_LED;
                                    } 
                                    else{
                                        RED_LED;
                                    }
                                }
                            }
                            break;

                        case RESTART_CODE:
                            if(game_on){
                                LED_OFF;
                                lcd_clear();
                                lcd_write_str("Resetting...");
                                _delay_ms(500);
                                curr_row = curr_col = view_row = view_col = 0;
                                game_on = game_paused = 1; game_start = 0;
                                time_remaining = 120; timer_running = 0;
                                count_step = final_score = 0; 
                                lcd_clear();
                                lcd_write_str("Ready...");
                            }
                            break;

                        default:
                            if(results.value != 0xFFFFFFFF && game_on && !game_start){
                                game_start = 1; game_paused = 0;
                                time_remaining = 120; timer_running = 1;
                                lcd_clear();
                                displayMaze();
                                GREEN_LED;
                            }
                            break;
                        }
                }
                IRresume();
            }
    }
    return state;
}

int TickTimer(int state){
    switch(state){
        case time: 
            if(game_on && game_start && !game_paused && timer_running){
                if(time_remaining > 0){
                    time_remaining--;
                    if(time_remaining > 60){
                        GREEN_LED;
                    } 
                    else if(time_remaining > 20){
                        YELLOW_LED;
                    } 
                    else{
                        RED_LED;
                    }

                    if(time_remaining == 0){
                        fail = 1;
                        LED_OFF;
                        final_score = ((count_step / 2) > 61) ?  61 : (count_step / 2);
                        game_paused = 1; game_start = 0;
                        timer_running = 0;
                    }
                }
            }
            break;
    }
    return state;
}

int TickBuzzer(int state){
    static uint8_t play = 0;
    int buzz_type = 0; int i = 0;
    switch(state){
        if(!buzzer_on && !play){
            if(success){
                success = i = 0;
                buzz_type = play = 1;
                lcd_clear();
                lcd_write_str("Labyrinth");
                lcd_goto_xy(1, 0);
                lcd_write_str("Cleared! :D");
            } 
            else if(fail){
                fail = i = 0;
                buzz_type = 2; play = 1;
                lcd_clear();
                lcd_write_str("Time's up :(");
            } 
            else if(resume){
                resume = i = 0;
                buzz_type = 3; play = 1;
                lcd_clear();
                lcd_write_str("Resuming...");
            } 
            else if(wall){
                wall = 0;
                playTone(100, 50);
            }
        }

        if(!buzzer_on && play){
            if(buzz_type == 1 && i < w_length){
                playTone(win_sound[i], w_duration[i]);
                i++;
            } 
            else if(buzz_type == 2 && i < f_length){
                playTone(fail_sound[i], f_duration[i]);
                i++;
            } 
            else if(buzz_type == 3 && i < r_length){
                playTone(resume_sound[i], r_duration[i]);
                i++;
            } 
            else{
                if(buzz_type == 1){
                    displayScore(final_score);
                    curr_row = curr_col = view_row = view_col = count_step = 0;
                    lcd_clear();
                    lcd_write_str("Ready...");
                } 
                else if(buzz_type == 2){
                    displayScore(final_score);
                    curr_row = curr_col = view_row = view_col = count_step = 0;
                    lcd_clear();
                    lcd_write_str("Ready...");
                }
                else if(buzz_type == 3){ 
                    lcd_clear();
                    displayMaze();
                }
                buzz_type = i = play = 0;
            }   
        }
        if(buzzer_on && timer_ms() >= end_time){
            stopTone();
        }
    }
    return state;
}

int main(void){
    DDRB = 0xFF; PORTB = 0x00;
    DDRC = 0x00; PORTC = 0xFF;
    DDRD = 0xFF; PORTD = 0x00;

    ADC_init();
	lcd_init();
    IRinit(&DDRC, &PINC, 3);
	lcd_custom_char(bunbun, 0);
	lcd_clear();
    high_score = eeprom_read_word(&saved_highscore);

    tasks[0].period = task0;
    tasks[0].state = move;
	tasks[0].elapsedTime = 0;
	tasks[0].TickFct = &TickMove;

    tasks[1].period = task1;
    tasks[1].state = ircontrols;
	tasks[1].elapsedTime = 0;
	tasks[1].TickFct = &TickIR;

    tasks[2].period = task2;
    tasks[2].state = time;
	tasks[2].elapsedTime = 0;
	tasks[2].TickFct = &TickTimer;

    tasks[3].period = task3;
    tasks[3].state = buzz;
	tasks[3].elapsedTime = 0;
	tasks[3].TickFct = &TickBuzzer;

    TimerSet(GCD_PERIOD);
    TimerOn();

    while(1){}

    return 0;
}