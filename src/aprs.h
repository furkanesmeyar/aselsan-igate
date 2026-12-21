#pragma once
#include <Arduino.h>

// TNC2 metin biçimindeki bir APRS paketi: SRC>DST,PATH1,PATH2*:bilgi
struct Tnc2 {
  static const uint8_t MAX_PATH = 9;
  String src, dst;
  String path[MAX_PATH];
  uint8_t npath = 0;
  String info;
};

bool tnc2Parse(const String& line, Tnc2& p);
String tnc2Header(const Tnc2& p);          // "SRC>DST,PATH..."

// Paketten çıkarılan konum (konum, nesne, öğe, Mic-E, sıkıştırılmış)
struct AprsPos {
  double lat = 0, lon = 0;
  char tab = '/', code = '/';
  String name;                              // nesne / öğe adı (boşsa gönderen)
  bool object = false;
  String comment;
};

bool aprsDecodePos(const Tnc2& p, AprsPos& out);
bool aprsCallValid(const String& c);        // ör. TA1XF-10 (1-6 + isteğe bağlı -SSID, ya da 9 karaktere kadar)
String aprsLatStr(double lat);              // "4051.35N"
String aprsLonStr(double lon);              // "02638.10E"
String aprsAscii(const String& in);         // Türkçe harfler ASCII'ye, kalan ASCII dışı baytlar atılır
