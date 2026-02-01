//THIS IS VERY OLD CODE I FOUND,
//I'm guessing from 2017ish era?
//I still have a general idea as to how the circuit was made though
//You can send me a message on github, if you are interested in the project and would like more details
//to build it for yourself.

#include <Rotary.h>
#include <Wire.h>
#include <Adafruit_MCP4725.h>
#include <U8g2lib.h>
#include <stdlib.h>

/* Definitions */

  //Rotary Encoder
#define PIN_ROTARY_A                PB12        //ky-040 clk pin, add 100nF/0.1uF capacitors between pin & ground!!!
#define PIN_ROTARY_B                PB13        //ky-040 dt  pin, add 100nF/0.1uF capacitors between pin & ground!!!
#define PIN_ROTARY_SELECT_BUTTON    PB14        //ky-040 sw  pin, add 100nF/0.1uF capacitors between pin & ground!!!

  //Interrupts
#define PIN_RESET   PB15
#define PIN_CLK     PA8
#define PIN_CLK_O   PB8
#define PIN_GATE    PB9

/* Sequence Directions */
#define DIR_FOR   0
#define DIR_BAK   1
#define DIR_RAND  2


#define DAC_RESOLUTION    (12)
Rotary rotary = Rotary(PIN_ROTARY_A, PIN_ROTARY_B);
Adafruit_MCP4725 dac;
U8G2_SSD1309_128X64_NONAME2_F_HW_I2C u8g2(U8G2_R0, PIN_ROTARY_A);
boolean buttonPress = false;


/* Constant Variables Sequence */
const int minSequenceLength = 0;
const int maxSequenceLength = 15;
const int minTempo = 40;
const int maxTempo = 240;
const int minSequenceDirection = 0;
const int maxSequenceDirection = 2;

const int maxNoteNumber = 11;
const int maxNoteOctave = 10;
const int maxNoteDuration = 2;

/* Sequence Variables */
boolean sequenceEnabled = false;
boolean externalClock = false;
boolean doReset = false;
boolean clockPulse = false;
int tempo = 60;
int sequenceLength = 7;
int sequenceDirection = 0;
int sequenceCurrentNote = 0;

int noteNumbers[maxSequenceLength];
int noteOctaves[maxSequenceLength];
int noteDurations[maxSequenceLength];

/* Menu Variables */

int menu = 0;
int scroll = 0;
int oMaxScroll = 0;
int maxScroll = 4;
int selectedMenuNote = 0;
boolean drawMenu = true;
boolean scrollOption = false;

void buttonISR();
void resetISR();
void clkISR();
void draw();
void doSelect();
void doScroll(int res);

int DACPoints[21];

/* Look ups */

char* noteLookup[] = { 
                        " C", "C#", " D", "D#", " E", " F", "F#", " G", "G#", " A", "A#", " B",
                      };
char* octaveLookup[] = { 
                        " 0", " 1", " 2", " 3", " 4", " 5", " 6", " 7", " 8", " 9", "10",
                      };



byte quarterNote[] = {
  0x04,
  0x04,
  0x04,
  0x04,
  0x0C,
  0x1C,
  0x1C,
  0x08
};

byte halfNote[] = {
  0x04,
  0x04,
  0x04,
  0x04,
  0x0C,
  0x14,
  0x14,
  0x08
};

byte wholeNote[] = {
  0x00,
  0x00,
  0x00,
  0x0E,
  0x11,
  0x11,
  0x11,
  0x0E
};

void buttonISR()
{
  buttonPress = true;
}

void resetISR()
{
  doReset = true;
}

void clkISR()
{
  clockPulse = true;
}



void clearScreen()
{
  // clear screen
  Serial1.write(0xFE);
  Serial1.write(0x58);
  delay(10); 
  
  // go 'home'
  Serial1.write(0xFE);
  Serial1.write(0x48);
  delay(10);
}


void addChar(int pos, byte arr[])
{
  Serial1.write(0xFE);
  Serial1.write(0x4E);
  //Location 0
  Serial1.write((uint8_t)pos);
  for(int i = 0; i < 8; i++)
  {
    Serial1.write(arr[i]);
  }
}




