// ================= CONFIG =================
// change sensorChannels in which analog pin you wants to read sensor vak=lue , Ex: 0 for A0
// change ADC_RESOLUTION for how much precession you want 8 for 8 bit 0-255, 10 for 10 bit 0-1023
// change ADC_RESOLUTION for reading frequency , it tells how fast will be reading time, 2,4,8,16,32,64,128 -> lower = faster, noisier

const uint8_t sensorChannels[] = {0, 1, 2, 3, 4, 5}; // ADC channels = A0..A5
const uint8_t NUM_CHANNELS = sizeof(sensorChannels) / sizeof(sensorChannels[0]); // auto calculate

#define ADC_PRESCALER   32   // 2,4,8,16,32,64,128 -> lower = faster, noisier
#define ADC_RESOLUTION  10   // 8 or 10 bit output
#define BAUD_RATE       115200 
#define PRINT_TIMING    1    // 1 = also print dt(us) as extra column 0 for not printing reading time
// ============================================

uint16_t sensorValues[NUM_CHANNELS];         // sensor value variable  -- auto correct



uint8_t getPrescalerBits(uint16_t p) {
  switch (p) {   // write ADPS2	ADPS1	ADPS0 prescaler bits
    case 2:   return 0x01;  //  0 0 1  ---2  //
    case 4:   return 0x02;  //  0 1 0  ---4  //
    case 8:   return 0x03;  //  0 1 1  ---8  // 2 MHz
    case 16:  return 0x04;  //  1 0 0  ---16 // 1 MHz   ~13µs
    case 32:  return 0x05;  //  1 0 1  ---32 // 500khz  ~26µs
    case 64:  return 0x06;  //  1 1 0  ---64 // 250 khz ~52µs
    case 128: return 0x07;  //  1 1 1  ---128// 125khz  ~104µs  default ardunio analog read 
    default:  return 0x05;  // fallback: 32
  }
}

void setupFastADC() {
  ADMUX = (1 << REFS0); // SET AVCC reference voltage 5V, and right-adjusted by default 10 bit 

 #if ADC_RESOLUTION == 8
  ADMUX |= (1 << ADLAR); // left-adjust -> read ADCH directly for 8-bit value// keep other this same just set 8 bit instade of 10 bit
 #endif

 ADCSRA = (1 << ADEN) | getPrescalerBits(ADC_PRESCALER);// enable adc and set presceller as reading frequency
}


void readAllSensors() {
  for (uint8_t i = 0; i < NUM_CHANNELS; i++) {
    ADMUX = (ADMUX & 0xF0) | (sensorChannels[i] & 0x0F); // preserve REFS/ADLAR, set channel which to read at this time// means keep reference voltage and precession bit same ,but set new che to read its analog value
    ADCSRA |= (1 << ADSC);                               // start convertion to convert adc value of this chennel 
    while (ADCSRA & (1 << ADSC));                        // wait until conversion finishes (ADSC stays 1 until done)

 #if ADC_RESOLUTION == 8
    sensorValues[i] = ADCH;                              // 0-255, for 8-bit value read
 #else
    sensorValues[i] = ADC;                               // 0-1023, for 10-bit value read, combines ADCL+ADCH
 #endif
  }
}


void setup() {
  Serial.begin(BAUD_RATE);
  setupFastADC();
}



void loop() {
  #if PRINT_TIMING
  unsigned long t0 = micros();
  #endif

  readAllSensors();

  #if PRINT_TIMING
  unsigned long dt = micros() - t0;
  #endif

  for (uint8_t i = 0; i < NUM_CHANNELS; i++) {
    Serial.print(sensorValues[i]);
    if (i < NUM_CHANNELS - 1) Serial.print('\t');
  }

  #if PRINT_TIMING
  Serial.print('\t');
  Serial.print(dt);
  #endif

  Serial.println();
}