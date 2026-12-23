/*
 * EE.ELE.250_Project.c
 *
 * Created: 01.12.2026 11.35.46
 * Author : Sergey Melentyev
 *
 * Adjustable sound generator with potentiometer and virtual terminal control.
 * The output frequency can be adjusted between 50 and 1000 Hz.
 * Timer0 controls the LED breathing effect and periodically updates the virtual terminal.
 * The microcontroller enters power-down sleep mode when the device is switched off.
 */ 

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

// Converts the frequency into characters and stores it in digits[] array
void convert_to_char(uint16_t freq, char *digits)
{
	// Converts all 4 digits into characters + null character
	if (freq == 1000)
	{
		digits[0] = (48 + freq / 1000);
		digits[1] = (48 + (freq/100)%10);
		digits[2] = (48 + (freq/10) % 10);
		digits[3] = (48 + freq % 10);
		digits[4] = '\0';	
	}
	
	// Converts 3 digits into characters + null character
	else if(freq >= 100)
	{
		digits[0] = (48 + freq / 100);
		digits[1] = (48 + (freq/10) % 10);
		digits[2] = (48 + freq % 10);
		digits[3] = '\0';
	}
	
	// Converts only 2 digits into characters + null character
	else
	{
		digits[0] = (48 + (freq/10) % 10);
		digits[1] = (48 + freq % 10);
		digits[2] = '\0';
	}
}


// Transmit one by one character to the virtual terminal
void usart_transmit_char(const char letter)
{
	// Wait for empty transmit buffer 
	while (!(UCSR0A & (1 << UDRE0)));
	// Transmit the character
	UDR0 = letter;
}

// Formats and transmits the frequency value as a sentence to the virtual terminal
void usart_transmit_sentence(uint16_t frequency)
{
	// One sentence is splitted into 3 char arrays
	char opening_text[] = "frequency is ";
	char closing_text[] = " Hz\r\n";
	char digits[5];
	convert_to_char(frequency, digits);
	
	// Sends each letter from the sentence to the usart_transmit_char function
	
	for(int i=0 ; opening_text[i] != '\0'; i++)
	{
		usart_transmit_char(opening_text[i]);
	}
	
	for(int i=0 ; digits[i] != '\0'; i++)
	{
		usart_transmit_char(digits[i]);
	}
	
	for(int i=0 ; closing_text[i] != '\0'; i++)
	{
		usart_transmit_char(closing_text[i]);
	}
	
}

// Receive messages from the virtual terminal only when it is active.
unsigned char usart_receive(void)
{
	if (UCSR0A & (1 << RXC0)) return UDR0;
	
	else return 0;
}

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


// Timer0 interrupt handler that changes the LED brightness and 
// displays the virtual terminal content every 2 seconds.
ISR (TIMER0_OVF_vect)
{
	// LED brightness value
	static uint8_t brightness = 0;
	static int8_t step = 1;
	static uint8_t bright_counter = 0;
	static uint8_t print_counter = 0;
	
	// Change the LED brightness every 8 ticks/second
	// Full LED breathe cycle is 4.2 seconds
	bright_counter++;
	if (bright_counter < 8) return;
	
	else
	{
		// Resets the counter
		bright_counter = 0;
		// Each step makes the LED brighter or dimmer
		brightness += step;
		// brightness variable change the OCR0A register that changes
		// the LED brightness
		OCR0A = brightness;
		
		// If LED is fully bright, each step makes it dimmer
		if (brightness == 255) step = -1;
		// If LED is turned off, each step makes it brighter
		if (brightness == 0)   step = 1;
	}
	
	// Virtual terminal content is displayed roughly every 2 seconds
	print_counter++;
	if (print_counter < 244) return;
	
	else
	{
		print_counter = 0;
		
		// Allows to display the virtual terminal content
		print_in_terminal = true;
	}
	
}

ISR (PCINT2_vect) {};

int main(void)
{
    pin_init();
	initADC();
	usart_init();
	timer0_init();
	timer1_init();
	// Set the microcontroller in power down sleep mode
	set_sleep_mode(SLEEP_MODE_PWR_DOWN);
	uint32_t ad_value = 0;
	uint32_t last_ad_value = 0;
	uint16_t frequency = 50;
	
	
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
		
		
		else
		{
			// Enable interrupt
			sei();
			
			convert_AD(&ad_value);
			// Changes the frequency only when user turns the potentiometer
			if(ad_value > last_ad_value+10 || ad_value+10 < last_ad_value)
			{
				last_ad_value = ad_value;
				frequency = convert_to_freq(ad_value);
			}
			
			// Changes the frequency from virtual terminal
			change_the_freq(&frequency);
			// Converts the frequency into PWM
			convert_to_PWM(frequency);
			
			// Displays the virtual terminal content
			if (print_in_terminal)
			{
				print_in_terminal = false;
				usart_transmit_sentence(frequency);	
			}
		}
    }
}