void setup() {


  pinMode(PIN_CLK_O, PWM);
  pinMode(PIN_GATE, OUTPUT);
  pinMode(PC13, OUTPUT);
  digitalWrite(PC13, HIGH);
  //timer.setOverflow(36);

  rotary.begin();
  dac.begin(0x62);
  pinMode(PIN_ROTARY_SELECT_BUTTON, INPUT_PULLUP);
  attachInterrupt(PIN_ROTARY_SELECT_BUTTON, buttonISR, FALLING);
  attachInterrupt(PIN_RESET, resetISR, FALLING);
  attachInterrupt(PIN_CLK, clkISR, FALLING);


  Serial.begin(11520);
  Serial1.begin(9600);
  // Display INIT
  
  Serial1.write(0xFE);
  Serial1.write(0xD1);
  Serial1.write(16);  // 16 columns
  Serial1.write(2);   // 2 rows
  delay(10);       
  // Contrast @ 200
  Serial1.write(0xFE);
  Serial1.write(0x50);
  Serial1.write(200);
  delay(10);       
  
  // Brightness
  Serial1.write(0xFE);
  Serial1.write(0x99);
  Serial1.write(255);
  delay(10);       
  
  // turn off cursors
  Serial1.write(0xFE);
  Serial1.write(0x4B);
  Serial1.write(0xFE);
  Serial1.write(0x54);

  clearScreen();
  
  // go 'home'
  Serial1.write(0xFE);
  Serial1.write(0x48);
  delay(10);   // we suggest putting delays after each command 

  u8g2.begin();
  addChar(0, quarterNote);
  addChar(1, halfNote);
  addChar(2, wholeNote);

  for (int i = 0; i < 21; i++) {
      //204.75
      DACPoints[i] = i * 168.765;  //4095/20;
  }
}


int clockCounter = 0;



int intervalConvert(int inp)
{
  int val = inp - 0; // Adjust learnt zero value
  if (val < 0) {
    val = 0;
  }
  if (val > 119) {
    val = 119;  // max 10 oct. = 120 notes
  }

  // Look for interval
  int interv = val / 6;
  if (interv > 19) {
    interv = 19;
  }
  int A = DACPoints[interv];   //low output interpolation point
  int B = DACPoints[interv + 1]; //high output interpolation point

  // get value
  unsigned int outp = A + (val - interv * 6) * (B - A) / 6;
  if (outp < 0) {
    outp = 0;
  } else if (outp > 4095) {
    outp = 4095;
  }
#ifdef PRINTDEBUG
  Serial.print("Int: ");
  Serial.print(interv);
  Serial.print(" Low Int: ");
  Serial.print(A);
  Serial.print(" High Int: ");
  Serial.println(B);

  Serial.print("Note Input: ");
  Serial.print(val);
  Serial.print("/");
  Serial.print(inp);
  Serial.print(" DAC Output: ");
  Serial.println(outp);
#endif
  return (outp);
}



int getDuration(int note)
{
  switch(noteDurations[note])
  {
    case 0:
      return 1;
      case 1:
      return 2;
      case 2:
      return 4;
  }
}


void doReset_()
{
  if(doReset)
  {
     Serial.println("RESET PULSE");
    dac.setVoltage(0, false);
   clockCounter = 0;
   sequenceCurrentNote = 0;
   doReset = false;
  }
}

/* 550 = 2HZ */

void doClockTick()
{ 
    clockPulse = false;
    if(!sequenceEnabled)
    {
      dac.setVoltage(0, false);
      return;
    }
    
    if(noteOctaves[sequenceCurrentNote] > 0)
      dac.setVoltage(intervalConvert(noteNumbers[sequenceCurrentNote]*noteOctaves[sequenceCurrentNote]), false);
    else
      dac.setVoltage(intervalConvert(noteNumbers[sequenceCurrentNote]), false);
  Serial.println("CLOCK PULSE");
    digitalWrite(PIN_GATE, HIGH);

    if(clockCounter >= getDuration(sequenceCurrentNote))
    {
      clockCounter = 0;
     Serial.print("DOING NOTE ");
  Serial.println(sequenceCurrentNote);
      /* GATE NEEDS LOW HERE */
      digitalWrite(PIN_GATE, LOW);

      switch(sequenceDirection)
      {
       case DIR_FOR:
        sequenceCurrentNote++;
        if(sequenceCurrentNote > sequenceLength)
          sequenceCurrentNote = 0; 
        break; 
       case DIR_BAK:
        sequenceCurrentNote--;
        if(sequenceCurrentNote < 0)
          sequenceCurrentNote = sequenceLength;
       break; 
       case DIR_RAND:
        sequenceCurrentNote++;
        if(sequenceCurrentNote > sequenceLength)
          sequenceCurrentNote = 0;
       break; 
      }
    }
    clockCounter++;
}


HardwareTimer timer(4);
void loop() {
  timer.setPrescaleFactor(275* ((float)maxTempo/(float)tempo) );
  pwmWrite(PIN_CLK_O, 65535/2);
  int res = rotary.process();
  doScroll(res);


  if(buttonPress)
  {
    doSelect();
    buttonPress = false;
  }
  
  if(drawMenu)
    draw();

  if(clockPulse)
    doClockTick();

    if(doReset)
      doReset_();
}




