# Introduction

The idea of the project was to create a circuit board, where the user could control the speaker’s sound frequency by either using a potentiometer or virtual terminal in Proteus 8 software. The AVR Atmega328P microcontroller was implemented in the circuit board. The project was divided into three different phases. In the first two phases, the schematic design and PCB layout were created using Proteus 8 software. In the last phase the program, written in Microchip Studio, was implemented on the circuit board and a simulation was run in Proteus 8. The program was written in Embedded C. 


## Schematic design

The circuit was divided into smaller functional units. The circuit has a main switch and a reset button. The main switch is a toggle switch that can change the entire circuit between active and sleep states. The reset button is a tactile button. By pressing the button, the microcontroller is reset and the program starts the executing again. 

The circuit has a potentiometer and a red LED. By turning the potentiometer knob, the user can set the sound frequency that the speaker produces.  The red LED turns whenever the speaker is producing sound. The LED has a breathing effect. This means that its brightness changes constantly.

The circuit board's 10 V supply voltage is converted into a stable 5 V DC operating voltage. The circuit also includes an ISP connector for programming the microcontroller and 1x4 connector for serial communication. Neither connector was used during the simulation phase.

The microcontroller uses a 16 MHz oscillator as an external clock. Bypass capacitors were implemented on the circuit board to stabilise the microcontroller's operating voltage and filter out interference.

### Scheme
<img width="1861" height="1247" alt="Schematic" src="https://github.com/user-attachments/assets/415daaec-f1e0-4fbe-a00e-50d0edc80498" />


## PCB layout design

In the PCB layout, all controls that user can interact with were placed on the top of the board. The reset button (T2) and the main switch (T1) are in the top-right corner while the potentiometer (RV1) and the red LED (D1) are in the top-left corner. In the top-middle part of the board, there is 1x4 (J1) connector. 

The bypass capacitors (C4-C8) and the 16 MHz crystal (U3) were placed as close as possible to the microcontroller chip (U1). Bypass capacitors stabilise the supply voltage and reduce interference, while placing the crystal close to the microcontroller keeps the clock signal traces short and reduces susceptibility to interference. 

In the bottom-left corner of the circuit, there is a power supply that converts the circuit’s 10 V supply voltage into a steady 5 V operating voltage, while the ISP connector for programming the microcontroller is in the bottom-right corner. A speaker is positioned in the centre of the bottom edge to produce sound.
### PCB layout
<img width="806" height="903" alt="PCB_layout" src="https://github.com/user-attachments/assets/1356fe32-801e-4f2c-be72-b19a947285de" />

### 3D visualiser
<img width="560" height="499" alt="3D_visualiser" src="https://github.com/user-attachments/assets/a61d2aed-10c8-4ddc-81ea-4a8c4a1e7ee7" />

## Programming

