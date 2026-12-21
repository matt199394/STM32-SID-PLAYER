
#ifdef ROTARY_ENCODER

// Decodifica completa della quadratura: incrementa di 1 solo sulle
// transizioni valide, ignorando rimbalzi e transizioni impossibili.
void irq_rotary() {
  static const int8_t rotTable[16] = {
     0, -1,  1,  0,
     1,  0,  0, -1,
    -1,  0,  0,  1,
     0,  1, -1,  0
  };

  uint8_t newState = (digitalRead(pinA) << 1) | digitalRead(pinB);
  if (newState != rotary_state) {
    int8_t step = rotTable[(rotary_state << 2) | newState];
    if (step != 0) {
      encoder_delta += step;
    }
    rotary_state = newState;
  }
}

// Richiede il cambio subtune (manuale) al loader
void request_subtune_change(int8_t direction) {
  if (SID_number_of_tunes <= 1) return;

  mode_play_ON = true;
  tune_play_counter = 0;
  tune_mode = (direction > 0) ? 0 : 1;
  manual_tune_change = true;
  change_tune = true;
  player = false;
}

void check_rotary() {
  int16_t delta = 0;

  // Leggi e azzera il contatore in modo atomico rispetto all'ISR
  noInterrupts();
  delta = encoder_delta;
  encoder_delta = 0;
  interrupts();

  if (delta != 0) {
    if (!browser_open) encoderClickPending = false;

    if (volume_menu_open) {
      // Schermata [Volume] del browser: regola il volume di uscita
      encoder_accum += (delta * ROTARY_DIRECTION);
      while (encoder_accum >= ROTARY_STEPS_PER_CLICK) {
        volumeChange(1);
        browser_dirty = true;
        encoder_accum -= ROTARY_STEPS_PER_CLICK;
      }
      while (encoder_accum <= -ROTARY_STEPS_PER_CLICK) {
        volumeChange(-1);
        browser_dirty = true;
        encoder_accum += ROTARY_STEPS_PER_CLICK;
      }
    }
    else if (settings_open) {
      // Menu impostazioni: seleziona voce o modifica il valore
      encoder_accum += (delta * ROTARY_DIRECTION);
      while (encoder_accum >= ROTARY_STEPS_PER_CLICK) {
        settingsMove(1);
        encoder_accum -= ROTARY_STEPS_PER_CLICK;
      }
      while (encoder_accum <= -ROTARY_STEPS_PER_CLICK) {
        settingsMove(-1);
        encoder_accum += ROTARY_STEPS_PER_CLICK;
      }
    }
    else if (browser_open) {
      // Navigazione nel browser: un click completo = 4 transizioni di quadratura
      encoder_accum += (delta * ROTARY_DIRECTION);
      while (encoder_accum >= ROTARY_STEPS_PER_CLICK) {
        browserMoveSelection(1);
        encoder_accum -= ROTARY_STEPS_PER_CLICK;
      }
      while (encoder_accum <= -ROTARY_STEPS_PER_CLICK) {
        browserMoveSelection(-1);
        encoder_accum += ROTARY_STEPS_PER_CLICK;
      }
    }
    else if (SID_number_of_tunes > 1) {
      // In riproduzione: il rotary cambia subtune avanti/indietro
      encoder_accum += (delta * ROTARY_DIRECTION);
      while (encoder_accum >= ROTARY_STEPS_PER_CLICK) {
        request_subtune_change(1);
        encoder_accum -= ROTARY_STEPS_PER_CLICK;
      }
      while (encoder_accum <= -ROTARY_STEPS_PER_CLICK) {
        request_subtune_change(-1);
        encoder_accum += ROTARY_STEPS_PER_CLICK;
      }
    }
    else {
      // SID senza subtune: il rotary passa al SID successivo/precedente
      encoder_accum += (delta * ROTARY_DIRECTION);
      while (encoder_accum >= ROTARY_STEPS_PER_CLICK) {
        requestAdjacentSid(1);
        encoder_accum -= ROTARY_STEPS_PER_CLICK;
      }
      while (encoder_accum <= -ROTARY_STEPS_PER_CLICK) {
        requestAdjacentSid(-1);
        encoder_accum += ROTARY_STEPS_PER_CLICK;
      }
    }
  }

  // Pulsante con debounce non bloccante (nessun delay):
  // - click breve: apre il browser / conferma nel browser
  // - pressione lunga (700 ms) fuori dal browser: attiva/disattiva RND
  bool rawPressed = (digitalRead(buttonPin) == LOW);
  uint32_t now = millis();
  if (rawPressed != encoderButtonLast) {
    encoderButtonLast = rawPressed;
    encoderButtonTime = now;
  }

  if ((now - encoderButtonTime) >= 10) {
    if (encoderButtonLast) {
      // Fronte di pressione stabile
      if (!encoderButtonDown) {
        encoderButtonDown = true;
        encoderButtonHandled = false;
        encoderButtonLong = false;

        if (browser_open) {
          encoderButtonHandled = true;
          encoder_accum = 0;
          if (volume_menu_open) {
            volumeMenuButtonAction();
          }
          else if (settings_open) {
            settingsButtonAction();
          }
          else {
            browserActivateSelected();
          }
        }
      }

      // Pressione lunga (solo fuori dal browser): attiva/disattiva RND
      if (!browser_open && !encoderButtonHandled && (now - encoderButtonTime) >= 700) {
        encoderButtonHandled = true;
        encoderButtonLong = true;
        encoder_accum = 0;
        toggle_random_mode();
      }
    }
    else {
      // Fronte di rilascio stabile
      if (encoderButtonDown) {
        encoderButtonDown = false;

        if (!encoderButtonHandled && !browser_open) {
          encoder_accum = 0;

          if (encoderClickPending && (now - encoderClickTime) <= 350) {
            // Doppio click: attiva/disattiva i VU meter delle tre voci
            encoderClickPending = false;
            cycleVuMode();
          }
          else {
            // Primo click: attende un eventuale secondo click
            encoderClickPending = true;
            encoderClickTime = now;
          }
        }
        else {
          encoderClickPending = false;
        }
        encoderButtonHandled = false;
        encoderButtonLong = false;
      }
    }
  }

  if (browser_open && browser_dirty) {
    #ifdef LCD_SSD1306
    if (volume_menu_open) {
      LCD_SSD1306_volume();
    }
    else if (settings_open) {
      LCD_SSD1306_settings();
    }
    else {
      LCD_SSD1306_browser();
    }
    #else
    browser_dirty = false;
    #endif
  }

  #ifdef LCD_SSD1306
  if (browser_open && !settings_open && !volume_menu_open) {
    LCD_SSD1306_browser_scroll_update();
  }
  #endif

  // Click singolo: dopo la finestra del doppio click apre il browser
  if (!browser_open && encoderClickPending && (millis() - encoderClickTime) > 350) {
    encoderClickPending = false;
    browserOpenAtCurrent();
  }

  // Ripristina la schermata info/VU dopo la regolazione volume in playback
  if (!browser_open && volume_overlay && (millis() - volume_overlay_time >= 1200)) {
    volume_overlay = false;
    #ifdef LCD_SSD1306
    LCD_SSD1306_refresh_info();
    #endif
  }
}

#endif
