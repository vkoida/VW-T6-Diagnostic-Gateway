#pragma once
#include <Arduino.h>
#include <driver/twai.h>
struct Parameter { const char* name; uint8_t pid; const char* unit; uint8_t bytes; float scale, offset; uint32_t interval; uint32_t last; uint8_t precision; };
constexpr size_t PARAM_COUNT = 32;
extern Parameter params[PARAM_COUNT];
extern const size_t paramCount;
bool startCan(bool active);
void stopCan();
bool readPid(const Parameter& p, float& value, uint32_t* rawOut=nullptr);

struct CanStats {uint32_t rx,tx, responses,timeouts,txRejected,txErrors,rxErrors,busErrors,missed;};
extern CanStats stats;
void drainCan();
void sampleCan();
bool requestPid(uint8_t pid,uint8_t bytes,uint32_t& raw);

bool readExtended(uint8_t kind,String& result);

bool readProfileDid(uint16_t did,String& hex,uint32_t& raw,uint8_t& bytes);

// Fixed OBD services for advanced diagnostics. No user-supplied CAN addresses or payloads.
bool readAdvancedObd(uint8_t service,uint8_t pid,uint8_t* out,size_t& len);
bool clearEngineDtc(uint8_t* out,size_t& len);

bool serviceSessionRequest(uint8_t sub,uint8_t* out,size_t& len);

bool serviceTesterPresent(uint8_t* out,size_t& len);
bool serviceDpfRead(uint16_t did,uint8_t* out,size_t& len);

bool serviceIdentityRead(uint16_t did,uint8_t* out,size_t& len);

bool readDpfStandardPid(uint8_t pid,uint8_t* out,size_t& len);

bool readSensorResearch(uint16_t did,uint8_t* out,size_t& len);

struct ScanTransportInfo {uint16_t pending=0,ignored=0;bool pending_timeout=false,oversize=false;};
bool readVehicleScan(size_t target,uint8_t kind,uint8_t* out,size_t& len,ScanTransportInfo& info);
bool scanPhysicalStationary();
