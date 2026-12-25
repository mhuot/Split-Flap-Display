#pragma once
struct MDNSFake
{
    bool succeeds = true;
    bool begin(const char *) { return succeeds; }
    void end() {}
};
inline MDNSFake MDNS;
