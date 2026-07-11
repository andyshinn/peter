#include "PeterMesh.h"

#define PETER_PREFS_FILE "/peter_prefs"

// --- Overrides: do peter's thing, then chain to the inherited MyMesh impl ---

bool PeterMesh::allowPacketForward(const mesh::Packet* packet) {
  if (!_peter_prefs.repeating_enabled) return false;
  return MyMesh::allowPacketForward(packet);
}

void PeterMesh::logRxRaw(float snr, float rssi, const uint8_t raw[], int len) {
  _ema_rssi.add(rssi);
  _ema_snr.add(snr);
  if (_events) _events->onRx();
  MyMesh::logRxRaw(snr, rssi, raw, len);
}

void PeterMesh::begin(FILESYSTEM* fs) {
  MyMesh::begin(fs);
  loadPeterPrefs();
}

void PeterMesh::sendSelfAdvertisement(int delay_millis, bool flood) {
  MyMesh::sendSelfAdvertisement(delay_millis, flood);
  if (_events) _events->onAdvertSent();
}

// --- Additive: peter-only behavior ---

void PeterMesh::setRepeatingEnabled(bool enabled) {
  if (_peter_prefs.repeating_enabled == enabled) return;
  _peter_prefs.repeating_enabled = enabled;
  savePeterPrefs();
}

void PeterMesh::setScreenSleepEnabled(bool enabled) {
  if (_peter_prefs.screen_sleep_enabled == enabled) return;
  _peter_prefs.screen_sleep_enabled = enabled;
  savePeterPrefs();
}

void PeterMesh::pruneStaleNeighbors(uint32_t max_age_secs) {
#if MAX_NEIGHBOURS
  uint32_t now = getRTCClock()->getCurrentTime();
  for (int i = 0; i < MAX_NEIGHBOURS; i++) {
    if (neighbours[i].advert_timestamp != 0
        && (now - neighbours[i].heard_timestamp) > max_age_secs) {
      neighbours[i].advert_timestamp = 0;
      neighbours[i].heard_timestamp = 0;
    }
  }
#endif
}

void PeterMesh::loadPeterPrefs() {
  _peter_prefs.loadFromFile(_fs, PETER_PREFS_FILE);
}

void PeterMesh::savePeterPrefs() {
  _peter_prefs.saveToFile(_fs, PETER_PREFS_FILE);
}

// --- Read-only stats accessors for UI screens ---

uint32_t PeterMesh::getPacketsRecv() const     { return radio_driver.getPacketsRecv(); }
uint32_t PeterMesh::getPacketsSent() const     { return radio_driver.getPacketsSent(); }
uint16_t PeterMesh::getTxQueueLen() const      { return _mgr->getOutboundTotal(); }
uint16_t PeterMesh::getFloodRecv() const       { return getNumRecvFlood(); }
uint16_t PeterMesh::getFloodSent() const       { return getNumSentFlood(); }
uint16_t PeterMesh::getDirectRecv() const      { return getNumRecvDirect(); }
uint16_t PeterMesh::getDirectSent() const      { return getNumSentDirect(); }
uint16_t PeterMesh::getDupsFlood() const       { return ((SimpleMeshTables *)getTables())->getNumFloodDups(); }
uint16_t PeterMesh::getDupsDirect() const      { return ((SimpleMeshTables *)getTables())->getNumDirectDups(); }
uint16_t PeterMesh::getErrEvents() const       { return _err_flags; }
uint32_t PeterMesh::getTotalAirTimeSecs() const{ return getTotalAirTime() / 1000; }
uint32_t PeterMesh::getTotalUpTimeSecs() const { return uptime_millis / 1000; }
int16_t  PeterMesh::getNoiseFloor() const      { return (int16_t)_radio->getNoiseFloor(); }
uint32_t PeterMesh::getCurrentRtcTime() const  { return getRTCClock()->getCurrentTime(); }

uint16_t PeterMesh::getNeighborCount() const {
#if MAX_NEIGHBOURS
  uint16_t n = 0;
  for (int i = 0; i < MAX_NEIGHBOURS; i++) {
    if (neighbours[i].advert_timestamp != 0) n++;
  }
  return n;
#else
  return 0;
#endif
}
