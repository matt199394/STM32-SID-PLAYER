
char SID_filename[128] ; // reserve 128 bytes for file name
char SID_DIR_name [128] ; // reserve 128 bytes for directory path name
char SID_path_filename [256] ; // reserve 256 bytes for full path of file
bool IS_SID_FILE = false; //  for extension check

char settings_filename[] = "STM32 SID PLAYER Settings " __TIME__ " " __DATE__ ".bin";  // settings filename is named per compilation date

int16_t current_folder = 0; // current playing folder from folderlist (0 indexed)
int16_t current_file = 0; // number of currently playing sid file in folder. Valid only when playable sid is found (1 indexed)

uint16_t total_sid_files = 0; // total number of sid files in directory

bool scan_directory = false;
bool count_sids = false;

bool mode_play_ON = true; // true=play, false=pause;


//  folder/file/tune  MODE      :
//                       0 - next (normal)
//                       1 - previous (only with buttons, then it will revert to normal (next)

int16_t folder_mode = 0;
int16_t file_mode = 0;
int16_t tune_mode = 0; //

bool change_folder = 0;
bool change_file = 0;
volatile bool change_tune = 0; // interrupt can change it, must be volatile
volatile bool player = false; // short version of ( change_folder | change_file | change_tune | load_sid ), interrupt can change it, must be volatile

bool load_sid = false; // only change_file can set it
bool sid_loaded = false;

// -----------------------------------------------------------------------------
// SD card browser (cartelle e file .sid)
// -----------------------------------------------------------------------------
#define BROWSER_MAX_ENTRIES 160
#define BROWSER_NAME_LEN 128
#define BROWSER_STATIC_ENTRIES 4  // ".." + [Resume] + [Settings] + [Volume] sempre presenti

struct BrowserEntry {
  char name[BROWSER_NAME_LEN];
  bool isDir;
};

BrowserEntry browserEntries[BROWSER_MAX_ENTRIES];
uint16_t browser_entry_count = 0;
int16_t browser_selected = 0;
int16_t browser_scroll = 0;
char browser_path[256] = "/";
char current_sid_path[256] = "";
bool browser_open = false;
bool browser_dirty = true;

// Cambio subtune manuale (rotary) e modalita' riproduzione casuale
bool manual_tune_change = false;
bool random_mode = false;
bool random_request = false;
int8_t adjacent_sid_request = 0;  // -1 = SID precedente, +1 = successivo

// Impostazioni emulatore modificabili a runtime (menu [Settings])
#define SETTINGS_ITEM_COUNT 4
#define SETTINGS_ITEM_FILTER 0
#define SETTINGS_ITEM_FREQ   1
#define SETTINGS_ITEM_SENS   2
#define SETTINGS_ITEM_BACK   3

bool filter_enabled = true;
uint16_t filter_frequency = FILTER_FREQUENCY;
uint8_t filter_sensitivity = FILTER_SENSITIVITY;
uint8_t output_volume = 100;
bool settings_open = false;
uint8_t settings_index = SETTINGS_ITEM_FILTER;
bool settings_edit = false;
bool volume_menu_open = false;
bool settings_dirty = false;
bool volume_overlay = false;
uint32_t volume_overlay_time = 0;

// VU meter per le tre voci SID (0=off, 1=acceso)
volatile uint8_t vu_mode = 0;
volatile uint32_t vu_acc_1 = 0;
volatile uint32_t vu_acc_2 = 0;
volatile uint32_t vu_acc_3 = 0;
volatile uint32_t vu_cnt_1 = 0;
volatile uint32_t vu_cnt_2 = 0;
volatile uint32_t vu_cnt_3 = 0;
uint8_t vu_level_1 = 0;
uint8_t vu_level_2 = 0;
uint8_t vu_level_3 = 0;
uint32_t vu_last_update = 0;

//static SPIClass mySPI2(PB15, PB14, PB13, CS_SDCARD);
//#define SD2_CONFIG SdSpiConfig(CS_SDCARD, DEDICATED_SPI, SD_SCK_MHZ(18), &mySPI2)

SdFat sd;
SdFile folder;
SdFile sidfile;

uint8_t SDdata[10] ;

//////////////////////////////////////////////////////////////////////////////////////////

// delete settings file from SdCard
void DeleteSettings() {
  if (!sd.remove(settings_filename) ) {
    debugPrintTXTln("settings remove failed");
  }
  else {
    debugPrintTXTln("settings file removed");
  }
}
//////////////////////////////////////////////////////////////////////////////////////////