The program starts by initialising the microcontroller clock speed FOSC (which is 16 MHz) and the BAUD rate (which defines the speed of the serial communication). After that the program is initialises the pins, timer0 and timer1 timers, as well as the registers needed for A/D conversion and serial communication
```c
#define FOSC 16000000UL // Setting clock speed
#define BAUD 9600 // Setting Baud rate
#define UBRR_VAL (FOSC /16/BAUD-1) // Calculating UBRR value for communication

#include <avr/io.h>
#include <avr/sleep.h>
#include <avr/interrupt.h>
#include <stdbool.h>

// Global bool variable, that allows to display the virtual terminal content
volatile bool print_in_terminal = false;

// Initialize IO pins
void pin_init(void)
{
	// Set PD7 pin as input
	DDRD &= ~(1 << PD7);
	// Set PD6 pin as output
	DDRD |= (1 << PD6);
	// Set PB1 pin as output
	DDRB |= (1 << PB1);
}

// Initialize AD Conversion
void initADC(void)
{
		// Enable PCINT on port D
		PCICR |= (1 << PCIE2);
		PCMSK2 |= (1 << PCINT23);
		
		// Disable input buffer on PC3 pin
		DIDR0 |= (1 << ADC3D);
		// Enable internal pull-up on PC3 pin, for reduced power consumption
		PORTC |= (1 << PC3);
		
		// Set AVcc reference to AD3 channel
		ADMUX = (1 << REFS0) | (1 << MUX1) | (1 << MUX0);
		
		// Set up AD3 channel
		ADCSRA = (1 << ADEN);
		// Set prescaler to 128
		ADCSRA |= (1<<ADPS2) | (1<<ADPS1) | (1<<ADPS0);
}

// Initialize communication with virtual terminal
void usart_init(void)
{
	// Set BAUD rate, 16 bit register
	UBRR0H = (unsigned char)(UBRR_VAL>>8);
	UBRR0L = (unsigned char)UBRR_VAL;
	// Enable transmitter and receiver
	UCSR0B |= (1<<TXEN0) | (1<<RXEN0);
	// Enable interruption
	sei();
}

// Initialize timer0 for LED breathing and virtual terminal interruptions
void timer0_init(void)
{
	// Set timer0 to non-invert fast PWM mode
	TCCR0A = (1 << COM0A1) | (1 << COM0A1) | (1 << WGM01) | (1 << WGM00);
	// Set prescaler to 64
	TCCR0B = (1 << CS01) | (1 << CS00);
	// Allow timer overflow interrupt
	TIMSK0 |= (1 << TOIE0);
}

// Initialize timer1 for sounder
void timer1_init(void)
{
	// Set timer in CTC -toggle mode 
	TCCR1A = (1 << COM1A0);
	// Set prescaler to 8
	TCCR1B = (1 << WGM12) | (1 << CS11);
}
```


In the main program, the microcontroller reads an analogue signal value from the potentiometer, converts it into a digital value and scales it to the allowed frequency range. The allowed frequency range for the speaker is 50Hz-1000Hz. For scaling the following linear equation was used:

`f = 50 + (ADC/1023) · (1000Hz-50Hz)`

where ADC represents the digital value obtained from the AD conversion. After this, the obtained frequency is converted into a timer comparison value, which is stored in the OCR1A register of Timer1. This value is used to generate the Pulse Width Modulation (PWM) for controlling the speaker frequency. 

`OCR1A =  FOSC/2Nf   - 1`

Where N represents the prescaler and f represents the frequency.

```c
// Collects analog signal from potentiometer and converts it into digital.
// Then stores the digital value in ad_value
void convert_AD(uint32_t *ad_value)
{
	// Start AD convertion
	ADCSRA |= (1 << ADSC);
	// Waits until AD convetion complete
	while (ADCSRA & (1 << ADSC));
	
	// Stores the value in low byte first and then in high byte
	*ad_value  = ADCL;
	*ad_value |= ((uint16_t)ADCH << 8);
}

// Scales the ad_value into frequency range using linear transform
uint16_t convert_to_freq(uint32_t ad_value)
{
	return 50+((ad_value*950)/1023);
}

// Checks the frequency range and convert the frequency into PWM
void convert_to_PWM(uint16_t freq)
{
	// Check the frequency range
	if(freq < 50) freq = 50;
	
	else if (freq > 1000) freq = 1000;
	
	// Convert the frequency into PWM, using math equation
	OCR1A = (FOSC)/(16*freq)-1;
}
```
<img width="1200" height="675" alt="Potentiometer" src="https://github.com/user-attachments/assets/9d7450fa-7cbd-4f2e-a736-ab7c0f7b1869" />  

---

The user can also change the frequency by using virtual terminal. By pressing the “+” or “-“ keys on keyboard, the user can directly increase or decrease the frequency by 10Hz. The user can also type the frequency value directly into the virtual terminal. Frequencies set using either the potentiometer or the virtual terminal are limited to the 50–1000 Hz range.

