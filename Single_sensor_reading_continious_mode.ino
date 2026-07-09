// Free-Running Single-Channel ADC Read
// Arduino Uno/Nano (ATmega328P)

#define SENSOR_CHANNEL   0     // 0 = A0
#define ADC_PRESCALER    32    // 500kHz ADC clock
#define ADC_RESOLUTION   10    // 8 or 10 bit

uint8_t getPrescalerBits(uint16_t p) {
  switch (p) {
    case 2:   return 0x01;
    case 4:   return 0x02;
    case 8:   return 0x03;
    case 16:  return 0x04;
    case 32:  return 0x05;
    case 64:  return 0x06;
    case 128: return 0x07;
    default:  return 0x05;
  }
}

void setup() {
  Serial.begin(115200);

  ADMUX = (1 << REFS0) | (SENSOR_CHANNEL & 0x0F); // voltage reff, select channel
  #if ADC_RESOLUTION == 8
  ADMUX |= (1 << ADLAR);
  #endif

  // ADATE = 1 -> enable auto-trigger (lets the ADC re-trigger itself)
  // ADTS2:0 = 000 (default) -> trigger source = free-running mode
  ADCSRA = (1 << ADEN) | (1 << ADATE) | getPrescalerBits(ADC_PRESCALER);

  ADCSRA |= (1 << ADSC);  // start the FIRST conversion; hardware repeats forever after this
}

void loop() {
  #if ADC_RESOLUTION == 8        // Just read whatever the latest completed value is -- always up to date
  uint8_t value = ADCH; 
  #else
  uint16_t value = ADC;
  #endif

  Serial.println(value);
}