// read settings file from SdCard ( period, multiplier, current_file, current_folder, total_sid_files in 16bit little endian format )
bool ReadSettings () {
  bool return_b = false;
  if (sd.exists(settings_filename)) {

    debugPrintTXTln("settings file found");
    if (sidfile.open(settings_filename, O_READ )) {

      debugPrintTXTln("settings file opened for reading");

      sidfile.seekSet( 0 );

      SDdata[0] = uint8_t (sidfile.read());
      SDdata[1] = uint8_t (sidfile.read());
      SDdata[2] = uint8_t (sidfile.read());
      SDdata[3] = uint8_t (sidfile.read());
      SDdata[4] = uint8_t (sidfile.read());
      SDdata[5] = uint8_t (sidfile.read());
      SDdata[6] = uint8_t (sidfile.read());
      SDdata[7] = uint8_t (sidfile.read());
      SDdata[8] = uint8_t (sidfile.read());
      SDdata[9] = uint8_t (sidfile.read());

      period          = uint32_t ( uint32_t(SDdata[0]) | uint32_t(SDdata[1] << 8));
      multiplier      = uint32_t ( uint32_t(SDdata[2]) | uint32_t(SDdata[3] << 8));
      current_file    = uint32_t ( uint32_t(SDdata[4]) | uint32_t(SDdata[5] << 8));
      current_folder  = uint32_t ( uint32_t(SDdata[6]) | uint32_t(SDdata[7] << 8));
      total_sid_files = uint32_t ( uint32_t(SDdata[8]) | uint32_t(SDdata[9] << 8));

      // Percorso dell'ultimo SID (formato esteso, compatibile con i vecchi settings)
      current_sid_path[0] = 0;
      uint32_t settings_pos = 10;
      if (sidfile.fileSize() > 10) {
        uint8_t path_len = uint8_t(sidfile.read());
        settings_pos = 11 + uint32_t(path_len);
        if (path_len > 0 && path_len < sizeof(current_sid_path)) {
          for (uint16_t i = 0; i < path_len; i++) {
            current_sid_path[i] = char(sidfile.read());
          }
          current_sid_path[path_len] = 0;
        }
      }

      // Impostazioni emulatore (facoltative per compatibilita' con settings vecchi)
      if (sidfile.fileSize() >= settings_pos + 5) {
        sidfile.seekSet(settings_pos);
        filter_enabled = (sidfile.read() != 0);
        uint8_t f_lo = uint8_t(sidfile.read());
        uint8_t f_hi = uint8_t(sidfile.read());
        filter_frequency = uint16_t(f_lo) | (uint16_t(f_hi) << 8);
        filter_sensitivity = uint8_t(sidfile.read());
        output_volume = uint8_t(sidfile.read());
        if (filter_sensitivity == 0) filter_sensitivity = FILTER_SENSITIVITY;
        if (filter_frequency < 2000) filter_frequency = 2000;
        if (filter_frequency > 18000) filter_frequency = 18000;
        if (output_volume > 100) output_volume = 100;
      }

      debugPrintTXTln("settings loaded");

      sidfile.close();

      return_b = true;

    }

  }

  return return_b;
}
//////////////////////////////////////////////////////////////////////////////////////////

// write settings file to root of SdCard ( period, multiplier, current_file, current_folder in 16bit little endian format )


void WriteSettings (uint32_t p, uint32_t m , uint32_t fl, uint32_t fd, uint32_t ts) {
  if (!sd.exists(settings_filename)) {
    debugPrintTXTln("reading settings failed, file don't exists");
    if (sidfile.open(settings_filename, O_RDWR | O_CREAT)) { //  If O_CREAT and O_EXCL are set, open() shall fail if the file exists.


      debugPrintTXTln("file creating , please wait");
      sidfile.close();
      debugPrintTXTln("file created ");
    }
  }
  if (sidfile.open(settings_filename, O_RDWR)) { //  If O_CREAT and O_EXCL are set, open() shall fail if the file exists.
    //debugPrintTXTln("file is created and opened for writing");
    SDdata[0] = uint8_t (p & 0xff);
    SDdata[1] = uint8_t ((p & 0xff00) >> 8);
    SDdata[2] = uint8_t (m & 0xff);
    SDdata[3] = uint8_t ((m & 0xff00) >> 8);
    SDdata[4] = uint8_t (fl & 0xff);
    SDdata[5] = uint8_t ((fl & 0xff00) >> 8);
    SDdata[6] = uint8_t (fd & 0xff);
    SDdata[7] = uint8_t ((fd & 0xff00) >> 8);
    SDdata[8] = uint8_t (ts & 0xff);
    SDdata[9] = uint8_t ((ts & 0xff00) >> 8);
    sidfile.seekSet( 0 );
    sidfile.write(uint8_t(SDdata[0]));
    sidfile.write(uint8_t(SDdata[1]));
    sidfile.write(uint8_t(SDdata[2]));
    sidfile.write(uint8_t(SDdata[3]));
    sidfile.write(uint8_t(SDdata[4]));
    sidfile.write(uint8_t(SDdata[5]));
    sidfile.write(uint8_t(SDdata[6]));
    sidfile.write(uint8_t(SDdata[7]));
    sidfile.write(uint8_t(SDdata[8]));
    sidfile.write(uint8_t(SDdata[9]));

    // Salva anche il percorso completo dell'ultimo SID
    uint8_t path_len = uint8_t(strlen(current_sid_path));
    if (path_len > 254) path_len = 254;
    sidfile.seekSet(10);
    sidfile.write(path_len);
    for (uint16_t i = 0; i < path_len; i++) {
      sidfile.write(uint8_t(current_sid_path[i]));
    }

    // Salva impostazioni emulatore
    sidfile.seekSet(11 + path_len);
    sidfile.write(uint8_t(filter_enabled ? 1 : 0));
    sidfile.write(uint8_t(filter_frequency & 0xff));
    sidfile.write(uint8_t((filter_frequency >> 8) & 0xff));
    sidfile.write(filter_sensitivity);
    sidfile.write(output_volume);

    //debugPrintTXTln("settings saved");
    sidfile.close();
  }
}


//////////////////////////////////////////////////////////////////////////////////////////

void initSD() {

  settings_filename[28] = 0x2d ; // dirty hack to replace : with -
  settings_filename[31] = 0x2d ;
    while (!sd.begin(CS_SDCARD, SD_SCK_MHZ(SD_SPEED))) { // 1Mhz - safest sd card speed
   // while (!sd.begin(SD2_CONFIG)) {
    debugPrintTXTln("ERROR1 - can't open sd card");

    digitalWrite(LED_BUILTIN, HIGH);
    delay(500);
    digitalWrite(LED_BUILTIN, LOW);
    delay(500);
    // stop if can't open sd card
  }

  debugPrintTXTln("OK1 - SD started");

  //delay(1000);

}

/////////////////////////////////////////////////////////////////////////

void testROOT () {


  while (!folder.open("/")) {// stop if can't open root of sd card
    debugPrintTXTln("ERROR2 -  can't open root folder");

    digitalWrite(LED_BUILTIN, HIGH);
    delay(500);
    digitalWrite(LED_BUILTIN, LOW);
    delay(500);

  }

  debugPrintTXTln("OK2 - Root opened");

  folder.close();

  // delay(1000);

}
//////////////////////////////////////////////////////////////////////////////////////////


