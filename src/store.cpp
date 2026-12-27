#include "store.h"

namespace Store {

Stats stats;
static Station st[MAX_STATIONS];
static LogEntry logs[MAX_LOG];
static int logHead = 0, logN = 0;
static uint32_t nextId = 1;

Station* update(const String& call, Source src) {
  Station* freeSlot = nullptr;
  Station* oldest = nullptr;
  for (int i = 0; i < MAX_STATIONS; i++) {
    Station& s = st[i];
    if (!s.used) {
      if (!freeSlot) freeSlot = &s;
      continue;
    }
    if (call.equalsIgnoreCase(s.call)) {
      s.lastMs = millis();
      if (src == SRC_RF) { s.rfCount++; s.lastRfMs = s.lastMs; }
      else s.isCount++;
      return &s;
    }
    if (!oldest || (int32_t)(s.lastMs - oldest->lastMs) < 0) oldest = &s;
  }
  Station* s = freeSlot ? freeSlot : oldest;
  if (!s) return nullptr;
  *s = Station();
  s->used = true;
  strlcpy(s->call, call.c_str(), sizeof s->call);
  s->lastMs = millis();
  if (src == SRC_RF) { s->rfCount = 1; s->lastRfMs = s->lastMs; }
  else s->isCount = 1;
  return s;
}

Station* find(const String& call) {
  for (int i = 0; i < MAX_STATIONS; i++)
    if (st[i].used && call.equalsIgnoreCase(st[i].call)) return &st[i];
  return nullptr;
}

void remove(const String& call) {
  for (int i = 0; i < MAX_STATIONS; i++)
    if (st[i].used && call.equalsIgnoreCase(st[i].call)) st[i] = Station();
}

const Station* stations() { return st; }
int stationCount() { return MAX_STATIONS; }

void log(Kind k, Result r, const String& text, uint8_t via) {
  int idx = (logHead + logN) % MAX_LOG;
  if (logN == MAX_LOG) {
    logHead = (logHead + 1) % MAX_LOG;
    idx = (logHead + MAX_LOG - 1) % MAX_LOG;
  } else {
    logN++;
  }
  LogEntry& e = logs[idx];
  e.id = nextId++;
  e.ms = millis();
  e.kind = k;
  e.res = r;
  e.via = via;
  e.text = text.length() > 640 ? text.substring(0, 640) : text;
  Serial.printf("[%lu] %s\n", (unsigned long)e.id, e.text.c_str());
}

const LogEntry* logAt(int i) {
  if (i < 0 || i >= logN) return nullptr;
  return &logs[(logHead + i) % MAX_LOG];
}
int logCount() { return logN; }
uint32_t lastLogId() { return nextId - 1; }

}  // namespace Store