```c
// Change the sounder frequency from the virtual terminal received message
void change_the_freq(uint16_t *frequency)
{
	// Store the user given frequency in char array
	static char usr_input[5] = {0};
	// usr_input index i
	static uint8_t i = 0;
	char received_char = 0;
	// converts the frequency from character to integers
	uint16_t usr_freq = 0;
	
	// Store from received message character in the variable
	received_char = usart_receive();
	
	if (received_char != 0)	
	{
		// Increase the frequency instantly when user type "+" symbol
		if (received_char == '+') *frequency += 10;
		// Decrease the frequency instantly when user type "-" symbol
		else if(received_char == '-') *frequency -= 10;
		// Stores only number characters from ASCII table in array and 
		// accepts only the input size that is maximum 4 characters
		else if (received_char >= 48 && received_char <= 57 && i < 4)
		{
			usr_input[i] = received_char;
			i++;
		}
		
		// Cuts the input when user press enter button
		else if (received_char == '\r')
		{
			usr_input[i] = '\0';
			
			usr_freq = 0;
		
			// Converts the frequency from characters into integers
			// and stores the value in usr_freq variable
			for (uint8_t i = 0; usr_input[i] != '\0'; i++)
			{
				usr_freq = (usr_freq * 10) + (usr_input[i] - 48);
			}
			
			// Change the current frequency into user given frequency
			*frequency = usr_freq;
			
			// Resets the index i counter
			i = 0;
		}	
	}
	
	// Checks that the given frequency input is in range
	if (*frequency < 50) *frequency = 50;
	if (*frequency > 1000) *frequency = 1000;
}
```
<img width="1200" height="675" alt="VT_key" src="https://github.com/user-attachments/assets/a9d081c6-2eed-4192-9171-729b025a7f84" />

<img width="1200" height="675" alt="VT_value" src="https://github.com/user-attachments/assets/b45cf27d-74ce-48cb-b00f-8438ff5bc862" />

---

When the main switch is turned off, the microcontroller goes into power-down mode (sleep mode). When the microcontroller is in sleeping mode, the speaker and LED turn off, and the virtual terminal doesn’t update any frequency information. When the  speaker is turned on, the LED brightness changes constantly, which gives a “breathing effect”. The brightness of the LED and the output of data to the virtual terminal are controlled by an interrupt handler, which executes after every Timer0 overflow. The interval between overflows is approximately 1.024 ms. One "breathing" cycle of the LED lasts approximately 4.2 seconds, and data is output to the terminal every 2 seconds. The reset button resets the entire system.

```c
 while (1) 
    {
		// Disable interrupt
		cli();
		
		// If on/off switch is off
		if(PIND & (1<<PD7))
		{
			// Stops the both timers 
			TCCR0A &= ~(1 << COM0A1);
			TCCR1A &= ~(1 << COM1A0);
			// Turn off the LED
			PORTD |= (1 << PD6);
			// Turn off the sounder
			PORTB &= ~(1 << PB1);
			// Stops the AD convertion
			ADCSRA &= ~(1 << ADEN);
			
			// set SE-bit
			sleep_enable();
			//enable interrupt
			sei();
			// SLEEP-instruction
			sleep_cpu();
			
			// Reset SE-bit
			sleep_disable();
			// Continues AD convetrion
			ADCSRA |= (1 << ADEN);
			// Continues both timers
			TCCR0A |= (1 << COM0A1);
			TCCR1A |= (1 << COM1A0);
		}
```

<img width="1200" height="675" alt="On off_switch2" src="https://github.com/user-attachments/assets/c478e945-613d-4ab9-9e91-c2828f4f03df" />


## Project implementation and outcome

The project implementation and simulation were successful. The result was a functional system in which the user could adjust the speaker's sound frequency using a potentiometer or a virtual terminal. No bugs or warnings appeared during the final simulation.

Designing the schematics and the PCB layout was quite easy, because there were lot of good design instruction on the internet and course materials. Some components could also be placed in different positions on the circuit board, which made the design process easier.

I found programming the microcontroller was quite challenging, as it requires precise use of registers and an understanding of low-level programming logic, especially when working with the UART communication, PWM and interrupt handlers. These functions can sometimes interrupt the execution of the main program for too long, unnecessarily consuming processor resources. For example, in UART communication, converting frequency values into ASCII characters proved challenging. Furthermore, the receiving process would wait for user input, which stopped the other program functions. This was resolved by processing incoming characters within the main loop and storing partial numerical input in variables.

However, the programming has also included some easier parts, such as initializing various pins and registers, AD and frequency conversion, putting the system into sleep mode, and writing the main program.

