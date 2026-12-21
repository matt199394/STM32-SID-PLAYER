
#ifdef LCD_SSD1306
/*
  #include <Adafruit_BusIO_Register.h>
  #include <Adafruit_I2CDevice.h>                           // install from library manager or from: https://github.com/adafruit/Adafruit_BusIO
  #include <Adafruit_GFX.h>                                // download from library manager or from  https://github.com/adafruit/Adafruit-GFX-Library
  #include <Adafruit_SSD1306.h>                            // download from library manager or from  https://github.com/adafruit/Adafruit_SSD1306
*/
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>



//#define OLED_RESET 4
//Adafruit_SSD1306 display(OLED_RESET);

// OLED   -  STM32F103C8
//  SCK   -  PB6
//  SCL   -  PB7

#define SCREEN_WIDTH 128 // OLED display width, in pixels
#define SCREEN_HEIGHT 64 // OLED display height, in pixels

// Declaration for an SSD1306 display connected to I2C (SDA, SCL pins)
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

#define LCD_TEXT_COLS 21      // 128 px / 6 px per carattere (testo size 1)
#define LCD_BROWSER_ROWS 7    // 7 righe sotto la riga del percorso

// Copia il testo troncandolo se supera la larghezza del display
void LCD_truncate_text(const char *src, char *dst, uint8_t max_cols) {
  if (src == NULL) src = "";
  size_t len = strlen(src);
  if (len <= max_cols) {
    strcpy(dst, src);
  }
  else if (max_cols > 2) {
    memcpy(dst, src, max_cols - 2);
    dst[max_cols - 2] = '.';
    dst[max_cols - 1] = '.';
    dst[max_cols] = 0;
  }
  else if (max_cols == 2) {
    dst[0] = '.'; dst[1] = '.'; dst[2] = 0;
  }
  else if (max_cols == 1) {
    dst[0] = '.'; dst[1] = 0;
  }
  else {
    dst[0] = 0;
  }
}

void LCD_print_info_row(uint8_t row, const char *text) {
  char line[LCD_TEXT_COLS + 1];
  LCD_truncate_text(text, line, LCD_TEXT_COLS);
  display.setCursor(0, row * 8);
  display.print(line);
}

// Stato dello scroll orizzontale (marquee) per info SID e browser
uint16_t info_marquee_pos[8] = {0};
uint8_t info_marquee_tick = 0;
uint32_t info_marquee_time = 0;
uint16_t browser_marquee_pos[8] = {0};
uint8_t browser_marquee_tick = 0;
uint32_t browser_marquee_time = 0;

// Disegna una riga; se il testo supera LCD_TEXT_COLS lo fa scorrere
void LCD_draw_marquee_row(uint8_t row, const char *text, uint16_t pos, bool selected) {
  char line[LCD_TEXT_COLS + 1];
  size_t len = strlen(text);

  if (len <= LCD_TEXT_COLS) {
    strcpy(line, text);
  }
  else {
    const uint16_t gap = 3;
    uint16_t cycle = uint16_t(len) + gap;
    uint16_t start = pos % cycle;
    for (uint8_t i = 0; i < LCD_TEXT_COLS; i++) {
      uint16_t idx = start + i;
      if (idx >= cycle) idx -= cycle;
      line[i] = (idx < len) ? text[idx] : ' ';
    }
    line[LCD_TEXT_COLS] = 0;
  }

  int16_t y = int16_t(row) * 8;
  display.setTextSize(1);
  if (selected) {
    display.fillRect(0, y, SCREEN_WIDTH, 8, SSD1306_WHITE);
    display.setTextColor(SSD1306_BLACK, SSD1306_WHITE);
  }
  else {
    display.fillRect(0, y, SCREEN_WIDTH, 8, SSD1306_BLACK);
    display.setTextColor(SSD1306_WHITE, SSD1306_BLACK);
  }
  display.setCursor(0, y);
  display.print(line);
}


