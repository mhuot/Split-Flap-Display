#include "Configuration.h"

#include <SplitFlapDisplay.h>
#include <SplitFlapMqtt.h>
#include <gtest/gtest.h>
extern int backgroundCalls;
class DisplayTest : public testing::Test {
  protected:
    JsonSettings settings = configuration();
    void SetUp() override {
        Preferences::storage.clear();
        Wire = TwoWire{};
        Wire1 = TwoWire{};
        fakeMillis = 0;
        fakeMicros = 0;
        backgroundCalls = 0;
    }
};
TEST_F(DisplayTest, CentersTruncatesAndClearsWithPublishedDisplayState) {
    SplitFlapDisplay display(settings);
    SplitFlapMqtt mqtt;
    display.init();
    display.setMqtt(&mqtt);
    const int width = display.getNumModules();
    display.writeString("ABC", 15, true);
    EXPECT_EQ(mqtt.state.size(), static_cast<size_t>(width));
    EXPECT_EQ(mqtt.state.find("ABC"), static_cast<size_t>((width - 3) / 2));
    display.writeString("ABCDEFGHIJKLMNO", 15, false);
    EXPECT_EQ(mqtt.state, std::string("ABCDEFGHIJKLMNO").substr(0, width));
    display.writeString("", 15, false);
    EXPECT_EQ(mqtt.state, std::string(width, ' '));
}

TEST_F(DisplayTest, ReportsTextShownWhileMqttIsDisconnected) {
    SplitFlapDisplay display(settings);
    SplitFlapMqtt mqtt;
    mqtt.connected = false;
    display.init();
    display.setMqtt(&mqtt);
    display.writeString("AB", 15, false);
    EXPECT_EQ(mqtt.state.substr(0, 2), "AB");
}

TEST_F(DisplayTest, ReleaseAllSwitchesOffEveryConfiguredModuleAndStartsBusesOnce) {
    SplitFlapDisplay display(settings);
    display.releaseAll();
    ASSERT_EQ(Wire.writes.size(), 4u);
    for (int i = 0; i < 4; ++i) {
        EXPECT_EQ(Wire.writes[i].address, 32 + i);
        EXPECT_EQ(Wire.writes[i].bytes, (std::vector<uint8_t>{0xe1, 0xff}));
    }
#ifdef ENABLE_DUAL_I2C
    EXPECT_EQ(Wire1.writes.size(), 3u);
#endif
    display.init();
    EXPECT_EQ(Wire.begins, 1);
}

