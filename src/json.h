#pragma once
#include <Arduino.h>

// Küçük JSON yazıcı (dış kütüphane yok). Virgülleri kendisi koyar.
class JsonW {
 public:
  String s;
  JsonW() { s.reserve(1024); }

  JsonW& obj() { comma(); s += '{'; need = false; return *this; }
  JsonW& endObj() { s += '}'; need = true; return *this; }
  JsonW& arr() { comma(); s += '['; need = false; return *this; }
  JsonW& endArr() { s += ']'; need = true; return *this; }
  JsonW& key(const char* k) { comma(); s += '"'; s += k; s += "\":"; need = false; return *this; }

  JsonW& str(const String& v) { comma(); esc(v.c_str(), v.length()); need = true; return *this; }
  JsonW& str(const char* v) { comma(); esc(v, strlen(v)); need = true; return *this; }
  JsonW& chr(char c) { char b[2] = {c, 0}; return str(b); }
  JsonW& num(long v) { comma(); s += String(v); need = true; return *this; }
  JsonW& unum(unsigned long v) { comma(); s += String(v); need = true; return *this; }
  JsonW& dbl(double v, int prec = 5) { comma(); s += String(v, prec); need = true; return *this; }
  JsonW& boo(bool v) { comma(); s += v ? "true" : "false"; need = true; return *this; }
  JsonW& nul() { comma(); s += "null"; need = true; return *this; }

  JsonW& kv(const char* k, const String& v) { return key(k).str(v); }
  JsonW& kv(const char* k, const char* v) { return key(k).str(v); }
  JsonW& kv(const char* k, bool v) { return key(k).boo(v); }
  JsonW& kv(const char* k, int v) { return key(k).num(v); }
  JsonW& kv(const char* k, long v) { return key(k).num(v); }
  JsonW& kv(const char* k, unsigned int v) { return key(k).unum(v); }
  JsonW& kv(const char* k, unsigned long v) { return key(k).unum(v); }
  JsonW& kv(const char* k, double v, int prec = 5) { return key(k).dbl(v, prec); }

 private:
  bool need = false;
  void comma() { if (need) s += ','; need = false; }
  void esc(const char* p, size_t n) {
    s += '"';
    for (size_t i = 0; i < n; i++) {
      char c = p[i];
      if (c == '"') s += "\\\"";
      else if (c == '\\') s += "\\\\";
      else if ((uint8_t)c < 0x20) {
        char b[8];
        snprintf(b, sizeof b, "\\u%04x", (uint8_t)c);
        s += b;
      } else s += c;
    }
    s += '"';
  }
};