void LoadFirstSID() {

  current_folder = 0;
  current_file = 1;

  while (1) { // in a endless search for sids :-)

    total_sid_files = SD_Count_Total_SIDs(); // set total_sid_files


    debugPrintTXT ("Folder:  ");    debugPrintNUMBER (current_folder); debugPrintTXT ("   ");
    debugPrintTXT ("playable sid files "); debugPrintNUMBER (total_sid_files); debugPrintTXTln (" ");


    if (total_sid_files == 0) {// there is no sids in this folder, move along
      current_folder = current_folder + 1;
      current_file = 1;
      if (current_folder > (NUMBER_OF_FOLDERS - 1)) {
        current_folder = 0;
      }

    }
    else  {  // try to load it

      if (SD_LOAD()) { // founded and loaded

        change_tune = false;
        change_folder = false;
        change_file = false;
        player = true;
        load_sid = false;

        break; // abort while(1)
      }
      else { // failed load with this current_file value. continue searching
        current_file = current_file + 1;
        if (current_file > total_sid_files) {
          current_folder = current_folder + 1;
          current_file = 1;
          if (current_folder > (NUMBER_OF_FOLDERS - 1)) {
            current_folder = 0;
          }
        }
      } // failed load with this current_file value. continue searching
    } // try to load it
  } // while
} // LoadFirstSID



//////////////////////////////////////////////////////////////////////////////////////////




uint16_t SD_Count_Total_SIDs() { // set total_sid_files
  debugPrintTXT("Counting playable sids...");
  uint32_t number_of_sids = 0;

  // input: current_folder, current file

  // return: total_sid_files          - number of sid files in directory
  //

  // set name for current directory of FOLDER playlist
  strcpy (SID_DIR_name, "/");                                                  // empty string
  strcat (SID_DIR_name,  HVSC);                                               // add main HVSC path to string
  strcat (SID_DIR_name,  "/");
  strcat (SID_DIR_name,  FOLDER_PLAYLIST[ current_folder ]);                   // add directory name to string

  debugPrintTXT(".");

  if (folder.open(SID_DIR_name)) { // set folder

    PLAYABLE_SID = false; // assume it can't be played
    scan_directory = true;


    while (scan_directory == true) {

      if (sidfile.openNext(&folder, O_RDONLY)) { // keep opening next item in folder

        if (sidfile.isFile()) { // is it a file?

          if (sidfile.getName(SID_filename, 128) ) {};  // get name of the file/folder
          // debugPrintTXTln("");
          // debugPrintTXTln("--------------------------------------------------------");
          strcpy (SID_path_filename, "");                        // empty string
          strcat (SID_path_filename, SID_DIR_name);              // add directory name to string
          strcat (SID_path_filename, SID_filename);             // add filename to string,
          // full path of filename/folder

          if (strcmp(&SID_path_filename[strlen(SID_path_filename) - 4], ".sid") == 0) { // Is it sid file?

            SID_data_size = sidfile.fileSize();            // get size of a file


            //  load header to RAM at $0380 (so it can also be accessed by 6502 code)
            sidfile.seekSet( 0 );
            for (int header = 0; header < 0x7e; header++) {
              POKE (header + 0x0380, sidfile.read());
            }


            PLAYABLE_SID = Compatibility_check(); // set sid's globals (from RAM), true if sid is playble

            if (PLAYABLE_SID) {
              number_of_sids = number_of_sids + 1; // count only playable sids

            } // PLAYABLE_SID

          } // if ".sid"

        } // is it a file

      } // while   sidfile.openNext
      else {
        // end of folder
        scan_directory = false;
      }

      sidfile.close();
    } // while scan directory



  } // folder.open
  else {
    // can't open folder. Wrong name in folder playlist, or SD Card error. either way, return error. It will trigger loading next file, but since total_sid_files is 0, it will trigger loading next folder.
    // PLAYABLE_SID = false;

    // this shouldn't be. it is supposed to always be able to open folder
    // mybe wrong path in directory array list
    // maybe file pathname is longer then array. either way, just load next folder/file
    debugPrintTXTln("");
    debugPrintTXT("opening folder: ");
    debugPrintTXT(SID_DIR_name);
    debugPrintTXTln(" failed");
    debugPrintTXTln("- check your favorite folders list");
    debugPrintTXTln("- check your SD Card  connection");

  }

  folder.close();

  debugPrintNUMBER(number_of_sids); debugPrintTXTln("");

  return number_of_sids;

  // total_sid_files = number_of_sids; // set total_sid_files
}


/////////////////////////////////////////////////////////////////////////////////////////////