void LCD_SSD1306_init() { // Called from z_SetupLoop

  //  display.begin(SSD1306_SWITCHCAPVCC, 0x3C);  // initialize with the I2C addr 0x3D (for the 128x64)

  // SSD1306_SWITCHCAPVCC = generate display voltage from 3.3V internally
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) { // Address 0x3C for 128x32
    debugPrintTXTln("ERROR3 - SSD1306 allocation failed");
    for (;;); // Don't proceed, loop forever
  }

  // Clear the buffer.
  display.clearDisplay();
  // text display tests
  display.setTextSize(2);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 24);
  // display.invertDisplay(true);
  display.setRotation(2);
  display.println("SIDPlayer");

  display.display(); // actually display all of the above
  delay(1000); // Pause for 2 seconds

}

void LCD_get_info_row(uint8_t row, char *raw, size_t raw_size) {
  raw[0] = 0;
  switch (row) {
    case 0:
      strncpy(raw, SIDinfo_name, raw_size - 1);
      raw[raw_size - 1] = 0;
      break;
    case 1:
      snprintf(raw, raw_size, "by %s", SIDinfo_author);
      break;
    case 2:
      snprintf(raw, raw_size, "Rel: %s", SIDinfo_released);
      break;
    case 3:
      snprintf(raw, raw_size, "Model: %s", SIDinfo_MODEL);
      break;
    case 4:
      snprintf(raw, raw_size, "Video: %s", SIDinfo_VIDEO);
      break;
    case 5:
      snprintf(raw, raw_size, "Clock: %s", SIDinfo_CLOCK);
      break;
    case 6:
      if (SID_number_of_tunes > 1) {
        snprintf(raw, raw_size, "Tune: %u/%u  <>",
                 (unsigned)SID_current_tune, (unsigned)SID_number_of_tunes);
      }
      else {
        snprintf(raw, raw_size, "Tune: %u/%u",
                 (unsigned)SID_current_tune, (unsigned)SID_number_of_tunes);
      }
      break;
    case 7:
      snprintf(raw, raw_size, "RND: %s  %s",
               random_mode ? "ON" : "OFF", SIDinfo_filetype);
      break;
  }
}

void LCD_SSD1306_info()  { // info sul SID in riproduzione
  char raw[64];

  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE, SSD1306_BLACK);
  display.clearDisplay();

  for (uint8_t r = 0; r < 8; r++) {
    LCD_get_info_row(r, raw, sizeof(raw));
    info_marquee_pos[r] = 0;
    LCD_draw_marquee_row(r, raw, 0, false);
  }
  info_marquee_time = millis();
  display.display();
}

void LCD_SSD1306_info_scroll_update() {
  if (vu_mode > 0) return;
  uint32_t now = millis();
  if ((now - info_marquee_time) < 80) return;
  info_marquee_time = now;

  char raw[64];
  for (uint8_t attempts = 0; attempts < 8; attempts++) {
    uint8_t r = info_marquee_tick;
    info_marquee_tick = (info_marquee_tick + 1) & 0x07;
    LCD_get_info_row(r, raw, sizeof(raw));
    if (strlen(raw) > LCD_TEXT_COLS) {
      info_marquee_pos[r]++;
      LCD_draw_marquee_row(r, raw, info_marquee_pos[r], false);
      LCD_send_page(7 - r);
      break;
    }
  }
}

void LCD_SSD1306_hard_info()  { // called from 70_SIDinfo.ino

  display.setTextSize(1);
  display.setTextColor(WHITE);
  display.setCursor(0, 0);
  display.clearDisplay();
  //display.println(">");
  //    display.println(SID_DIR_name);
  //display.print("Author:");
  display.print("STM32 clock: ");
  display.print(uint32_t(F_CPU / 1000000));  
  display.println(" MHz ");
  display.print("\n");
  display.print("6510 CPU: ");
  display.print(emulate_cpu_speed);
  display.println("%");
  display.print("Samplerate:");
  display.print(uint32_t(1000000 / multiplier));
  display.println("Hz");
  display.print("PWM freq:");
  display.print(uint32_t( (1000000 / period) / 1000));
  display.print("KHz");
  
  display.display();

  delay(3000);
}


//////////////////////////////////////////////////////////////////////////////////////////
// Browser cartelle/file SID
//////////////////////////////////////////////////////////////////////////////////////////

