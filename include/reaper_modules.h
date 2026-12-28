#ifndef REAPER_MODULES_H
#define REAPER_MODULES_H

// REAPER modules ported onto the BWifiKill Cardputer ADV base.
// Each entry is a blocking app loop: it runs its task, shows a
// scrollable result screen and exits on BACK (runningApp = false),
// the same exit pattern other BWifiKill modules use.
void reaperHardwareLoop();
void reaperUsbReconLoop();
void reaperIrAreaLoop();
void reaperNetToolsLoop();
void reaperMdnsLoop();
void reaperWakeOnLanLoop();
void reaperPortalLoop();
void reaperBleReconLoop();

// Full-build modules (reaper_full.cpp)
void reaperCsiRadarLoop();
void reaperIssLoop();
void reaperBitPirateLoop();
void reaperOuiSpyLoop();
void reaperPaxcounterLoop();
void reaperBleCollectorLoop();
void reaperGhostBleLoop();
void reaperRfSpectrumLoop();
void reaperRtl433Loop();
void reaperLogicAnalyzerLoop();
void reaperChimeraBleLoop();
void reaperNfcInfoLoop();
void reaperGalleryLoop();
void reaperGamesLoop();
void reaperBadUsbLoop();

#endif