TEST_F(DisplayTest, BackgroundCallbackRunsDuringMotion) {
    TwoWire bus;
    SplitFlapModule module(32, 16, 0, 0, 37, &bus);
    module.init();
    backgroundCalls = 0;
    int target = 10;
    SplitFlapDisplay::moveModules(&module, 1, &target, 15, true, 16, 15, [] { ++backgroundCalls; });
    EXPECT_EQ(module.getPosition(), target);
    EXPECT_GT(backgroundCalls, 0);
}
TEST_F(DisplayTest, ZeroModuleMoveDoesNothing) {
    const auto before = Wire.writes.size();
    SplitFlapDisplay::moveModules(nullptr, 0, nullptr, 15, true, 96, 15);
    EXPECT_EQ(Wire.writes.size(), before);
}
TEST_F(DisplayTest, MotionClampsTargetsWrapsAndReleasesCoils) {
    TwoWire bus;
    SplitFlapModule module(32, 16, 0, 0, 37, &bus);
    module.init();
    int target = 99;
    SplitFlapDisplay::moveModules(&module, 1, &target, 15, true, 16, 15);
    EXPECT_EQ(module.getPosition(), 15);
    EXPECT_EQ(target, 15);
    target = -1;
    SplitFlapDisplay::moveModules(&module, 1, &target, 15, true, 16, 15);
    EXPECT_EQ(module.getPosition(), 0);
    EXPECT_EQ(target, 0);
    ASSERT_FALSE(bus.writes.empty());
    EXPECT_EQ(bus.writes.back().bytes, (std::vector<uint8_t>{0xe1, 0xff}));
}
TEST_F(DisplayTest, ReleaseFlagPreservesEnergizedCoils) {
    TwoWire bus;
    SplitFlapModule module(32, 16, 0, 0, 37, &bus);
    module.init();
    int target = 7;
    SplitFlapDisplay::moveModules(&module, 1, &target, 15, false, 16, 15);
    EXPECT_EQ(module.getPosition(), 7);
    EXPECT_NE(bus.writes.back().bytes, (std::vector<uint8_t>{0xe1, 0xff}));
}
TEST_F(DisplayTest, ModulesAlreadyOnTargetAreNotEnergized) {
    TwoWire bus;
    SplitFlapModule modules[] = {{32, 16, 0, 0, 37, &bus}, {33, 16, 0, 0, 37, &bus}};
    for (auto &m : modules) m.init();
    bus.writes.clear();
    int targets[] = {modules[0].getPosition(), 10};
    SplitFlapDisplay::moveModules(modules, 2, targets, 15, true, 16, 15);
    EXPECT_EQ(modules[1].getPosition(), 10);
    for (const auto &w : bus.writes) {
        if (w.address == 32) EXPECT_EQ(w.bytes, (std::vector<uint8_t>{0xe1, 0xff}));
    }
}
// A drum whose sensor really follows the coils: the magnet covers `width` steps from `edge`.
class SimulatedDrum : public TwoWire {
  public:
    int phase = 0, physical = 0, edge, width, rotation;
    SimulatedDrum(int edge, int width, int rotation) : edge(edge), width(width), rotation(rotation) {}
    void follow() {
        for (const auto &w : writes) {
            const int seen[] = {0xe7, 0xf3, 0xf9, 0xed};
            for (int p = 0; p < 4; ++p)
                if (w.bytes[0] == seen[p]) {
                    if ((phase + 1) % 4 == p) physical = (physical + 1) % rotation;
                    else EXPECT_EQ(phase, p) << "coils skipped a phase";
                    phase = p;
                }
        }
        writes.clear();
        const int into = (physical - edge + rotation) % rotation;
        sensorReads = {{0, static_cast<uint8_t>(into < width ? 0x80 : 0)}};
    }
};
TEST_F(DisplayTest, LostPositionIsCorrectedToWithinAStepOrTwo) {
    const int rotation = 2048, magnet = 615;
    SimulatedDrum bus(1000, 60, rotation); // the drum's true angle is unknown to the module
    bus.phase = 3;
    bus.onRead = [&bus] { bus.follow(); };
    SplitFlapModule module(32, rotation, 0, magnet, 48, &bus);
    module.init();
    for (int target : {3, 300, 1500, 40, 900}) {
        SplitFlapDisplay::moveModules(&module, 1, &target, 15, true, rotation, 15);
        bus.follow();
        EXPECT_EQ(module.getPosition(), target);
        // Physical angle of the leading edge + distance from it = where the drum should be
        const int expected = (bus.edge + target - magnet + rotation) % rotation;
        const int error = (bus.physical - expected + rotation + rotation / 2) % rotation - rotation / 2;
        EXPECT_LE(std::abs(error), 2) << "target " << target;
    }
}
TEST_F(DisplayTest, ReleasingMoveWithNothingToTurnStillReleasesCoils) {
    TwoWire bus;
    SplitFlapModule module(32, 16, 0, 0, 37, &bus);
    module.init();
    int target = 7;
    SplitFlapDisplay::moveModules(&module, 1, &target, 15, false, 16, 15);
    SplitFlapDisplay::moveModules(&module, 1, &target, 15, true, 16, 15);
    EXPECT_EQ(bus.writes.back().bytes, (std::vector<uint8_t>{0xe1, 0xff}));
}
TEST_F(DisplayTest, SensorCorrectionAtTargetStopsWithoutAnotherRotation) {
    TwoWire bus;
    SplitFlapModule module(32, 64, 0, 0, 37, &bus);
    module.init();
    bus.writes.clear();
    bus.sensorReads = {{0, 0}, {0, 0}, {0, 0x80}, {0, 0x80}};
    int target = 0;
    SplitFlapDisplay::moveModules(&module, 1, &target, 15, true, 64, 15);
    EXPECT_EQ(module.getPosition(), 0);
    EXPECT_LT(bus.writes.size(), 20u);
}
#ifdef ENABLE_DUAL_I2C
TEST_F(DisplayTest, RowsUseIndependentWidthsAndBuses) {
    SplitFlapDisplay display(settings);
    SplitFlapMqtt mqtt;
    display.init();
    display.setMqtt(&mqtt);
    Wire.writes.clear();
    Wire1.writes.clear();
    display.writeStringDual("A", "BCDE", 15, true);
    EXPECT_EQ(mqtt.state, " A  |BCD");
    EXPECT_FALSE(Wire.writes.empty());
    EXPECT_FALSE(Wire1.writes.empty());
    for (const auto &w : Wire.writes) EXPECT_GE(w.address, 32);
    for (const auto &w : Wire1.writes) EXPECT_LE(w.address, 34);
}
TEST_F(DisplayTest, Wire1InitRetriesWithASmallerStack) {
    fakeTaskCreateFailures = 1;
    fakeTaskCreateCalls = 0;
    SplitFlapDisplay display(settings);
    display.init();
    EXPECT_EQ(fakeTaskCreateCalls, 2);
    EXPECT_EQ(Wire1.begins, 1);
}
TEST_F(DisplayTest, Wire1InitFallsBackWhenItsTaskCannotStart) {
    fakeTaskCreateFailures = 2;
    fakeTaskCreateCalls = 0;
    SplitFlapDisplay display(settings);
    display.init();
    EXPECT_EQ(fakeTaskCreateCalls, 2);
    EXPECT_EQ(fakeTaskCreateFailures, 0);
    EXPECT_EQ(Wire1.begins, 1);
    Wire1.writes.clear();
    display.writeStringDual("A", "BCDE", 15, true);
    EXPECT_FALSE(Wire1.writes.empty());
}
#endif