void LCD_get_browser_row(uint8_t row, char *raw, size_t raw_size, bool *selected) {
  raw[0] = 0;
  *selected = false;

  if (row == 0) {
    strncpy(raw, browser_path, raw_size - 1);
    raw[raw_size - 1] = 0;
    return;
  }

  if (browser_entry_count == 0) {
    if (row == 1) strcpy(raw, "(vuota)");
    return;
  }

  int16_t idx = int16_t(browser_scroll + row - 1);
  if (idx < 0 || idx >= int16_t(browser_entry_count)) return;

  *selected = (idx == browser_selected);

  if (browserEntries[idx].isDir) {
    if (strcmp(browserEntries[idx].name, "..") == 0) {
      strcpy(raw, "..");
    }
    else {
      snprintf(raw, raw_size, "%s/", browserEntries[idx].name);
    }
  }
  else {
    strncpy(raw, browserEntries[idx].name, raw_size - 1);
    raw[raw_size - 1] = 0;
  }
}

void LCD_SSD1306_browser() {
  char raw[BROWSER_NAME_LEN + 2];
  bool selected;

  // Mantieni la selezione visibile nella finestra di 7 righe
  if (browser_selected < browser_scroll) {
    browser_scroll = browser_selected;
  }
  if (browser_selected >= (browser_scroll + LCD_BROWSER_ROWS)) {
    browser_scroll = browser_selected - LCD_BROWSER_ROWS + 1;
  }
  if (browser_scroll < 0) browser_scroll = 0;
  if (browser_entry_count <= LCD_BROWSER_ROWS) {
    browser_scroll = 0;
  }
  else if (browser_scroll > int16_t(browser_entry_count - LCD_BROWSER_ROWS)) {
    browser_scroll = int16_t(browser_entry_count - LCD_BROWSER_ROWS);
  }

  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE, SSD1306_BLACK);

  for (uint8_t row = 0; row < 8; row++) {
    LCD_get_browser_row(row, raw, sizeof(raw), &selected);
    browser_marquee_pos[row] = 0;
    LCD_draw_marquee_row(row, raw, 0, selected);
  }

  browser_marquee_time = millis();
  display.display();
  browser_dirty = false;
}

void LCD_SSD1306_browser_scroll_update() {
  if (!browser_open || browser_dirty || settings_open || volume_menu_open) return;

  uint32_t now = millis();
  if ((now - browser_marquee_time) < 80) return;
  browser_marquee_time = now;

  char raw[BROWSER_NAME_LEN + 2];
  bool selected;
  for (uint8_t attempts = 0; attempts < 8; attempts++) {
    uint8_t r = browser_marquee_tick;
    browser_marquee_tick = (browser_marquee_tick + 1) & 0x07;
    LCD_get_browser_row(r, raw, sizeof(raw), &selected);
    if (strlen(raw) > LCD_TEXT_COLS) {
      browser_marquee_pos[r]++;
      LCD_draw_marquee_row(r, raw, browser_marquee_pos[r], selected);
      LCD_send_page(7 - r);
      break;
    }
  }
}

//////////////////////////////////////////////////////////////////////////////////////////
// VU meter per voce SID
//////////////////////////////////////////////////////////////////////////////////////////

void LCD_vu_draw_bars() {
  const uint8_t levels[3] = {vu_level_1, vu_level_2, vu_level_3};
  for (uint8_t v = 0; v < 3; v++) {
    int16_t y = 16 + v * 16;
    uint8_t lit = uint8_t((uint16_t(levels[v]) * 14 + 50) / 100);
    for (uint8_t i = 0; i < 14; i++) {
      uint16_t color = (i < lit) ? SSD1306_WHITE : SSD1306_BLACK;
      display.fillRect(16 + i * 8, y, 6, 8, color);
    }
  }
}

