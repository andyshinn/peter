#pragma once

#include <MyMesh.h>          // upstream base: structs, class, helpers, RateLimiter
#include "IPeterEvents.h"
#include "PeterStats.h"      // EmaTracker
#include "PeterPrefs.h"

// PeterMesh — thin subclass of upstream MeshCore simple_repeater MyMesh.
// All repeater behavior is inherited. PeterMesh only adds: a runtime
// repeating-enabled gate, EMA RSSI/SNR tracking, an event listener for the
// LED/UI bus, a small persisted PeterPrefs blob, neighbor pruning, and
// read-only stats accessors for the UI screens.
class PeterMesh : public MyMesh {
  IPeterEvents* _events = nullptr;
  EmaTracker _ema_rssi{0.125f};
  EmaTracker _ema_snr{0.125f};
  PeterPrefs _peter_prefs;

protected:
  bool allowPacketForward(const mesh::Packet* packet) override;
  void logRxRaw(float snr, float rssi, const uint8_t raw[], int len) override;

public:
  PeterMesh(mesh::MainBoard& board, mesh::Radio& radio, mesh::MillisecondClock& ms,
            mesh::RNG& rng, mesh::RTCClock& rtc, mesh::MeshTables& tables)
      : MyMesh(board, radio, ms, rng, rtc, tables) {}

  void begin(FILESYSTEM* fs);
  void sendSelfAdvertisement(int delay_millis, bool flood) override;

  void setEventListener(IPeterEvents* listener) { _events = listener; }
  bool isRepeatingEnabled() const { return _peter_prefs.repeating_enabled; }
  void setRepeatingEnabled(bool enabled);
  void setScreenSleepEnabled(bool enabled);
  const PeterPrefs& getPeterPrefs() const { return _peter_prefs; }
  PeterPrefs& mutPeterPrefs() { return _peter_prefs; }
  float getEmaRssi() const { return _ema_rssi.value(); }
  float getEmaSnr() const { return _ema_snr.value(); }
  void resetEmaStats() { _ema_rssi.reset(); _ema_snr.reset(); }
  void pruneStaleNeighbors(uint32_t max_age_secs);
  void loadPeterPrefs();
  void savePeterPrefs();
#if MAX_NEIGHBOURS
  const NeighbourInfo* getNeighbours() const { return neighbours; }
  int getMaxNeighbours() const { return MAX_NEIGHBOURS; }
#endif

  // Read-only stats accessors for UI screens
  uint32_t getPacketsRecv() const;
  uint32_t getPacketsSent() const;
  uint16_t getTxQueueLen() const;
  uint16_t getNeighborCount() const;
  uint16_t getFloodRecv() const;
  uint16_t getFloodSent() const;
  uint16_t getDirectRecv() const;
  uint16_t getDirectSent() const;
  uint16_t getDupsFlood() const;
  uint16_t getDupsDirect() const;
  uint16_t getErrEvents() const;
  uint32_t getTotalAirTimeSecs() const;
  uint32_t getTotalUpTimeSecs() const;
  int16_t  getNoiseFloor() const;
  uint32_t getCurrentRtcTime() const;
};
