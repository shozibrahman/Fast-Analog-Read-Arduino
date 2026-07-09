// Interrupt-Driven Continious Runing Reading — Generalized
// Arduino Uno / Nano (ATmega328P)

// ================= CONFIG =================
const uint8_t sensorChannels[] = {0, 1, 2, 3, 4, 5}; // ADC channels to cycle through (0=A0 ... 5=A5)
const uint8_t NUM_CHANNELS = sizeof(sensorChannels) / sizeof(sensorChannels[0]); // auto-calculated

#define ADC_PRESCALER     32     // 2,4,8,16,32,64,128 -> lower = faster, noisier
#define ADC_RESOLUTION    10     // 8 or 10 bit output
#define BAUD_RATE         115200 // baud rate
#define LOOP_INTERVAL_US  4000   // target loop period in microseconds (4000 = 250Hz)
#define PRINT_TIMING    1        // 1  print dt(us) loop time
#define PRINT_values    1        // 1  print sensor values

const int LED = 13;
// ============================================

// 'volatile' because these are written inside the ISR (background) and read in loop()
volatile uint16_t sensors_raw[NUM_CHANNELS]; // store raw sensor reading in inturrupt function 
volatile uint8_t  channelIndex = 0;          // index INTO sensorChannels[], not the raw pin number

uint16_t sensors[NUM_CHANNELS];              // safe copy for loop() to use
uint8_t  admuxBase;                          // holds REFS + ADLAR bits, computed once, reused every ISR call

uint32_t LoopTimer;                          // timer variable

// Converts a human prescaler number (2,4,8...128) into the 3-bit ADPS2:0 pattern
uint8_t getPrescalerBits(uint16_t p) {
  switch (p) {
    case 2:   return 0x01;
    case 4:   return 0x02;
    case 8:   return 0x03;
    case 16:  return 0x04;
    case 32:  return 0x05;
    case 64:  return 0x06;
    case 128: return 0x07;
    default:  return 0x05;                   // fallback: 32
  }
}

void setup() {
  Serial.begin(BAUD_RATE);
  pinMode(LED, OUTPUT);
  digitalWrite(LED, LOW);

 
  admuxBase = (1 << REFS0);                          // AVCC (5V) reference and 10 bit result
  #if ADC_RESOLUTION == 8
  admuxBase |= (1 << ADLAR);                         // left-adjust -> 8-bit result readable via ADCH ,also disable 10 bit result
  #endif
  
  ADMUX = admuxBase | (sensorChannels[0] & 0x0F);    // Set ADMUX to reference/resolution bits + first channel in our list
  ADCSRA = (1 << ADEN) | (1 << ADIE) | getPrescalerBits(ADC_PRESCALER);   // Enable ADC, enable ADC interrupt, set prescaler (speed)
  ADCSRA |= (1 << ADSC);                              // Kick off the first conversion -> ISR takes over from here, forever


  LoopTimer = micros();
}



void loop() {
 
  noInterrupts();
   for (uint8_t i = 0; i < NUM_CHANNELS; i++) {
    sensors[i] = sensors_raw[i];
  }
  interrupts();


  // 2. Print loop timing + all channel values
  #if PRINT_TIMING
  unsigned long dt=micros() - LoopTimer;
  #endif

  #if PRINT_values
  for (uint8_t i = 0; i < NUM_CHANNELS; i++) {
    Serial.print(sensors[i]);
    if (i < NUM_CHANNELS - 1) Serial.print('\t');
  }
  #endif

  #if PRINT_TIMING
  Serial.print('\t');
  Serial.print(dt);
  #endif

  Serial.println();

  if (micros() - LoopTimer > LOOP_INTERVAL_US) digitalWrite(LED, HIGH);   // 3. LED warns if the loop is running behind schedule
  while (micros() - LoopTimer < LOOP_INTERVAL_US);                        // 4. Hold here until the target loop period has elapsed
  LoopTimer = micros();
}


// Fires automatically every time a conversion finishes
ISR(ADC_vect) {
  
  // 1. Store the result of the channel we just finished converting
  #if ADC_RESOLUTION == 8
  sensors_raw[channelIndex] = ADCH;
  #else
  sensors_raw[channelIndex] = ADC;
  #endif

  // 2. Advance to the next channel in our list (wraps back to 0)
  channelIndex++;
  if (channelIndex >= NUM_CHANNELS) {
    channelIndex = 0;
  }

  // 3. Point the MUX at the next channel, keeping REFS/ADLAR bits intact
  ADMUX = admuxBase | (sensorChannels[channelIndex] & 0x0F);

  // 4. Immediately start converting that channel -> keeps the chain running
  ADCSRA |= (1 << ADSC);
}