void LCD_send_page(uint8_t page) {
  uint8_t *buf = display.getBuffer();

  Wire.setClock(400000);
  Wire.beginTransmission(0x3C);
  Wire.write((uint8_t)0x00);
  Wire.write((uint8_t)0x21);       // column address
  Wire.write((uint8_t)0x00);
  Wire.write((uint8_t)(SCREEN_WIDTH - 1));
  Wire.write((uint8_t)0x22);       // page address
  Wire.write(page);
  Wire.write(page);
  Wire.endTransmission();

  uint8_t x = 0;
  while (x < SCREEN_WIDTH) {
    uint8_t chunk = (SCREEN_WIDTH - x > 30) ? 30 : (SCREEN_WIDTH - x);
    Wire.beginTransmission(0x3C);
    Wire.write((uint8_t)0x40);
    for (uint8_t i = 0; i < chunk; i++) {
      Wire.write(buf[page * SCREEN_WIDTH + x + i]);
    }
    Wire.endTransmission();
    x += chunk;
  }
  Wire.setClock(100000);
}

void LCD_SSD1306_vu_full() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE, SSD1306_BLACK);

  display.setCursor(0, 16);
  display.print("V1");
  display.setCursor(0, 32);
  display.print("V2");
  display.setCursor(0, 48);
  display.print("V3");

  LCD_vu_draw_bars();
  display.display();
}

void LCD_SSD1306_vu_update() {
  LCD_vu_draw_bars();
  // Con rotation=2: y logico 16/32/48 -> pagine fisiche 5/3/1
  LCD_send_page(5);
  LCD_send_page(3);
  LCD_send_page(1);
}

void LCD_SSD1306_refresh_info() {
  if (vu_mode > 0) {
    LCD_SSD1306_vu_full();
  }
  else {
    LCD_SSD1306_info();
    display.display();
  }
}

void LCD_SSD1306_volume() {
  char raw[16];

  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE, SSD1306_BLACK);
  LCD_print_info_row(0, "Output Volume");

  display.setTextSize(3);
  display.setTextColor(SSD1306_WHITE, SSD1306_BLACK);
  snprintf(raw, sizeof(raw), "%u%%", (unsigned)output_volume);
  display.setCursor(0, 20);
  display.print(raw);

  // Barra volume
  display.drawRect(0, 50, SCREEN_WIDTH, 10, SSD1306_WHITE);
  uint16_t bar_width = (uint16_t(output_volume) * (SCREEN_WIDTH - 4)) / 100;
  display.fillRect(2, 52, bar_width, 6, SSD1306_WHITE);

  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE, SSD1306_BLACK);
  if (browser_open) {
    LCD_print_info_row(7, "Rotate: vol Press: back");
  }
  else {
    LCD_print_info_row(7, "Rotate: volume");
  }

  display.display();
  browser_dirty = false;
}

void LCD_SSD1306_settings() {
  char raw[64];
  char line[LCD_TEXT_COLS + 1];

  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE, SSD1306_BLACK);

  LCD_print_info_row(0, "SID Emulator Settings");

  for (uint8_t i = 0; i < SETTINGS_ITEM_COUNT; i++) {
    raw[0] = 0;
    switch (i) {
      case SETTINGS_ITEM_FILTER:
        snprintf(raw, sizeof(raw), "Filter: %s", filter_enabled ? "ON" : "OFF");
        break;
      case SETTINGS_ITEM_FREQ:
        snprintf(raw, sizeof(raw), "Freq: %u Hz", (unsigned)filter_frequency);
        break;
      case SETTINGS_ITEM_SENS:
        snprintf(raw, sizeof(raw), "Sens: %u", (unsigned)filter_sensitivity);
        break;
      case SETTINGS_ITEM_BACK:
        strcpy(raw, "Back");
        break;
    }

    LCD_truncate_text(raw, line, LCD_TEXT_COLS);
    int16_t y = (i + 1) * 8;

    if (i == settings_index) {
      display.fillRect(0, y, SCREEN_WIDTH, 8, SSD1306_WHITE);
      display.setTextColor(SSD1306_BLACK, SSD1306_WHITE);
    }
    else {
      display.setTextColor(SSD1306_WHITE, SSD1306_BLACK);
    }
    display.setCursor(0, y);
    display.print(line);
  }

  display.setTextColor(SSD1306_WHITE, SSD1306_BLACK);
  LCD_print_info_row(6, settings_edit ? "Rotate: change value" : "Rotate: select item");
  LCD_print_info_row(7, settings_edit ? "Press: confirm" : "Press: edit/back");

  display.display();
  browser_dirty = false;
}


#endif