bool SD_LOAD () {

  //debugPrintTXTln("LOADING");

  int16_t number_of_sid_files = 0;


  // input: current_folder, current file

  // output: total_sid_files          - number of sid files in directory
  //
  // NOTE:   SID_filename is name of the last sid file in the folder when this function end. Don't use it for SID_info. TODO: Reserve 128 bytes to copy it to new array.



  // set name for current directory of FOLDER playlist
  strcpy (SID_DIR_name, "/");                                                  // empty string
  strcat (SID_DIR_name,  HVSC);                                               // add main HVSC path to string
  strcat (SID_DIR_name,  "/");
  strcat (SID_DIR_name,  FOLDER_PLAYLIST[ current_folder ]);                   // add directory name to string

  sid_loaded = false; // assume it will fail

  if (folder.open(SID_DIR_name)) { // set folder


    scan_directory = true;


    while (scan_directory == true) {

      if (sidfile.openNext(&folder, O_RDONLY)) { // keep opening next item in folder

        if (sidfile.isFile()) { // is it a file?

          if (sidfile.getName(SID_filename, 128) ) {};  // get name of the file/folder
          // debugPrintTXTln("");
          // debugPrintTXTln("--------------------------------------------------------");
          strcpy (SID_path_filename, "");                        // empty string
          strcat (SID_path_filename, SID_DIR_name);              // add directory name to string
          strcat (SID_path_filename, SID_filename);             // add filename to string,
          // full path of filename/folder

          if (strcmp(&SID_path_filename[strlen(SID_path_filename) - 4], ".sid") == 0) { // Is it sid file?

            SID_data_size = sidfile.fileSize();            // get size of a file

            //  load header to RAM at $0380 (so it can also be accessed by 6502 code)
            sidfile.seekSet( 0 );
            for (int header = 0; header < 0x7e; header++) {
              POKE (header + 0x0380, sidfile.read());
            }



            PLAYABLE_SID = Compatibility_check(); // set sid's globals (from RAM), true if sid is playble

            if (PLAYABLE_SID) {


              number_of_sid_files = number_of_sid_files + 1; // count only playable sids


              if (current_file == number_of_sid_files ) { // current file number match, load  and exit

                sid_loaded = true;
                scan_directory = false; // exit loader

                // Ricorda il percorso completo per il resume e per il browser
                strncpy(current_sid_path, SID_path_filename, sizeof(current_sid_path) - 1);
                current_sid_path[sizeof(current_sid_path) - 1] = 0;

                player_setup(); // copy player from ROM to RAM at 0x0300

                // SD_LOAD
                sidfile.seekSet(0x7e );
                for (uint32_t i = 0; i < SID_data_size - 0x7e; i++) { // data start at $7e offset

                  if ( LOW_RAM == true) { // LOW_RAM from Compatibility_check
                    if (i <  uint16_t(RAM_SIZE - 0x0400) ) {
                      POKE (0x400 + i,  sidfile.read()) ; // load sid data to 0x400
                    }
                  }
                  if ( LOW_RAM == false)   {
                    if (i < (RAM_SIZE ) ) {
                      POKE (SID_load_start + i,  sidfile.read() ); // load sid data to original memory location
                    }
                  }
                }

                reset6502();


              }

            } // PLAYABLE_SID



          } // if ".sid"

        } // is it a file

      } // while   sidfile.openNext
      else {
        // end of folder
        scan_directory = false;
      }



      sidfile.close();
    } // while scan directory

    folder.close();

  } // folder.open
  else {
    // can't open folder. Wrong name in folder playlist, or SD Card error. either way, return error. It will trigger loading next file, but since total_sid_files is 0, it will trigger loading next folder.
    // PLAYABLE_SID = false;

    // this shouldn't be. it is supposed to always be able to open folder
    // mybe wrong path in directory array list
    // maybe file pathname is longer then array. either way, just load next folder/file
    debugPrintTXTln("");
    debugPrintTXT("opening folder: ");
    debugPrintTXT(SID_DIR_name);
    debugPrintTXTln(" failed");
    debugPrintTXTln("- check your favorite folders list");
    debugPrintTXTln("- check your SD Card  connection");



  }

  folder.close();
  //delay(1000);
  if (sid_loaded == true) {

    debugPrintTXTln("READY");
    return true;
  }
  else {
    debugPrintTXTln("LOAD ERROR");
    debugPrintTXTln("READY");
    return false;
  }

}

///////////////////////////////////////////////////////////////////////////////////////////
// SD Browser: navigazione cartelle/sottocartelle e file .sid
///////////////////////////////////////////////////////////////////////////////////////////

bool hasSidExtension(const char *name) {
  size_t len = strlen(name);
  if (len < 4) return false;
  char c0 = name[len - 4];
  char c1 = name[len - 3];
  char c2 = name[len - 2];
  char c3 = name[len - 1];
  if (c0 >= 'A' && c0 <= 'Z') c0 += ('a' - 'A');
  if (c1 >= 'A' && c1 <= 'Z') c1 += ('a' - 'A');
  if (c2 >= 'A' && c2 <= 'Z') c2 += ('a' - 'A');
  if (c3 >= 'A' && c3 <= 'Z') c3 += ('a' - 'A');
  return (c0 == '.' && c1 == 's' && c2 == 'i' && c3 == 'd');
}

int browserCompareNames(const char *a, const char *b) {
  while (*a && *b) {
    char ca = *a;
    char cb = *b;
    if (ca >= 'A' && ca <= 'Z') ca += ('a' - 'A');
    if (cb >= 'A' && cb <= 'Z') cb += ('a' - 'A');
    if (ca != cb) return (ca < cb) ? -1 : 1;
    a++;
    b++;
  }
  if (*a == 0 && *b == 0) return 0;
  return (*a == 0) ? -1 : 1;
}

void browserAddEntry(const char *name, bool isDir) {
  if (browser_entry_count >= BROWSER_MAX_ENTRIES) return;
  strncpy(browserEntries[browser_entry_count].name, name, BROWSER_NAME_LEN - 1);
  browserEntries[browser_entry_count].name[BROWSER_NAME_LEN - 1] = 0;
  browserEntries[browser_entry_count].isDir = isDir;
  browser_entry_count++;
}

void browserSortEntries() {
  static BrowserEntry temp;
  int16_t start = BROWSER_STATIC_ENTRIES; // le prime voci sono fisse: ".." e voci speciali
  for (int16_t i = start + 1; i < browser_entry_count; i++) {
    temp = browserEntries[i];
    int16_t j = i - 1;
    while (j >= start && browserCompareNames(browserEntries[j].name, temp.name) > 0) {
      browserEntries[j + 1] = browserEntries[j];
      j--;
    }
    browserEntries[j + 1] = temp;
  }
}

