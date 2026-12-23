

// name z_ so Arduino IDE will have this ino file loaded last, after all other definitions and voids
#ifdef USE_SERIAL1
HardwareSerial Serial1(PA10, PA9);
#endif


///////////////////////////////////////////////////////////////////////////////////////////////////////
//
// setup
//
///////////////////////////////////////////////////////////////////////////////////////////////////////
void setup() {
  // put your setup code here, to run once:

  SystemClock_Config();
  AllocateRAM();                     // in 02_ram.ino     // allocate available memory (max 65535), leave 2048 bytes for locals
  debugInit ();                      // in 90_debug.ino
  randomSeed(micros());              // seme per la modalita' casuale

  initSD ();                         // in 10_SD.ino
  testROOT ();                       // in 10_SD.ino
  
  #ifdef LCD_SSD1306
  LCD_SSD1306_init();
  #endif
  // DeleteSettings(); // testing or lock-up


  tune_mode       = 0;                          // tune mode   : 0-> next ; 1-> previous
  file_mode       = 0;                          // file mode   : 0-> next ; 1-> previous
  folder_mode     = 0;                          // folder mode : 0-> next ; 1-> previous
  change_tune     = false;                      //
  change_file     = false;                      // file/folder number loaded from SdCard
  change_folder   = false;                      //
  count_sids      = false;                      //
  load_sid        = false;                      // load current_file/current_folder tune
  mode_play_ON    = true;                       // enable it in case it was off (for pause ON/OFF)
  player          = false;                      // true: play sids, check buttons  , false: check change_tune/file/folder/load_sid


  // read period/multiplier/current_file/current_folder from SdCard
  if (ReadSettings()) {                           // in 10_SD.ino
    debugPrintTXTln("reading settings OK ");

    bool loaded_from_settings = false;
    if (current_sid_path[0] != 0) {
      loaded_from_settings = SD_LOAD_PATH(current_sid_path);
    }
    else {
      loaded_from_settings = SD_LOAD();
    }

    if (loaded_from_settings) {                         // load sid file
      // everything else was set in SD_LOAD
      player = true;
      infoSID(); // print out info on any output that is defined
      #ifdef LCD_SSD1306
      LCD_SSD1306_info();
      #endif
      instructions = 0; // reset JAM counter when finished loading
      tune_play_counter = 0; // reset tune counter
      mode_play_ON    = true;                       // enable it in case it was off
    }
    else { // fail to load file from settings, load first sid, do the autonconfig, autonconfig multiplier

      debugPrintTXTln("reading settings failed ");
      LoadFirstSID ();                   // in 10_SD.ino
      CPU_test();                        // benchmark 6502 emulator timing
      autoconfigMultiplier();            // benchmark SID emulator timing, set multiplier
    }
  }
  else                                            // no settings file loaded, do the autoconfig
  { //                                               NOTE: first creation of a settings file might take some time, around 15 seconds
    debugPrintTXTln("reading settings failed ");

    LoadFirstSID ();                   // in 10_SD.ino
    CPU_test();                        // benchmark 6502 emulator timing
    autoconfigMultiplier();            // benchmark SID emulator timing, set multiplier

    WriteSettings (period, multiplier , current_file, current_folder, total_sid_files);     // in 10_SD.ino
  }

  // Calcola sempre la velocita' percentuale del 6510 per la schermata iniziale
  CPU_test();

  // multiplier = 24; // override autoconfig (samplerate = 1.000.000,00 / multiplier )
  // period = 4; // pwm width in ?S, override autonconfig
  // Applica le impostazioni del filtro (default o caricate dal file settings)
  applyFilterSettings();

  debugPrintTXT(" period: ");  debugPrintNUMBER(period);  debugPrintTXT(" multiplier: ");  debugPrintNUMBER(multiplier);  debugPrintTXT(" current_file: ");  debugPrintNUMBER(current_file);  debugPrintTXT(" current_folder: ");  debugPrintNUMBER(current_folder);  debugPrintTXT(" total_sid_files: ");  debugPrintNUMBER(total_sid_files);  debugPrintTXTln(" ");

  InitHardware();                    // Setup hardware timers and interrupts

  reset_SID();
  reset6502();
  HELP();
  infoSID();                         // print out info on any output that is defined
  
  #ifdef LCD_SSD1306
  LCD_SSD1306_hard_info();
  LCD_SSD1306_info();
  display.display();
  #endif
  


  /*
    // manual set folder number
    // current_file=0;                            // so it will load 1st file // no need, change_folder will set it to 1st
    current_folder = random(NUMBER_OF_FOLDERS);   // why first random is always the same?
    // current_folder = NUMBER_OF_FOLDERS;        // so it will load 1st folder in the list

    tune_mode = 0;                                // tune mode   : 0-> next ; 1-> previous
    file_mode = 0;                                // file mode   : 0-> next ; 1-> previous
    folder_mode = 0;                              // folder mode : 0-> next ; 1-> previous
    change_tune = false;
    change_file = false;
    change_folder = true;
    count_sids = true;                            // if just switched from loading from folder then count_sids = true
    mode_play_ON = true; // enable it in case it was off
    player = false; // true: play sids, check buttons  , false: check change_tune/file/folder/load_sid
  */

  tune_play_counter = 0;                          // reset tune counter
  instructions = 0;                               // reset JAM 

}