void doScroll(int res)
{
  
  if(res && scrollOption)
  {
    if(res == DIR_CW)
    {

  if(menu >= 10 && menu <= maxSequenceLength+10)
  {
   switch(scroll)
   {
    case 0:
      noteNumbers[selectedMenuNote]++;
      if(noteNumbers[selectedMenuNote] > maxNoteNumber)
        noteNumbers[selectedMenuNote] = 0;
    break; 
    case 1:
      noteOctaves[selectedMenuNote]++;
      if(noteOctaves[selectedMenuNote] > maxNoteOctave)
        noteOctaves[selectedMenuNote] = 0;
    break; 
    case 2:
      noteDurations[selectedMenuNote]++;
      if(noteDurations[selectedMenuNote] > maxNoteDuration)
        noteDurations[selectedMenuNote] = 0;
    break; 
   }
  }
  else
      
      switch(menu)
      {
        case 0:
        switch(scroll)
        {
          case 2:
            sequenceLength++;
            if(sequenceLength > maxSequenceLength)
             sequenceLength = minSequenceLength;
           break;
           case 3:
            sequenceDirection++;
            if(sequenceDirection > maxSequenceDirection)
              sequenceDirection = minSequenceDirection;
            break;
            case 4:
              tempo++;
              if(tempo > maxTempo)
                tempo = minTempo;
            break;
        }
        break;
      }
    }
    else if(res == DIR_CCW)
    {
 if(menu >= 10 && menu <= maxSequenceLength+10)
  {
   switch(scroll)
   {
    case 0:
      noteNumbers[selectedMenuNote]--;
      if(noteNumbers[selectedMenuNote] < 0 )
        noteNumbers[selectedMenuNote] = maxNoteNumber;
    break; 
    case 1:
      noteOctaves[selectedMenuNote]--;
      if(noteOctaves[selectedMenuNote] < 0)
        noteOctaves[selectedMenuNote] = maxNoteOctave;
    break; 
    case 2:
      noteDurations[selectedMenuNote]--;
      if(noteDurations[selectedMenuNote] < 0 )
        noteDurations[selectedMenuNote] = maxNoteDuration;
    break; 
   }
  }
  else
  if(menu >= 10 && menu <= maxSequenceLength+10)
  {
   switch(scroll)
   {
    case 0:
          scrollOption = true;
    break; 
    case 1:
          scrollOption = true;
    break; 
    case 2:
          scrollOption = true;
    break; 
    case 3:
      maxScroll = sequenceLength+1;
      scroll = 0;
      menu = 1;
    break; 
   }
  }
  else
      
      switch(menu)
      {
        case 0:
        switch(scroll)
        {
          case 2:
            sequenceLength--;
            if(sequenceLength < minSequenceLength)
             sequenceLength = maxSequenceLength;
           break;
           case 3:
            sequenceDirection--;
            if(sequenceDirection < minSequenceDirection)
              sequenceDirection = maxSequenceDirection;
            break;
            case 4:
              tempo--;
              if(tempo < minTempo)
                tempo = maxTempo;
            break;
        }
        break;
      }
    }
    drawMenu = true;
  }
  
  if(res && !scrollOption)
  {


    
    if(res == DIR_CW)
    {
      scroll++;
      if(scroll > maxScroll)
        scroll = 0;
    }
    else if(res == DIR_CCW)
    {
      scroll--;
      if(scroll < 0)
        scroll = maxScroll;
    }
    drawMenu = true;
  }
}