void browserInsertEntryAt(uint16_t pos, const char *name, bool isDir) {
  if (browser_entry_count >= BROWSER_MAX_ENTRIES) return;
  for (uint16_t i = browser_entry_count; i > pos; i--) {
    browserEntries[i] = browserEntries[i - 1];
  }
  strncpy(browserEntries[pos].name, name, BROWSER_NAME_LEN - 1);
  browserEntries[pos].name[BROWSER_NAME_LEN - 1] = 0;
  browserEntries[pos].isDir = isDir;
  browser_entry_count++;
}

void browserJoinPath(const char *dir, const char *name, char *out) {
  if (strcmp(dir, "/") == 0) {
    snprintf(out, 256, "/%s", name);
  }
  else {
    snprintf(out, 256, "%s/%s", dir, name);
  }
}

// Vero solo per le voci che rappresentano un vero file .sid
bool browserEntryIsSid(uint16_t idx) {
  if (idx >= browser_entry_count) return false;
  if (browserEntries[idx].isDir) return false;
  if (browserEntries[idx].name[0] == '[') return false;
  if (strcmp(browserEntries[idx].name, "..") == 0) return false;
  return true;
}

void browserScanDir() {
  browser_entry_count = 0;
  browser_selected = 0;
  browser_scroll = 0;

  // Voci fisse sempre presenti in cima (dopo ".."): riservano gli slot
  // prima della scansione, cosi' restano accessibili in ogni directory.
  // Voce ".." sempre presente: nei sottofolder sale al padre,
  // nella root "/" chiude il browser e riprende il brano corrente.
  browserAddEntry("..", true);
  browserAddEntry("[Resume]", false);
  browserAddEntry("[Settings]", false);
  browserAddEntry("[Volume]", false);

  if (folder.open(browser_path)) {
    while (browser_entry_count < BROWSER_MAX_ENTRIES) {
      if (!sidfile.openNext(&folder, O_RDONLY)) break;

      char entry_name[BROWSER_NAME_LEN];
      entry_name[0] = 0;
      if (sidfile.getName(entry_name, sizeof(entry_name))) {
        if (sidfile.isDir()) {
          if (strcmp(entry_name, ".") != 0 && strcmp(entry_name, "..") != 0) {
            browserAddEntry(entry_name, true);
          }
        }
        else if (sidfile.isFile()) {
          if (hasSidExtension(entry_name)) {
            browserAddEntry(entry_name, false);
          }
        }
      }
      sidfile.close();
    }
    folder.close();
  }
  else {
    debugPrintTXTln("browser: open folder failed");
  }

  browserSortEntries();

  browser_dirty = true;
}

void browserMoveSelection(int delta) {
  if (!browser_open || browser_entry_count == 0) return;

  int16_t newsel = browser_selected + delta;
  while (newsel < 0) newsel += browser_entry_count;
  while (newsel >= browser_entry_count) newsel -= browser_entry_count;

  if (newsel != browser_selected) {
    browser_selected = newsel;
    browser_dirty = true;
  }
}

// Carica direttamente un file .sid dato il suo percorso completo.
bool SD_LOAD_PATH(const char *path) {
  sid_loaded = false;
  PLAYABLE_SID = false;

  if (!hasSidExtension(path)) return false;
  if (!sidfile.open(path, O_RDONLY)) return false;
  if (!sidfile.isFile()) {
    sidfile.close();
    return false;
  }

  SID_data_size = sidfile.fileSize();
  if (SID_data_size < 0x7e) {
    sidfile.close();
    return false;
  }

  // Ricava cartella e nome file per infoSID()
  strncpy(SID_path_filename, path, sizeof(SID_path_filename) - 1);
  SID_path_filename[sizeof(SID_path_filename) - 1] = 0;

  const char *slash = strrchr(path, '/');
  if (slash != NULL) {
    size_t dirlen = size_t(slash - path) + 1;
    if (dirlen >= sizeof(SID_DIR_name)) dirlen = sizeof(SID_DIR_name) - 1;
    memcpy(SID_DIR_name, path, dirlen);
    SID_DIR_name[dirlen] = 0;
    strncpy(SID_filename, slash + 1, sizeof(SID_filename) - 1);
    SID_filename[sizeof(SID_filename) - 1] = 0;
  }
  else {
    strcpy(SID_DIR_name, "/");
    strncpy(SID_filename, path, sizeof(SID_filename) - 1);
    SID_filename[sizeof(SID_filename) - 1] = 0;
  }

  // Header PSID in RAM a $0380
  sidfile.seekSet(0);
  for (int header = 0; header < 0x7e; header++) {
    POKE(header + 0x0380, sidfile.read());
  }

  PLAYABLE_SID = Compatibility_check();
  if (!PLAYABLE_SID) {
    sidfile.close();
    return false;
  }

  reset_SID();
  player_setup();

  sidfile.seekSet(0x7e);
  for (uint32_t i = 0; i < SID_data_size - 0x7e; i++) {
    if (LOW_RAM == true) {
      if (i < uint16_t(RAM_SIZE - 0x0400)) {
        POKE(0x400 + i, sidfile.read());
      }
    }
    if (LOW_RAM == false) {
      if (i < RAM_SIZE) {
        POKE(SID_load_start + i, sidfile.read());
      }
    }
  }

  reset6502();

  strncpy(current_sid_path, path, sizeof(current_sid_path) - 1);
  current_sid_path[sizeof(current_sid_path) - 1] = 0;
  sidfile.close();
  return true;
}

void browserStartPlayback() {
  CIA_DC05 = 0;
  CIA_DC04 = 0;
  manual_tune_change = false;
  mode_play_ON = true;
  player = true;
  change_tune = false;
  change_file = false;
  change_folder = false;
  load_sid = false;
  count_sids = false;
  instructions = 0;
  tune_play_counter = 0;

  infoSID();
  #ifdef LCD_SSD1306
  LCD_SSD1306_refresh_info();
  #endif
}

