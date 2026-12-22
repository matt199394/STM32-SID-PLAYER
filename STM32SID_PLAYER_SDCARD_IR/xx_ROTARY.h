#ifdef ROTARY_ENCODER

// Modulo quadrature encoder
#define ROTARY_STEPS_PER_CLICK 4   // 4 transizioni di quadratura per detent
#define ROTARY_DIRECTION 1         // mettere -1 se il senso di rotazione e' invertito
#define ROTARY_MULTI_CLICK_MS 450  // finestra per distinguere 1/2/3 click ravvicinati
volatile int16_t encoder_delta = 0;
volatile uint8_t rotary_state = 0;
int16_t encoder_accum = 0;

// Pulsante del rotary encoder (active LOW, INPUT_PULLUP)
bool encoderButtonLast = false;        // true = premuto
uint32_t encoderButtonTime = 0;
bool encoderButtonHandled = false;
bool encoderButtonLong = false;
bool encoderButtonDown = false;
uint32_t encoderClickTime = 0;
bool encoderClickPending = false;
uint8_t encoderClickCount = 0;

void irq_rotary();
void check_rotary();

#endif
