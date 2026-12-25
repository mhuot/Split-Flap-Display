#include "SplitFlapModule.h"

#include "BackgroundTick.h"

// Settle delay that stays Improv-responsive: init()'s delays total 500ms per
// module (~8s for 16 modules), long enough to matter to the web flasher.
static void settleDelay(unsigned long ms) {
    const unsigned long start = millis();
    while (millis() - start < ms) {
        backgroundTick();
        delay(1);
    }
}

// Array of characters, in order, the first item is located on the magnet on the
// character drum
const char SplitFlapModule::StandardChars[37] = {' ', 'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L',
                                                 'M', 'N', 'O', 'P', 'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y',
                                                 'Z', '0', '1', '2', '3', '4', '5', '6', '7', '8', '9'};

const char SplitFlapModule::ExtendedChars[48] = {
    ' ', 'A', 'B', 'C', 'D', 'E',  'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M', 'N', 'O',
    'P', 'Q', 'R', 'S', 'T', 'U',  'V', 'W', 'X', 'Y', 'Z', '0', '1', '2', '3', '4',
    '5', '6', '7', '8', '9', '\'', ':', '?', '!', '.', '-', '/', '$', '@', '#', '%',
};

// Coil patterns in the order step() writes them; increasing order turns the drum forwards.
const uint16_t SplitFlapModule::CoilStates[4] = {
    0b1111111111100111,
    0b1111111111110011,
    0b1111111111111001,
    0b1111111111101101,
};

// Motor pins low (released, no current); every other pin high, so pin 15 (P17) reads as an input.
const uint16_t SplitFlapModule::IdleState = 0b1111111111100001;

// Default Constructor
SplitFlapModule::SplitFlapModule()
    : address(0), wire(&Wire), position(0), stepNumber(0), stepsPerRot(0), chars(StandardChars), numChars(37),
      charSetSize(37) {
    magnetPosition = 710;
}

// Constructor implementation
SplitFlapModule::SplitFlapModule(
    uint8_t I2Caddress, int stepsPerFullRotation, int stepOffset, int magnetPos, int charsetSize, TwoWire *wireBus
)
    : address(I2Caddress), wire(wireBus), position(0), stepNumber(0), stepsPerRot(stepsPerFullRotation),
      charSetSize(charsetSize) {
    // Offsets can push this past either end of the rotation; wrap it back in
    magnetPosition = ((magnetPos + stepOffset) % stepsPerRot + stepsPerRot) % stepsPerRot;

    chars = (charsetSize == 48) ? ExtendedChars : StandardChars;
    numChars = (charsetSize == 48) ? 48 : 37;
}

void SplitFlapModule::writeIO(uint16_t data) {
    wire->beginTransmission(address);
    wire->write(data & 0xFF);        // Send lower byte
    wire->write((data >> 8) & 0xFF); // Send upper byte

    byte error = wire->endTransmission();

    if (error == 0) {
        // One bus glitch must not switch off this module's sensor until the next restart:
        // trust it again as soon as it answers.
        if (hasErrored) {
            hasErrored = false;
            Serial.print("Module ");
            Serial.print(address);
            Serial.println(" recovered");
        }
        return;
    }

    if (! hasErrored) {
        hasErrored = true; // Set the error flag
        Serial.print("Error writing data to module ");
        Serial.print(address);
        Serial.print(", error code: ");
        Serial.println(error); // Error codes:
        // 0 = success
        // 1 = data too long to fit in transmit buffer
        // 2 = received NACK on transmit of address
        // 3 = received NACK on transmit of data
        // 4 = other error
    }
}

// Init Module, Setup IO Board
void SplitFlapModule::init() {
    float stepSize = (float) stepsPerRot / (float) numChars;
    float currentPosition = 0;
    for (int i = 0; i < numChars; i++) {
        charPositions[i] = (int) currentPosition;
        currentPosition += stepSize;
    }

    stop(); // Pin 15 (17) as INPUT, motor coil pins LOW

    int initDelay = 100;

    settleDelay(initDelay);
    step();
    settleDelay(initDelay);
    step();
    settleDelay(initDelay);
    step();
    settleDelay(initDelay);
    step();
    settleDelay(initDelay);

    stop();
}

int SplitFlapModule::getCharPosition(char inputChar) {
    inputChar = toupper(inputChar);
    for (int i = 0; i < charSetSize; i++) {
        if (chars[i] == inputChar) {
            return charPositions[i];
        }
    }
    return 0; // Character not found, return blank
}

void SplitFlapModule::stop() {
    writeIO(IdleState);
}

void SplitFlapModule::releaseCoils(TwoWire *bus, uint8_t address) {
    bus->beginTransmission(address);
    bus->write(IdleState & 0xFF);
    bus->write((IdleState >> 8) & 0xFF);
    bus->endTransmission();
}

// Re-energize the coil pattern the rotor is already resting on, so the drum is held
// before a move begins. step() leaves stepNumber pointing at the *next* pattern, so the
// current one is stepNumber - 1. This must not change stepNumber: rewinding it drags a
// held drum one step backwards on every call, unseen by the position counter (#51).
void SplitFlapModule::start() {
    writeIO(CoilStates[(stepNumber + 3) % 4]);
}

void SplitFlapModule::step() {
    writeIO(CoilStates[stepNumber]);
    stepNumber = (stepNumber + 1) % 4;
    position = (position + 1) % stepsPerRot;
    if (stepsSinceMagnet < INT_MAX) stepsSinceMagnet++;
}

bool SplitFlapModule::isNearMagnet(int window) const {
    const int ahead = ((magnetPosition - position) % stepsPerRot + stepsPerRot) % stepsPerRot;
    return ahead <= window || ahead >= stepsPerRot - window;
}

bool SplitFlapModule::readHallEffectSensor() {
    if (hasErrored) {
        return false;
    }

    uint8_t requestBytes = 2;
    wire->requestFrom(address, requestBytes);
    // Make sure the data is available
    if (wire->available() == 2) {
        uint16_t inputState = 0;

        // Read the two bytes and combine them into a 16-bit value
        inputState = wire->read();            // Read the lower byte
        inputState |= (wire->read() << 8);    // Read the upper byte and shift it left

        return (inputState & (1 << 15)) != 0; // If bit is 15, return HIGH, else LOW
    }
    return false;
}