void browserOpenAtCurrent() {
  if (settings_dirty) {
    WriteSettings(period, multiplier, current_file, current_folder, total_sid_files);
    settings_dirty = false;
  }

  if (current_sid_path[0] != 0) {
    strncpy(browser_path, current_sid_path, sizeof(browser_path) - 1);
    browser_path[sizeof(browser_path) - 1] = 0;
    char *slash = strrchr(browser_path, '/');
    if (slash != NULL) {
      if (slash == browser_path) browser_path[1] = 0;
      else *slash = 0;
    }
  }
  else {
    if (strlen(HVSC) > 0) snprintf(browser_path, sizeof(browser_path), "/%s", HVSC);
    else strcpy(browser_path, "/");
  }

  browser_open = true;
  settings_open = false;
  settings_edit = false;
  volume_menu_open = false;
  volume_overlay = false;
  reset_SID(); // muta l'audio mentre si naviga
  browserScanDir();

  // Seleziona il file attualmente in riproduzione, se presente nella cartella
  if (current_sid_path[0] != 0) {
    const char *fname = strrchr(current_sid_path, '/');
    fname = (fname != NULL) ? (fname + 1) : current_sid_path;
    for (uint16_t i = 0; i < browser_entry_count; i++) {
      if (!browserEntries[i].isDir && strcmp(browserEntries[i].name, fname) == 0) {
        browser_selected = i;
        browser_dirty = true;
        break;
      }
    }
  }
}

void browserCloseAndResume() {
  if (settings_dirty) {
    WriteSettings(period, multiplier, current_file, current_folder, total_sid_files);
    settings_dirty = false;
  }

  browser_open = false;
  settings_open = false;
  settings_edit = false;
  volume_menu_open = false;
  volume_overlay = false;

  bool loaded = false;
  if (current_sid_path[0] != 0) {
    loaded = SD_LOAD_PATH(current_sid_path);
  }

  if (loaded) {
    browserStartPlayback();
  }
  else {
    // fallback: riparte dal primo SID disponibile
    LoadFirstSID();
    browserStartPlayback();
  }
  browser_dirty = true;
}

void browserActivateSelected() {
  if (!browser_open || browser_entry_count == 0) return;
  if (browser_selected < 0 || browser_selected >= browser_entry_count) return;

  BrowserEntry *entry = &browserEntries[browser_selected];

  if (strcmp(entry->name, "[Resume]") == 0) {
    browserCloseAndResume();
    return;
  }

  if (strcmp(entry->name, "[Settings]") == 0) {
    settings_open = true;
    settings_index = SETTINGS_ITEM_FILTER;
    settings_edit = false;
    browser_dirty = true;
    return;
  }

  if (strcmp(entry->name, "[Volume]") == 0) {
    volume_menu_open = true;
    browser_dirty = true;
    return;
  }

  if (entry->isDir) {
    if (strcmp(entry->name, "..") == 0) {
      if (strcmp(browser_path, "/") == 0) {
        browserCloseAndResume();
        return;
      }

      // Ricorda il nome della cartella corrente per riselezionarla nel padre
      char child_name[BROWSER_NAME_LEN];
      const char *last = strrchr(browser_path, '/');
      strncpy(child_name, (last != NULL) ? (last + 1) : browser_path, BROWSER_NAME_LEN - 1);
      child_name[BROWSER_NAME_LEN - 1] = 0;

      char *slash = strrchr(browser_path, '/');
      if (slash == browser_path) browser_path[1] = 0;
      else *slash = 0;

      browserScanDir();

      for (uint16_t i = 0; i < browser_entry_count; i++) {
        if (browserEntries[i].isDir && strcmp(browserEntries[i].name, child_name) == 0) {
          browser_selected = i;
          browser_dirty = true;
          break;
        }
      }
    }
    else {
      char new_path[256];
      browserJoinPath(browser_path, entry->name, new_path);
      strncpy(browser_path, new_path, sizeof(browser_path) - 1);
      browser_path[sizeof(browser_path) - 1] = 0;
      browserScanDir();
      // Seleziona il primo elemento reale (dopo ".." e le voci speciali)
      if (browser_entry_count > BROWSER_STATIC_ENTRIES) {
        browser_selected = BROWSER_STATIC_ENTRIES;
        browser_dirty = true;
      }
    }
  }
  else {
    char full_path[256];
    browserJoinPath(browser_path, entry->name, full_path);

    // Aggiorna indice/totale SID della cartella per infoSID e settings
    uint16_t sid_index = 0;
    uint16_t sid_total = 0;
    for (uint16_t i = 0; i < browser_entry_count; i++) {
      if (browserEntryIsSid(i)) {
        sid_total++;
        if (i == uint16_t(browser_selected)) sid_index = sid_total;
      }
    }
    current_file = sid_index;
    total_sid_files = sid_total;

    if (SD_LOAD_PATH(full_path)) {
      browser_open = false;
      browserStartPlayback();
      WriteSettings(period, multiplier, current_file, current_folder, total_sid_files);
      browser_dirty = true;
    }
    else {
      browser_dirty = true;
    }
  }
}

///////////////////////////////////////////////////////////////////////////////////////////
// Riproduzione casuale di SID (modalita' RND)
///////////////////////////////////////////////////////////////////////////////////////////

// Sceglie una cartella a caso dalla lista HVSC e un SID riproducibile al suo interno.
// Va chiamata dal loader (player == false).
void randomSelectNext() {
  bool found = false;

  for (uint8_t attempt = 0; attempt < 40 && !found; attempt++) {
    int16_t candidate = int16_t(random(NUMBER_OF_FOLDERS));
    current_folder = candidate;
    total_sid_files = SD_Count_Total_SIDs();
    if (total_sid_files > 0) {
      current_file = 1 + int16_t(random(total_sid_files));
      found = true;
    }
  }

  if (found) {
    load_sid = true;
    change_file = false;
    change_folder = false;
    change_tune = false;
    count_sids = false;
    file_mode = 0;
  }
  else {
    // Fallback: prova la cartella successiva in modo sequenziale
    current_folder++;
    if (current_folder > (NUMBER_OF_FOLDERS - 1)) current_folder = 0;
    current_file = 1;
    total_sid_files = 0;
    change_folder = true;
    count_sids = true;
    folder_mode = 0;
  }
}