///////////////////////////////////////////////////////////////////////////////////////////////////////
//
// main loop
//
///////////////////////////////////////////////////////////////////////////////////////////////////////


void loop() {
  // put your main code here, to run repeatedly:

  #ifdef ROTARY_ENCODER
  if (browser_open) {
    check_rotary();  // massima reattivita' mentre il browser e' aperto
    return;
  }
  #endif

  if ( player == true ) { // go player

    ///////////////////////////////////////
    // Player loop
    ///////////////////////////////////////

    if (instructions < uint32_t (500000)) { // detect sid init jam, or player's overload
      if (mode_play_ON) {
        exec6502(); // execute 1 instruction
        //Emu_uS = Emu_uS + (ticktable[opcode]); // get emulated uS value
      }
      else {
        MASTER_VOLUME = 0; // pssst
        JSR1003 = 1; // enabled because of buttons read
      }
    }
    else {
      // load next file when jammed
      debugPrintTXTln ("JAMMED          - loading next file ");

      change_file = true;
      player = false;
    }

    if (JSR1003 == 1) { // JSR1003 check
      JSR1003 = 0;


      /////////////////////////////////////////////////
      // IR check (once per frame)
      //
     
      checkIR ();  // in 15_IR.ino

      #ifdef ROTARY_ENCODER
      check_rotary(); // browser, subtune e modalita' casuale
      if (browser_open || !player) return;
      #endif


      // only time when (JSR1003=1 and VIC_irq_request=1) at this point, is when emulated frame is not executed fast enough (Real_us>SID_speed) (tune will play slower, or "streched"). It will trigger JAM if it's constantly on

      if (VIC_irq_request == 0) {
        ///////////////////////////////////////
        //
        // insert code here to be executed once per frame, not longer then few miliseconds execution time
        //
        ///////////////////////////////////////
#ifdef USE_LED_VOICE

if (Gate_bit_1) {
digitalWrite(LED_VOICE_1, HIGH);
} else {
digitalWrite(LED_VOICE_1, LOW);
}

if (Gate_bit_2) {
digitalWrite(LED_VOICE_2, HIGH);
} else {
digitalWrite(LED_VOICE_2, LOW);
}

if (Gate_bit_3) {
digitalWrite(LED_VOICE_3, HIGH);
} else {
digitalWrite(LED_VOICE_3, LOW);
}
#endif

#ifdef LED_BUILTIN
        digitalWrite(LED_BUILTIN, LOW); // Overload status , emulation is not fast enough for current tune speed
#endif

#ifdef LCD_SSD1306
        if (vu_mode > 0 && !volume_overlay) {
          updateVuLevels();
          uint32_t vuNow = millis();
          if ((vuNow - vu_last_update) >= 120) {
            vu_last_update = vuNow;
            LCD_SSD1306_vu_update();
          }
        }
        else if (vu_mode == 0 && !volume_overlay) {
          LCD_SSD1306_info_scroll_update();
        }
#endif


        /////////////////////////////////////////////////


        instructions = 0; // reset instruction. Rather, don't reset instruction number if it's constantly overloaded, so it will trigger JAM

      } // code per frame

      while (VIC_irq_request == 0) {        // wait untill virtual interrupt say it's new frame


      }
#ifdef LED_BUILTIN
      digitalWrite(LED_BUILTIN, HIGH);
#endif


      VIC_irq_request = 0; // reset virtual irq

    } // JSR1003 check

  } // player true

  else  { //  "player" is disabled

    reset_SID(); // mute output while searching and loading sid


    ///////////////////////////////////////
    // Loader
    ///////////////////////////////////////

    // Richiesta SID successivo/precedente tramite rotary (SID senza subtune)
    if (adjacent_sid_request != 0) {
      int8_t dir = adjacent_sid_request;
      adjacent_sid_request = 0;
      change_tune = false;
      change_file = false;
      change_folder = false;
      load_sid = false;
      playAdjacentSid(dir);
    }

    // Richiesta di riproduzione casuale (attivata da long press rotary)
    if (random_request) {
      random_request = false;
      change_tune = false;
      change_file = false;
      change_folder = false;
      load_sid = false;
      randomSelectNext();
    }

    // only one of tune/file/folder/load_sid is enabled at a time
    // only "change_folder" can activate "count_sids"
    // only "change_file" can activate "load_sid"
    //
    ///////////////////////////////////////////////////////////////////////////////////////////
    if (change_tune) {

      change_tune = false;
      bool manual_tune = manual_tune_change;
      manual_tune_change = false;

      switch (tune_mode) {
        case 0: // next

          tune_play_counter = 0; // reset tune time counter (hopefully loading will not be longer then 3 minutes)
          if (manual_tune && SID_current_tune >= SID_number_of_tunes) {
            // Nessun wrap manuale: passa al SID successivo
            adjacent_sid_request = 1;
            break;
          }
          SID_current_tune = SID_current_tune + 1;
          if (SID_current_tune > SID_number_of_tunes) {
            SID_current_tune = 1;
          }
          if (!manual_tune && SID_current_tune == SID_default_tune) { // tune loop finished
            change_file = true;
          }
          else {
            reset_SID();
            set_tune_speed ();
            infoSID();
            #ifdef LCD_SSD1306
            LCD_SSD1306_refresh_info();
            #endif
            reset6502();
            POKE (0x0304, SID_current_tune - 1 ); // player's address for init tune
            player = true;            // set speed and play next tune
          }
          break;
        case 1: // previous
          tune_play_counter = 0; // reset tune time counter (hopefully loading will not be longer then 3 minutes)
          if (manual_tune && SID_current_tune <= 1) {
            // Nessun wrap manuale: passa al SID precedente
            tune_mode = 0;
            adjacent_sid_request = -1;
            break;
          }
          SID_current_tune = SID_current_tune - 1;
          if (SID_current_tune == 0 ) {
            SID_current_tune = SID_number_of_tunes;
          }
          tune_mode = 0; // back to next
          reset_SID();
          set_tune_speed ();
          infoSID();
          #ifdef LCD_SSD1306
          LCD_SSD1306_refresh_info();
          #endif
          reset6502();
          POKE (0x0304, SID_current_tune - 1 ); // player's address for init tune
          player = true;            // set speed and play next tune
          break;
      } // switch tune_mode

    } // if change_tune

    // Overflow subtune manuale: avanza al SID successivo/precedente
    if (adjacent_sid_request != 0) {
      int8_t dir = adjacent_sid_request;
      adjacent_sid_request = 0;
      change_file = false;
      change_folder = false;
      load_sid = false;
      playAdjacentSid(dir);
    }

    ///////////////////////////////////////////////////////////////////////////////////////////

    if (change_file) {

      change_file = false;

      if (random_mode && file_mode == 0) {
        // In modalita' casuale il passaggio al brano successivo sceglie un SID a caso
        randomSelectNext();
      }
      else if (current_sid_path[0] != 0) {
        // Avanza/retrocede nel SID adiacente della directory corrente
        // (evita di saltare a un indice della FOLDER_PLAYLIST HVSC).
        int8_t dir = (file_mode == 1) ? -1 : 1;
        file_mode = 0;
        playAdjacentSid(dir);
      }
      else {
        switch (file_mode) {
          case 0: // next
            //
            if (count_sids) { // count files only on changed folder
              count_sids = false;
              total_sid_files =  SD_Count_Total_SIDs(); // set total_sid_files
            }
            current_file = current_file + 1; // 1 indexed

            if (current_file > total_sid_files) { // last file played, load next folder
              folder_mode = 0; // next folder
              change_folder = true;
            }
            else { // load next file
              load_sid = true;
            }
            break;

          case 1: // previous
            file_mode = 0 ; // reset file mode
            current_file = current_file - 1; // 1 indexed
            if (current_file < 1) { // play again 1st file
              current_file = 1; // 1 indexed
              load_sid = true; // stay on first file
            }
            else { // play previous file
              load_sid = true;
            }
            break;
        } // switch file_mode
      }

    } // if change_file

    ///////////////////////////////////////////////////////////////////////////////////////////
    if (change_folder) {

      change_folder = false;

      switch (folder_mode) {
        case 0: // next
          current_folder = current_folder + 1;
          if (current_folder > (NUMBER_OF_FOLDERS - 1)) {
            current_folder = 0; // zero indexed
          }
          current_file = 0; // load 1st file
          change_file = true;  count_sids = true;
          break;
        case 1: // previous folder
          if (current_folder == 0) { // play last folder if 0
            current_folder = (NUMBER_OF_FOLDERS - 1); // zero indexed
          }
          else {
            current_folder = current_folder - 1;
          }
          folder_mode = 0;  // reset folder mode
          current_file = 0; // load 1st file
          change_file = true; count_sids = true;
          break;
      } // switch folder_mode

    } // if change_folder

    ///////////////////////////////////////////////////////////////////////////////////////////
    if (load_sid == true) {
      debugPrintTXTln ("LOADING...");

      load_sid = false;
      if ((total_sid_files) > 0) {

        if (SD_LOAD()) {
          // everything else was set in SD_LOAD
          CIA_DC05 = 0;
          CIA_DC04 = 0;
          manual_tune_change = false;
          player = true;
          infoSID(); // print out info on any output that is defined
          #ifdef LCD_SSD1306
          LCD_SSD1306_refresh_info();
          #endif
          instructions = 0; // reset JAM counter when finished loading
          tune_play_counter = 0; // reset tune counter
          WriteSettings (period, multiplier , current_file, current_folder, total_sid_files);     // in 10_SD.ino
          settings_dirty = false;
        }
        else { // idiot-proof else. Just load next file, if any
          change_file = true;
        }

      } // > 0
      else { // 0 playable sid files in this directory
        folder_mode = 0; // next folder
        change_folder = true; // next folder
      } // = 0
    } // load_sid

    // Sicurezza: se non c'e' nulla in sospeso e il player e' fermo,
    // apri il browser per non lasciare il dispositivo bloccato senza comandi.
    if (!player && !change_tune && !change_file && !change_folder && !load_sid &&
        adjacent_sid_request == 0 && random_request == 0 && !browser_open) {
      browserOpenAtCurrent();
    }
  } // else player
}     // main loop
