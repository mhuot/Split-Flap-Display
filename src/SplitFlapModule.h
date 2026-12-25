#pragma once

#include <Arduino.h>
#include <Wire.h>
#include <climits>

class SplitFlapModule {
  public:
    // Constructor declarationS
    SplitFlapModule(); // default constructor required to allocate memory for
    // SplitFlapDisplay class
    SplitFlapModule(
        uint8_t I2Caddress, int stepsPerFullRotation, int stepOffset, int magnetPos, int charSetSize,
        TwoWire *wireBus = &Wire
    );

    void init();

    // Switch a module's motor off by address alone, before any module is set up
    static void releaseCoils(TwoWire *bus, uint8_t address);

    void step();                                             // step motor
    void stop();                                             // write all motor input pins to low
    void start();                                            // re-energize coils to last position, not stepping motor

    int getMagnetPosition() const { return magnetPosition; } // position where magnet is detected
    int getCharPosition(char inputChar);                     // get integer position given single character
    int getPosition() const { return position; }             // get integer position
    int getCharsetSize() const { return numChars; }          // getter for charset size

    bool readHallEffectSensor();                             // return the value read by the hall effect
    // sensor
    void magnetDetected() {
        position = magnetPosition;
        homed = true;
        stepsSinceMagnet = 0;
    } // update position to magnetposition, called when magnet is detected

    bool isHomed() const { return homed; } // has found its magnet since power-on
    int getStepsSinceMagnet() const { return stepsSinceMagnet; }
    bool isNearMagnet(int window) const;   // within `window` steps either side of it

    bool getHasErrored() const { return hasErrored; }

    static const char StandardChars[37];
    static const char ExtendedChars[48];

  private:
    uint8_t address;                // i2c address of module
    TwoWire *wire;                  // i2c bus this module communicates on
    int position;                   // character drum position
    int stepNumber;                 // current position in the stepping order, to make motor move
    bool homed = false;
    int stepsSinceMagnet = INT_MAX; // steps turned since the magnet was last detected
    int stepsPerRot;                // number of steps per rotation
    bool hasErrored = false;        // flag to indicate if an error has occurred

    static const uint16_t CoilStates[4];
    static const uint16_t IdleState;

    void writeIO(uint16_t data); // write to motor in pins

    int magnetPosition;          // altered by offsets

    const char *chars;           // pointer to active character set
    int charPositions[48];       // support up to 48 characters
    int numChars;                // current number of characters
    int charSetSize;
};

// //PINs on the PCF8575 Board
// #define P00  	0
// #define P01  	1
// #define P02  	2
// #define P03  	3
// #define P04  	4
// #define P05  	5
// #define P06  	6
// #define P07  	7
// #define P10  	8
// #define P11  	9
// #define P12  	10
// #define P13  	11
// #define P14  	12
// #define P15  	13
// #define P16  	14
// #define P17  	15