void toggle_random_mode() {
  random_mode = !random_mode;

  if (random_mode) {
    random_request = true;
    change_tune = false;
    change_file = false;
    change_folder = false;
    load_sid = false;
    player = false;
    mode_play_ON = true;
    tune_play_counter = 0;
  }
  else {
    #ifdef LCD_SSD1306
    LCD_SSD1306_refresh_info();
    #endif
  }
}

///////////////////////////////////////////////////////////////////////////////////////////
// Impostazioni emulatore SID a runtime
///////////////////////////////////////////////////////////////////////////////////////////

// Ricalcola i coefficienti del filtro in base alla frequenza scelta a runtime
void applyFilterSettings() {
  if (filter_sensitivity == 0) filter_sensitivity = FILTER_SENSITIVITY;
  if (filter_frequency < 2000) filter_frequency = 2000;
  if (filter_frequency > 18000) filter_frequency = 18000;

  w0_max_dt = int32_t(2.0 * 3.1415926535897932385 * double(filter_frequency) * 1.048576);
  w0_constant_part = int32_t(2.0 * 3.1415926535897932385 * 1.048576 * double(filter_frequency) / 2048.0);

  w0 = w0_constant_part * (FILTER_HiLo + 1);
  if (w0 < w0_max_dt) {
    w0_ceil_dt = w0;
  }
  else {
    w0_ceil_dt = w0_max_dt;
  }
}

void settingsMove(int delta) {
  if (!settings_open || delta == 0) return;

  if (!settings_edit) {
    int16_t idx = int16_t(settings_index) + delta;
    while (idx < 0) idx += SETTINGS_ITEM_COUNT;
    while (idx >= SETTINGS_ITEM_COUNT) idx -= SETTINGS_ITEM_COUNT;
    settings_index = uint8_t(idx);
  }
  else {
    switch (settings_index) {
      case SETTINGS_ITEM_FILTER:
        filter_enabled = (delta > 0);
        break;

      case SETTINGS_ITEM_FREQ: {
        int32_t f = int32_t(filter_frequency) + int32_t(delta) * 500;
        if (f < 2000) f = 2000;
        if (f > 18000) f = 18000;
        filter_frequency = uint16_t(f);
        applyFilterSettings();
        break;
      }

      case SETTINGS_ITEM_SENS: {
        static const uint8_t sens_values[5] = {1, 2, 4, 8, 16};
        int8_t idx = 2;
        for (uint8_t i = 0; i < 5; i++) {
          if (sens_values[i] == filter_sensitivity) { idx = i; break; }
        }
        idx = int8_t(idx + delta);
        if (idx < 0) idx = 0;
        if (idx > 4) idx = 4;
        filter_sensitivity = sens_values[idx];
        break;
      }

    }
  }
  browser_dirty = true;
}

void settingsButtonAction() {
  if (!settings_open) return;

  if (settings_edit) {
    settings_edit = false;
    applyFilterSettings();
    WriteSettings(period, multiplier, current_file, current_folder, total_sid_files);
    settings_dirty = false;
  }
  else if (settings_index == SETTINGS_ITEM_BACK) {
    settings_open = false;
    settings_edit = false;
  }
  else {
    settings_edit = true;
  }
  browser_dirty = true;
}

// Regolazione volume: usata dal menu [Volume] e dal rotary durante il playback
void volumeChange(int delta) {
  int16_t v = int16_t(output_volume) + int16_t(delta) * 5;
  if (v < 0) v = 0;
  if (v > 100) v = 100;
  if (uint8_t(v) != output_volume) {
    output_volume = uint8_t(v);
    settings_dirty = true;
  }
}

void volumeMenuButtonAction() {
  volume_menu_open = false;
  browser_dirty = true;
  if (settings_dirty) {
    WriteSettings(period, multiplier, current_file, current_folder, total_sid_files);
    settings_dirty = false;
  }
}

// Overlay di regolazione volume in playback (attivato con doppio click)
void volumeOverlayStart() {
  if (browser_open) return;
  volume_overlay = true;
  volume_overlay_time = millis();

  noInterrupts();
  vu_acc_1 = 0; vu_acc_2 = 0; vu_acc_3 = 0;
  vu_cnt_1 = 0; vu_cnt_2 = 0; vu_cnt_3 = 0;
  interrupts();

  #ifdef LCD_SSD1306
  LCD_SSD1306_volume();
  #endif
}

void volumeOverlayClose() {
  if (!volume_overlay) return;
  volume_overlay = false;

  if (settings_dirty) {
    WriteSettings(period, multiplier, current_file, current_folder, total_sid_files);
    settings_dirty = false;
  }

  #ifdef LCD_SSD1306
  LCD_SSD1306_refresh_info();
  #endif
}

///////////////////////////////////////////////////////////////////////////////////////////
// VU meter per le tre voci SID
///////////////////////////////////////////////////////////////////////////////////////////