void draw()
{

  clearScreen();
  
  u8g2.clearBuffer();          // clear the internal memory
  u8g2.setFont(u8g2_font_5x7_tr); // choose a suitable font

  char buffer[33] = {NULL};
  //u8g2.setFont(u8g2_font_ncenB14_tr);
  u8g2.setCursor(0, 10);
  int lastPos = 0;
  for(int i = 0; i < sequenceLength; i++)
  {
    int pos = 0;
    if(sequenceCurrentNote == i){
      u8g2.print("[");
      u8g2.print(i);
      u8g2.print("]");
      pos = (lastPos+16);
      u8g2.setCursor(pos, 10);
    }
    else{
      u8g2.print(i);
      pos = (lastPos+8);
      u8g2.setCursor(pos, 10);
    }
      lastPos = pos;
        
  }
  
  u8g2.drawStr(0, 40, "Tempo");

  switch(menu)
  {
    case 0:
    switch(scroll)
    {
      case 0:
        //u8g2.setFont(u8g2_font_t0_11_tf); // choose a suitable font
        //u8g2.drawStr(0,20, sequenceEnabled ? "On" : "Off");  // write something to the internal memory
       // u8g2.drawStr(0,32,"Notes"); // write something to the internal memory
      break;
      case 1:
        Serial1.println(sequenceEnabled ? "On" : "Off");
        Serial1.print("> ");
        Serial1.println("Notes");
      break;
      case 2:
        Serial1.println("Notes");
        Serial1.print("> ");
        Serial1.print("Length: ");
        Serial1.println(sequenceLength+1);
      break;
      case 3:
        Serial1.print("Lng: ");
        Serial1.println(sequenceLength+1);
        Serial1.print("> ");
        Serial1.print("Dir: ");
        if(sequenceDirection == 0)
        Serial1.println(">  ");
        else if(sequenceDirection == 1)
        Serial1.println("<  ");
        else if(sequenceDirection == 2)
        Serial1.println("RND");
      break;
      case 4:
        Serial1.print("Dir: ");
        if(sequenceDirection == 0)
        Serial1.println(">  ");
        else if(sequenceDirection == 1)
        Serial1.println("<  ");
        else if(sequenceDirection == 2)
        Serial1.println("RND");
        Serial1.print("> ");
        Serial1.print("Tempo: ");
        Serial1.println(tempo);
      break;
    }
      break;
      case 1:
        if(scroll != sequenceLength && scroll < sequenceLength)
        {
        Serial1.print("> Note ");
        Serial1.println(scroll+1);
        Serial1.print("  Note ");
        Serial1.println(scroll+2);
        }
        else if(scroll == sequenceLength)
        {
        Serial1.print("> Note ");
        Serial1.println(scroll+1);
        Serial1.println("  Back");
        }
        else if(scroll == sequenceLength+1)
        {
        Serial1.print("  Note ");
        Serial1.println(scroll);
        Serial1.println("> Back");
        }
      
      break;
  }

  if(menu >= 10 && menu <= maxSequenceLength+10)
  {
    switch(scroll)
    {
      case 0:
        Serial1.print("> Note: ");
        Serial1.println(noteLookup[noteNumbers[selectedMenuNote]]);
        Serial1.print("  Octave: ");
        Serial1.println(octaveLookup[noteOctaves[selectedMenuNote]]);
      break;
      case 1:
        Serial1.print("> Octave: ");
        Serial1.println(octaveLookup[noteOctaves[selectedMenuNote]]);
        Serial1.print("  Dur: ");
        Serial1.write((uint8_t)noteDurations[selectedMenuNote]);
        Serial1.println("");
      break;
      case 2:
        Serial1.print("> Duration: ");
        Serial1.write((uint8_t)noteDurations[selectedMenuNote]);
        Serial1.println("");
        Serial1.println("  Back");
      break;
      case 3:
        Serial1.print("  Duration: ");
        Serial1.write((uint8_t)noteDurations[selectedMenuNote]);
        Serial1.println("");
        Serial1.println("> Back");
      break;
    }
  }
  
  
  u8g2.sendBuffer();    
  drawMenu = false;
}

void doSelect()
{

  if(scrollOption)
  {
    scrollOption = false;
    return;
  }

  
  if(menu >= 10 && menu <= maxSequenceLength+10)
  {
   switch(scroll)
   {
    case 0:
          scrollOption = true;
    break; 
    case 1:
          scrollOption = true;
    break; 
    case 2:
          scrollOption = true;
    break; 
    case 3:
      maxScroll = sequenceLength+1;
      scroll = 0;
      menu = 1;
    break; 
   }
  }
  else
  
  switch(menu)
  {
    case 0:
      switch(scroll)
      {
        case 0:
          sequenceEnabled = !sequenceEnabled;
        break;
        case 1:
          menu = 1;
          scroll = 0;
          oMaxScroll = maxScroll;
          maxScroll = sequenceLength+1;
        break;
        case 2:
          scrollOption = true;
        break;
       case 3:
         scrollOption = true;
        break;
       case 4:
        scrollOption = true;
         break;
      }
    break;
    case 1:
    if(scroll == sequenceLength+1)
    {
      menu = 0;
      scroll = 0;
      maxScroll = 4;
      break;
    }
    else if(scroll <= sequenceLength)
    {
      menu = 10+scroll;
      selectedMenuNote = scroll;
      scroll = 0;
      oMaxScroll = maxScroll;
      maxScroll = 3;
    }
    break;
  }

  
  
  drawMenu = true;
}