void updateVuLevels() {
  noInterrupts();
  uint32_t a1 = vu_acc_1; vu_acc_1 = 0;
  uint32_t a2 = vu_acc_2; vu_acc_2 = 0;
  uint32_t a3 = vu_acc_3; vu_acc_3 = 0;
  uint32_t c1 = vu_cnt_1; vu_cnt_1 = 0;
  uint32_t c2 = vu_cnt_2; vu_cnt_2 = 0;
  uint32_t c3 = vu_cnt_3; vu_cnt_3 = 0;
  interrupts();

  uint32_t avg1 = (c1 > 0) ? (a1 / c1) : 0;
  uint32_t avg2 = (c2 > 0) ? (a2 / c2) : 0;
  uint32_t avg3 = (c3 > 0) ? (a3 / c3) : 0;

  uint8_t l1 = uint8_t((avg1 * 100UL) >> 16);
  uint8_t l2 = uint8_t((avg2 * 100UL) >> 16);
  uint8_t l3 = uint8_t((avg3 * 100UL) >> 16);
  if (l1 > 100) l1 = 100;
  if (l2 > 100) l2 = 100;
  if (l3 > 100) l3 = 100;

  if (l1 >= vu_level_1) vu_level_1 = l1;
  else vu_level_1 = (vu_level_1 > 3) ? (vu_level_1 - 3) : 0;

  if (l2 >= vu_level_2) vu_level_2 = l2;
  else vu_level_2 = (vu_level_2 > 3) ? (vu_level_2 - 3) : 0;

  if (l3 >= vu_level_3) vu_level_3 = l3;
  else vu_level_3 = (vu_level_3 > 3) ? (vu_level_3 - 3) : 0;
}

void cycleVuMode() {
  if (volume_overlay && settings_dirty) {
    WriteSettings(period, multiplier, current_file, current_folder, total_sid_files);
    settings_dirty = false;
  }

  noInterrupts();
  vu_acc_1 = 0; vu_acc_2 = 0; vu_acc_3 = 0;
  vu_cnt_1 = 0; vu_cnt_2 = 0; vu_cnt_3 = 0;
  interrupts();

  vu_level_1 = 0;
  vu_level_2 = 0;
  vu_level_3 = 0;

  vu_mode = vu_mode ? 0 : 1;

  vu_last_update = millis();
  volume_overlay = false;
  #ifdef LCD_SSD1306
  if (vu_mode > 0) {
    LCD_SSD1306_vu_full();
  }
  else {
    LCD_SSD1306_refresh_info();
  }
  #endif
}

///////////////////////////////////////////////////////////////////////////////////////////
// Avanzamento SID successivo/precedente nella cartella corrente
///////////////////////////////////////////////////////////////////////////////////////////

void requestAdjacentSid(int8_t direction) {
  if (SID_number_of_tunes > 1) return;
  adjacent_sid_request = direction;
  change_tune = false;
  change_file = false;
  change_folder = false;
  load_sid = false;
  player = false;
  mode_play_ON = true;
  tune_play_counter = 0;
}

// Chiamata dal loader: sceglie il SID successivo/precedente nella directory corrente.
// Salta automaticamente eventuali SID non riproducibili e non lascia mai il loader bloccato.
void playAdjacentSid(int8_t direction) {
  if (current_sid_path[0] == 0) return;

  // Cartella e nome del SID corrente
  char dir_path[256];
  strncpy(dir_path, current_sid_path, sizeof(dir_path) - 1);
  dir_path[sizeof(dir_path) - 1] = 0;
  char *slash = strrchr(dir_path, '/');
  const char *current_name = current_sid_path;
  if (slash != NULL) {
    current_name = slash + 1;
    if (slash == dir_path) dir_path[1] = 0;
    else *slash = 0;
  }
  else {
    strcpy(dir_path, "/");
  }

  strncpy(browser_path, dir_path, sizeof(browser_path) - 1);
  browser_path[sizeof(browser_path) - 1] = 0;
  browserScanDir();

  int16_t current_index = -1;
  uint16_t sid_total = 0;
  for (uint16_t i = 0; i < browser_entry_count; i++) {
    if (browserEntryIsSid(i)) {
      sid_total++;
      if (strcmp(browserEntries[i].name, current_name) == 0) {
        current_index = i;
      }
    }
  }

  bool loaded = false;

  if (current_index >= 0 && sid_total > 0) {
    int16_t idx = current_index;

    for (uint16_t tries = 0; tries < sid_total; tries++) {
      int16_t next_index = -1;
      for (uint16_t scan = 0; scan < browser_entry_count; scan++) {
        idx = int16_t(idx + direction);
        if (idx < 0) idx = int16_t(browser_entry_count - 1);
        if (idx >= int16_t(browser_entry_count)) idx = 0;
        if (browserEntryIsSid(uint16_t(idx))) {
          next_index = idx;
          break;
        }
      }

      if (next_index < 0 || next_index == current_index) break;

      char full_path[256];
      browserJoinPath(browser_path, browserEntries[next_index].name, full_path);

      uint16_t sid_index = 0;
      uint16_t sid_count = 0;
      for (uint16_t i = 0; i <= uint16_t(next_index); i++) {
        if (browserEntryIsSid(i)) {
          sid_count++;
          if (i == uint16_t(next_index)) sid_index = sid_count;
        }
      }
      current_file = sid_index;
      total_sid_files = sid_total;

      if (SD_LOAD_PATH(full_path)) {
        loaded = true;
        break;
      }
    }
  }

  if (loaded) {
    browser_open = false;
    settings_open = false;
    settings_edit = false;
    volume_menu_open = false;
    browserStartPlayback();
    WriteSettings(period, multiplier, current_file, current_folder, total_sid_files);
    settings_dirty = false;
    return;
  }

  // Nessun altro SID riproducibile: prova a ricaricare quello precedente
  if (current_sid_path[0] != 0 && SD_LOAD_PATH(current_sid_path)) {
    browser_open = false;
    settings_open = false;
    settings_edit = false;
    volume_menu_open = false;
    browserStartPlayback();
    return;
  }

  // Ultima risorsa: apri il browser per non bloccare i comandi
  browser_open = true;
  settings_open = false;
  settings_edit = false;
  volume_menu_open = false;
  volume_overlay = false;
  reset_SID();
  browserScanDir();
  browser_dirty = true;
}
